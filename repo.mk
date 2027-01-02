# blood_mycelium: the program is hmycelium. The node itself is the library lib/mycelium_node, which blood_router uses too.
NAME     = hmycelium
CONTRACT = blood_mycelium
PKG      = hmycelium

##@ blood_mycelium
.PHONY: test-pair performance manual supernodes test-supernodes kernel simulate simulate-fast sim-ready test-iperf gen-supernodes gen-check-supernodes
test-pair: ## Nodes of root and of this user on this machine, with interfaces, messages and speed. Needs sudo and `make release`
	@integration_test/pair.sh $(CURDIR)/target/hmycelium
performance: ## Two nodes in boxes, beside the Rust program: 12 minutes. First: make release
	@for w in near wide far; do echo; echo "$$w"; python3 performance_test/run.py $$w 3 || exit 1; done
manual: ## Make ebook/ from docs/blood_mycelium_manual, with the program hdocs
	@hdocs build docs/blood_mycelium_manual -f ebook --strict -o ebook --output-name mycelium-manual

# The library of Homebrew is made for the macOS of this machine, so the program is too.
ifeq ($(shell uname -s),Darwin)
export MACOSX_DEPLOYMENT_TARGET := $(shell sw_vers -productVersion | cut -d. -f1).0
endif

# macOS has no OpenSSL to build with. Only the static library is taken, so that the program also runs on a Mac without Homebrew.
.PHONY: openssl
openssl: libs ## macOS: put the OpenSSL 3 of Homebrew where the build finds it, for the node and for the seal of the edges
ifeq ($(shell uname -s),Darwin)
	@from=$$(brew --prefix openssl@3 2>/dev/null); [ -e "$$from/lib/libcrypto.a" ] || { echo "OpenSSL 3 is not there: brew install openssl@3" >&2; exit 1; }; \
	for to in lib/mycelium_node/openssl lib/edge_seal/openssl; do \
	cmp -s "$$from/lib/libcrypto.a" $$to/lib/libcrypto.a || { mkdir -p $$to/include $$to/lib && cp -RL "$$from/include/openssl" $$to/include/ && cp -L "$$from/lib/libcrypto.a" $$to/lib/; } || exit 1; done
endif
gen: openssl

##@ The network of supernodes: two services more, each with all standard targets
# make edge-run, make supernode-status, ... call the standard target for that service.
EDGE      = $(MAKE) --no-print-directory NAME=hmycelium_edge DIR=edge PKG=hmycelium_edge CONTRACT=mycelium_edge
SUPERNODE = $(MAKE) --no-print-directory NAME=hmycelium_supernode DIR=supernode PKG=hmycelium_supernode CONTRACT=mycelium_supernode
edge-%:
	@$(EDGE) $*
supernode-%:
	@$(SUPERNODE) $*
ifeq ($(NAME),hmycelium)
# The tests and the linter look at the whole repo, so what both are made from has to be there.
gen: gen-supernodes
gen-check: gen-check-supernodes
endif
gen-supernodes: libs
	@$(EDGE) gen && $(SUPERNODE) gen
gen-check-supernodes: libs
	@$(EDGE) gen-check && $(SUPERNODE) gen-check
supernodes: gen ## Build both, and the measuring program `trial`: target/hmycelium_edge, target/hmycelium_supernode. Also: make edge-run, supernode-run, edge-status, ...
	@$(EDGE) release && $(SUPERNODE) release && $(BLOOD) build trial.main -o target/trial
# What the build machines make beside hmycelium, so that `hproc update` finds these two as well. They need the tun of Linux.
ifeq ($(NAME)-$(shell uname),hmycelium-Linux)
app: gen ## Only the two services, for the build machines
	@$(EDGE) release && $(SUPERNODE) release
endif
test-supernodes: supernodes ## Both as real services, in networks of their own on this machine, and both relays side by side: two minutes. Needs sudo
	@integration_test/relay_same.sh
	@integration_test/supernodes.py
	@integration_test/services.sh
test-iperf: supernodes ## iperf3, TCP and UDP, over the tun interface of two edges in containers, over one to four supernodes, by the app and by the kernel. Needs sudo
	@sudo -n docker image inspect localhost/test_mycelium_sim:1 > /dev/null 2>&1 || podman save localhost/test_mycelium_sim:1 | sudo -n docker load
	@integration_test/iperf.py
test-speed: supernodes ## More about speed: sizes of packets, many connections, processor time, far lines that lose packets, and the node of before beside it. Writes docs/blood_mycelium_manual/08_measured.md. Ten minutes. Needs sudo, and target/hmycelium from make release
	@integration_test/perf.py near line page
simulate: sim-ready ## 20 supernodes and 100 edges in one container, on a small internet of its own: what works, how fast, and what breaks. Seven minutes; drives it with hflow; writes docs/blood_mycelium_research/09_simulated.md
	@lab test --hflow --scenario network
	@python3 simulator/report.py
simulate-fast: sim-ready ## The same in a container of root, where the supernodes pass packets on in the kernel (XDP). Needs sudo. By hand.sh and not by hflow: the system service of root mounts no folders of another user
	@sudo -n docker image inspect localhost/test_mycelium_sim:1 > /dev/null 2>&1 || podman save localhost/test_mycelium_sim:1 | sudo -n docker load
	@SIM_FAST=1 simulator/hand.sh new up measure start quiet mesh bulk faults detours after verdict gone
	@python3 simulator/report.py
sim-ready: supernodes
	@mkdir -p target/sim_bin target/simulator target/simulator_fast
	@for f in target/hmycelium_edge target/hmycelium_supernode simulator/world.py; do cp $$f target/sim_bin/new && mv -f target/sim_bin/new target/sim_bin/$$(basename $$f); done
	@gcc -O2 -Wall -Wextra -pthread simulator/load.c -lm -o target/sim_load && mv -f target/sim_load target/sim_bin/load
kernel: ## After a change of lib/fast_relay/relay.bpf.c: make relay_code.h from it. Needs clang, on Linux
	@mkdir -p target && clang -O2 -target bpf -mcpu=v3 -I/usr/include/$$(uname -m)-linux-gnu -c lib/fast_relay/relay.bpf.c -o target/relay.o
	@python3 lib/fast_relay/make_code.py target/relay.o lib/fast_relay/relay_code.h
