# blood_mycelium: the program is hmycelium. The node itself is the library lib/mycelium_node, which blood_router uses too.
NAME     = hmycelium
CONTRACT = blood_mycelium
PKG      = hmycelium

##@ blood_mycelium
.PHONY: test-pair performance manual
test-pair: ## Nodes of root and of this user on this machine, with interfaces, messages and speed. Needs sudo and `make release`
	@integration_test/pair.sh $(CURDIR)/target/hmycelium
performance: ## Two nodes in boxes, beside the Rust program: 12 minutes. First: make release
	@for w in near wide far; do echo; echo "$$w"; python3 performance_test/run.py $$w 3 || exit 1; done
manual: ## Make ebook/ from docs/blood_mycelium_manual, with the program hdocs
	@hdocs build docs/blood_mycelium_manual -f ebook --strict -o ebook --output-name mycelium-manual
