# OpenOCD equivalents for the common J-Link workflows in jlink.mk.
# Supply OPENOCD_TARGET for the connected device, for example
# target/stm32f1x.cfg. Override OPENOCD_INTERFACE for other adapters.
# openocd-flash programs flash and may erase sectors; it requires an explicit
# OPENOCD_START_ADDRESS for the binary. It is not a bootstream loader.

OPENOCD               ?= openocd
OPENOCD_INTERFACE     ?= interface/ftdi/olimex-arm-usb-ocd.cfg
OPENOCD_TARGET        ?=
OPENOCD_GDB_PORT      ?= 2331
OPENOCD_SPEED         ?= 2000
OPENOCD_START_ADDRESS ?=
OPENOCD_BURN          ?= $(BUILDDIR)/$(PROJECT).bin
OPENOCD_COMMON_OPTS   ?= -f $(OPENOCD_INTERFACE) -f $(OPENOCD_TARGET) \
                         -c "adapter speed $(OPENOCD_SPEED)" \
                         -c "gdb_port $(OPENOCD_GDB_PORT)"

openocd-check-config:
	@test -n "$(OPENOCD_TARGET)" || { echo "Set OPENOCD_TARGET to a target configuration" >&2; exit 1; }

openocd-flash: openocd-check-config
	@test -n "$(OPENOCD_START_ADDRESS)" || { echo "Set OPENOCD_START_ADDRESS for the binary" >&2; exit 1; }
	@test -f "$(OPENOCD_BURN)" || { echo "Binary not found: $(OPENOCD_BURN)" >&2; exit 1; }
	$(OPENOCD) $(OPENOCD_COMMON_OPTS) -c "program {$(OPENOCD_BURN)} $(OPENOCD_START_ADDRESS) verify reset exit"

openocd-reset: openocd-check-config
	$(OPENOCD) $(OPENOCD_COMMON_OPTS) -c "init; reset halt; shutdown"

openocd-debug-server: openocd-check-config
	$(OPENOCD) $(OPENOCD_COMMON_OPTS)

.PHONY: openocd-check-config openocd-flash openocd-reset openocd-debug-server
