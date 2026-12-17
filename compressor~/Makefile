.DEFAULT_GOAL := all
lib.name = b4Lib
class.sources = compressor~.c
datafiles = compressor~-help.pd README.md LICENSE
PDLIBBUILDER_DIR ?= pd-lib-builder

ifeq ($(origin optimization.flags),undefined)
override optimization.flags := -O2
endif
override cflags += -std=gnu11 -fno-fast-math

.PHONY: test
test:
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror tests/test_core.c -lm -o tests/test_core
	./tests/test_core

ifneq ($(MAKECMDGOALS),test)
include $(PDLIBBUILDER_DIR)/Makefile.pdlibbuilder
compressor~.$(extension).o: compressor_dsp.h
endif
