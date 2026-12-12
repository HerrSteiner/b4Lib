.DEFAULT_GOAL := all
# Can also add rhythm/rhythm.c to the class.sources of the parent b4Lib Makefile.
lib.name = b4Lib
class.sources = rhythm.c
datafiles = rhythm-help.pd README.md
PDLIBBUILDER_DIR ?= pd-lib-builder
.PHONY: test
test:
	$(CC) -std=c99 -O2 -Wall -Wextra -Werror tests/test_core.c -o tests/test_core
	./tests/test_core
ifneq ($(MAKECMDGOALS),test)
include $(PDLIBBUILDER_DIR)/Makefile.pdlibbuilder
endif
