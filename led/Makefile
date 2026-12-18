.DEFAULT_GOAL := all
lib.name = b4Lib
class.sources = led.c
datafiles = led-help.pd led.tcl README.md LICENSE
# Reuse the builder already bundled in a b4Lib checkout if needed.
PDLIBBUILDER_DIR ?= $(if $(wildcard pd-lib-builder/Makefile.pdlibbuilder),pd-lib-builder,../textmorph/pd-lib-builder)
# Keep NaN handling and zero/overflow checks intact.
override optimization.flags := -O2 -fno-fast-math
override cflags += -std=gnu11

.PHONY: test
test:
	$(CC) -std=c11 -O2 -Wall -Wextra -Werror -fno-fast-math tests/test_core.c -lm -o tests/test_core
	./tests/test_core

ifneq ($(MAKECMDGOALS),test)
include $(PDLIBBUILDER_DIR)/Makefile.pdlibbuilder
led.$(extension).o: led_core.h
endif
