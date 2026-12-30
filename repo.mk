# blood_lanes: the program is hlanes. The node itself is the library lib/lanes, which blood_router uses too.
NAME     = hlanes
CONTRACT = blood_lanes
PKG      = hlanes

##@ blood_lanes
.PHONY: test-pair manual
test-pair: ## Nodes of root and of this user on this machine, with interfaces, messages and speed. Needs sudo and `make release`
	@integration_test/pair.sh $(CURDIR)/target/hlanes
manual: ## Make ebook/ from docs/blood_lanes_manual, with the program hdocs
	@hdocs build docs/blood_lanes_manual -f ebook --strict -o ebook
