# blood_mycelium: the program is hmycelium. The node itself is the library lib/mycelium_node, which blood_router uses too.
NAME     = hmycelium
CONTRACT = blood_mycelium
PKG      = hmycelium

##@ blood_mycelium
.PHONY: test-pair manual
test-pair: ## Nodes of root and of this user on this machine, with interfaces, messages and speed. Needs sudo and `make release`
	@integration_test/pair.sh $(CURDIR)/target/hmycelium
manual: ## Make ebook/ from docs/blood_mycelium_manual, with the program hdocs
	@hdocs build docs/blood_mycelium_manual -f ebook --strict -o ebook
