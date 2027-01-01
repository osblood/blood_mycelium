# blood_mycelium: the program is hmycelium. The node itself is the library lib/mycelium_node, which blood_router uses too.
NAME     = hmycelium
CONTRACT = blood_mycelium
PKG      = hmycelium

##@ blood_mycelium
.PHONY: test-pair performance manual supernodes test-supernodes kernel
test-pair: ## Nodes of root and of this user on this machine, with interfaces, messages and speed. Needs sudo and `make release`
	@integration_test/pair.sh $(CURDIR)/target/hmycelium
performance: ## Two nodes in boxes, beside the Rust program: 12 minutes. First: make release
	@for w in near wide far; do echo; echo "$$w"; python3 performance_test/run.py $$w 3 || exit 1; done
manual: ## Make ebook/ from docs/blood_mycelium_manual, with the program hdocs
	@hdocs build docs/blood_mycelium_manual -f ebook --strict -o ebook --output-name mycelium-manual

##@ The new network: edges and supernodes
supernodes: gen ## Build target/hmycelium_edge and target/hmycelium_supernode. They are not installed
	@$(BLOOD) build hmycelium_edge.main -o target/hmycelium_edge
	@$(BLOOD) build hmycelium_supernode.main -o target/hmycelium_supernode
	@$(BLOOD) build trial.main -o target/trial
test-supernodes: supernodes ## Both apps in networks of their own on this machine, and both relays side by side: a minute. Needs sudo
	@integration_test/relay_same.sh
	@integration_test/supernodes.py
kernel: ## After a change of lib/fast_relay/relay.bpf.c: make relay_code.h from it. Needs clang, on Linux
	@mkdir -p target && clang -O2 -target bpf -mcpu=v3 -I/usr/include/$$(uname -m)-linux-gnu -c lib/fast_relay/relay.bpf.c -o target/relay.o
	@python3 lib/fast_relay/make_code.py target/relay.o lib/fast_relay/relay_code.h
