# blood_mycelium: the program is hmycelium. The node itself is the library lib/mycelium_node, which blood_router uses too.
NAME     = hmycelium
CONTRACT = blood_mycelium
PKG      = hmycelium

##@ blood_mycelium
.PHONY: test-pair performance manual supernodes test-supernodes kernel gen-supernodes gen-check-supernodes
test-pair: ## Nodes of root and of this user on this machine, with interfaces, messages and speed. Needs sudo and `make release`
	@integration_test/pair.sh $(CURDIR)/target/hmycelium
performance: ## Two nodes in boxes, beside the Rust program: 12 minutes. First: make release
	@for w in near wide far; do echo; echo "$$w"; python3 performance_test/run.py $$w 3 || exit 1; done
manual: ## Make ebook/ from docs/blood_mycelium_manual, with the program hdocs
	@hdocs build docs/blood_mycelium_manual -f ebook --strict -o ebook --output-name mycelium-manual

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
test-supernodes: supernodes ## Both as real services, in networks of their own on this machine, and both relays side by side: two minutes. Needs sudo
	@integration_test/relay_same.sh
	@integration_test/supernodes.py
	@integration_test/services.sh
kernel: ## After a change of lib/fast_relay/relay.bpf.c: make relay_code.h from it. Needs clang, on Linux
	@mkdir -p target && clang -O2 -target bpf -mcpu=v3 -I/usr/include/$$(uname -m)-linux-gnu -c lib/fast_relay/relay.bpf.c -o target/relay.o
	@python3 lib/fast_relay/make_code.py target/relay.o lib/fast_relay/relay_code.h
