.DEFAULT_GOAL := all
lib.name = b4Lib
class.sources = eq5~.c
datafiles = eq5~-help.pd eq5.tcl README.md
PDLIBBUILDER_DIR ?= pd-lib-builder
ifeq ($(origin optimization.flags),undefined)
override optimization.flags := -O2
endif
override cflags += -std=gnu11 -fno-fast-math
ifeq ($(shell uname -s),Linux)
ifeq ($(findstring mingw,$(PLATFORM)),)
ldlibs += -pthread
endif
endif
.PHONY: test
test:
	$(CC) -std=gnu11 -O2 -Wall -Wextra -Werror tests/test_core.c -lm -pthread -o tests/test_core
	./tests/test_core
ifneq ($(MAKECMDGOALS),test)
include $(PDLIBBUILDER_DIR)/Makefile.pdlibbuilder
endif
