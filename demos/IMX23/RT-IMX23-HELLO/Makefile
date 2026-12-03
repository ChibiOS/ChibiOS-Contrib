#
#    ChibiOS - Copyright (C) 2026 Xael South.
#
#    Licensed under the Apache License, Version 2.0 (the "License");
#    you may not use this file except in compliance with the License.
#    You may obtain a copy of the License at
#
#        http://www.apache.org/licenses/LICENSE-2.0
#
#    Unless required by applicable law or agreed to in writing, software
#    distributed under the License is distributed on an "AS IS" BASIS,
#    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#    See the License for the specific language governing permissions and
#    limitations under the License.
#

##############################################################################
# Build settings
##############################################################################

# Project name.
PROJECT = ch

# Board selection: IMX233_OLINUXINO_MINI (64MB) or IMX23_EVK (128MB).
# The board's board.h defines IMX23_RAM_SIZE, which sizes the memory map.
#BOARD ?= IMX233_OLINUXINO_MINI
BOARD ?= IMX23_EVK
# TODO: re-enable the LCD/LVGL/touch build (SHELL_ONLY=0) once NAND bring-up
# is done; it is off by default for now.
SHELL_ONLY ?= 1
ifeq ($(GDB_USB_EXECUTE),1)
ifneq ($(GDB_USB_INSPECT),1)
$(error GDB_USB_EXECUTE requires GDB_USB_INSPECT=1)
endif
endif

# Imported source files and paths.
CHIBIOS := ../../../../ChibiOS
CHIBIOS_CONTRIB := $(CHIBIOS)/../ChibiOS-Contrib

# Licensing files.
include $(CHIBIOS)/os/license/license.mk

# Startup files (i.MX23 device: armparams.h, __early_init, ld script).
include $(CHIBIOS)/os/common/startup/ARM/compilers/GCC/mk/startup_imx23.mk

# HAL-OSAL files (the Contrib hal.mk includes the main one).
include $(CHIBIOS_CONTRIB)/os/hal/hal.mk
include $(CHIBIOS)/os/hal/osal/rt-nil/osal.mk

# HAL platform (i.MX23) and board.
include $(CHIBIOS_CONTRIB)/os/hal/ports/IMX23/IMX23xx/platform.mk
include $(CHIBIOS_CONTRIB)/os/hal/boards/$(BOARD)/board.mk

# RTOS files.
include $(CHIBIOS)/os/rt/rt.mk
include $(CHIBIOS)/os/common/ports/ARM/compilers/GCC/mk/port_generic.mk

# Other files.
include $(CHIBIOS)/tools/mk/autobuild.mk

# HAL streams lib (chprintf) and shell on the debug serial.
include $(CHIBIOS)/os/hal/lib/streams/streams.mk
include $(CHIBIOS)/os/various/shell/shell.mk

# ENC28J60 SPI Ethernet MAC LLD (devices_lib).
ALLCSRC += $(CHIBIOS_CONTRIB)/os/various/devices_lib/ethernet/enc28j60_lld.c
ALLINC += $(CHIBIOS_CONTRIB)/os/various/devices_lib/ethernet

# MXS on-chip peripherals used by this application.
ALLCSRC += drivers/mxs_dcp.c \
           drivers/mxs_lcdif.c \
           drivers/mxs_pxp.c \
           drivers/mxs_audioout.c
ALLINC += drivers

# Generic matrix keypad (devices_lib/keypad).
include $(CHIBIOS_CONTRIB)/os/various/devices_lib/keypad/keypad.mk

# Generic NAND support (chip DB + LittleFS binding, devices_lib/nand).
# The i.MX23 GPMI+BCH controller driver and the ROM boot writer are part of
# the port (os/hal/ports/IMX23/IMX23xx, see platform.mk).
include $(CHIBIOS_CONTRIB)/os/various/devices_lib/nand/nand.mk

# LittleFS itself.
ALLCSRC += $(CHIBIOS)/ext/littlefs/lfs.c \
           $(CHIBIOS)/ext/littlefs/lfs_util.c
ALLINC += $(CHIBIOS)/ext/littlefs

# TLSF constant-time allocator (used by littlefs via USE_TLSF_HEAP).
# Newlib syscall stubs (tlsf error paths call printf -> newlib stdio).
include $(CHIBIOS_CONTRIB)/os/various/tlsf_bindings/tlsf.mk
include $(CHIBIOS)/os/various/newlib_bindings/newlib.mk

# USB RNDIS gadget (devices_lib/usb_net) for USB networking.
include $(CHIBIOS_CONTRIB)/os/various/devices_lib/usb_net/usb_net.mk

# lwIP (TCP/IP stack): TFTP server app + altcp_tls via mbedTLS (HTTPS),
# SNTP client (ntp cmd). Use the demo-local mbedTLS 3.x compatible adapter.
USE_LWIP := yes
LWSRC_EXTRAS = $(TFTPFILES) \
               $(filter-out $(LWIPDIR)/apps/altcp_tls/altcp_tls_mbedtls.c,$(MBEDTLS_FILES)) \
               $(SNTPFILES) net/altcp_tls_mbedtls_compat.c
include $(CHIBIOS)/os/various/lwip_bindings/lwip.mk
ALLINC += $(LWIPDIR)/apps/altcp_tls
# mbedTLS (TLS for the HTTPS server). Our mbedtls/*.h shims (in the project
# dir, on the include path via -I.) cover the headers lwIP 2.1.2 expects
# from mbedTLS 2.x but 3.x removed (certs.h, net.h, ssl_internal.h).
include $(CHIBIOS_CONTRIB)/os/various/mbedtls_bindings/mbedtls.mk

# Optional network services and the demo-local HTTPS firmware upload.
ALLCSRC += $(CHIBIOS_CONTRIB)/os/various/cli/telnetd.c \
           $(CHIBIOS_CONTRIB)/os/various/cli/tftpd_lfs.c \
           $(CHIBIOS_CONTRIB)/os/various/cli/sio_sio.c \
           net/httpsd.c
ALLINC += net

# CLI command collections (os/various/cli): cli helpers, devmem, plus the
# lwIP net shell commands (ifconfig, ping, ...).
include $(CHIBIOS_CONTRIB)/os/various/cli/cli.mk
ALLCSRC += $(CHIBIOS_CONTRIB)/os/various/cli/net_shell.c \
           $(CHIBIOS_CONTRIB)/os/various/cli/syslog.c

ifeq ($(BOARD),IMX23_EVK)
ifeq ($(SHELL_ONLY),1)
ALLCSRC += $(CHIBIOS)/ext/fatfs/source/ff.c \
           $(CHIBIOS)/ext/fatfs/source/ffunicode.c
ALLINC += $(CHIBIOS)/ext/fatfs/source
endif
endif

# LVGL + i.MX23 LCDIF/PXP port layer (EVK has the 4.3" LCD; the LVGL port
# layer itself is demo-local, see lvgl/).
ifeq ($(BOARD),IMX23_EVK)
include $(CHIBIOS_CONTRIB)/os/various/lvgl_bindings/lvgl.mk
include lvgl/lvgl.mk
endif

##############################################################################
# Project, sources and paths
##############################################################################

# Define linker script file here.
# IMX23.ld is preprocessed by the C preprocessor so that the board.h
# #defines (IMX23_RAM_SIZE etc.) configure the memory regions.
ifeq ($(GDB_USB_INSPECT),1)
LDSCRIPT = $(BUILDDIR)/IMX23-gdb.ld
else
LDSCRIPT = $(BUILDDIR)/IMX23.ld
endif

# C sources that can be compiled in ARM or THUMB mode.
CSRC = $(ALLCSRC) \
       main.c \
       encnet.c \
       lwip_start.c \
       ramfs.c \
       fatfs_ramdisk.c \
       settings.c \
       $(CHIBIOS_CONTRIB)/os/various/ramdisk.c \
       mbedtls/mbedtls_platform.c

ifeq ($(BOOT_TRACE),1)
CSRC += boot_trace.c
endif
ifeq ($(GDB_EXCEPTION_TEST),1)
CSRC += gdb_exception_test.c
ALLINC += $(CHIBIOS_CONTRIB)/os/various/gdbserver
ALLXASMSRC += gdb_exception_test_arm.S \
               $(CHIBIOS_CONTRIB)/os/various/gdbserver/gdb_arm_exception.S
endif
ifeq ($(GDB_USB_INSPECT),1)
ifeq ($(GDB_EXCEPTION_TEST),1)
$(error GDB_USB_INSPECT and GDB_EXCEPTION_TEST cannot be combined)
endif
CSRC += gdb_usb_inspect.c \
        $(CHIBIOS_CONTRIB)/os/various/gdbserver/gdb_arm.c \
        $(CHIBIOS_CONTRIB)/os/various/gdbserver/gdb_rsp.c \
        $(CHIBIOS_CONTRIB)/os/various/gdbserver/gdb_target.c \
        $(CHIBIOS_CONTRIB)/os/various/gdbserver/gdb_session.c
ALLINC += $(CHIBIOS_CONTRIB)/os/various/gdbserver
ALLXASMSRC += gdb_usb_inspect_arm.S \
               $(CHIBIOS_CONTRIB)/os/various/gdbserver/gdb_arm_exception.S
endif
ALLINC += $(CHIBIOS_CONTRIB)/os/various

# C++ sources.
CPPSRC = $(ALLCPPSRC)

# C sources compiled in ARM mode.
ACSRC =

# C++ sources compiled in ARM mode.
ACPPSRC =

# C sources compiled in THUMB mode.
TCSRC =

# C++ sources compiled in THUMB mode.
TCPPSRC =

# List ASM source files here.
ASMSRC = $(ALLASMSRC)

# List ASM with preprocessor source files here.
ASMXSRC = $(ALLXASMSRC)

# Configuration files directory (chconf.h, halconf.h, mcuconf.h, lwipopts.h,
# mbedtls_config.h).
CONFDIR = cfg

# Inclusion directories.
INCDIR = $(CONFDIR) $(ALLINC)

##############################################################################
# Compiler settings
##############################################################################

# ARM926EJ-S: ARMv5TE, ARM mode, soft float (no FPU).
MCU  = arm926ej-s

TRGT = arm-none-eabi-
CC   = $(TRGT)gcc
CPPC = $(TRGT)g++
LD   = $(TRGT)gcc
CP   = $(TRGT)objcopy
AS   = $(TRGT)gcc -x assembler-with-cpp
AR   = $(TRGT)ar
OD   = $(TRGT)objdump
SZ   = $(TRGT)size
HEX  = $(CP) -O ihex
BIN  = $(CP) -O binary

# Build global options.
# -fno-unwind-tables: no .ARM.exidx/.ARM.extab, so the ELF has a single
# PT_LOAD and elftosb accepts "load chibios > 0x40000000" (constant target
# requires a single-segment source). No C++ exceptions are used.
USE_OPT = -O2 -ggdb -fomit-frame-pointer -falign-functions=16 -mfloat-abi=soft \
          -fno-unwind-tables -fno-asynchronous-unwind-tables
USE_COPT =
USE_CPPOPT = -fno-rtti
USE_LINK_GC = yes
ifeq ($(BOOT_TRACE),1)
USE_LDOPT = --wrap=__early_init,--wrap=main,--wrap=halInit,--wrap=imx23_dma_init,--wrap=st_lld_init,--wrap=chSysInit,--wrap=sioStart,--wrap=imx23_lvgl_init,--wrap=lv_init,--wrap=mxs_pxp_init,--wrap=mxs_lcdif_init,--wrap=imx23_lvgl_start,--wrap=mxs_pxp_run
else
USE_LDOPT =
endif
USE_LTO = no
USE_THUMB = no
USE_VERBOSE_COMPILE = no
USE_SMART_BUILD = yes

# Stack sizes (bytes) for the ARM exception stacks.
USE_SYSTEM_STACKSIZE = 0x800
USE_PROCESS_STACKSIZE = 0x800
USE_IRQ_STACKSIZE = 0x400
USE_FIQ_STACKSIZE = 0x100
USE_ABT_STACKSIZE = 0x100
USE_UND_STACKSIZE = 0x100
ifeq ($(GDB_EXCEPTION_TEST),1)
USE_UND_STACKSIZE = 0x2000
endif
ifeq ($(GDB_USB_INSPECT),1)
USE_UND_STACKSIZE = 0x2000
endif
USE_SVC_STACKSIZE = 0x100

# ARM-specific options here.
AOPT =
TOPT = -marm -DTHUMB
CWARN = -Wall -Wextra -Wundef -Wstrict-prototypes
CPPWARN = -Wall -Wextra -Wundef
# mbedTLS config: force-include cfg/mbedtls_config.h in every TU; its
# MBEDTLS_CONFIG_H guard then suppresses mbedtls's default config.
UDEFS = -DSHELL_CMD_TEST_ENABLED=FALSE -DLFS_NO_DEBUG=1 -DLFS_NO_WARN=1 -DLFS_CONFIG=nand_lfs_config.h -DUSE_TLSF_HEAP=1 -include $(CURDIR)/cfg/mbedtls_config.h
UDEFS += -DIMX23_HELLO_SHELL_ONLY=$(SHELL_ONLY)
UDEFS += -DSHELL_USE_HISTORY=TRUE -DSHELL_USE_ESC_SEQ=TRUE -DSHELL_MAX_ARGUMENTS=6 -DSHELL_USE_COMPLETION=TRUE
ifeq ($(BOOT_TRACE),1)
UDEFS += -DIMX23_BOOT_TRACE=1
endif
ifeq ($(GDB_EXCEPTION_TEST),1)
UDEFS += -DGDB_EXCEPTION_TEST=1
endif
ifeq ($(GDB_USB_INSPECT),1)
UDEFS += -DGDB_USB_INSPECT=1
endif
ifeq ($(GDB_USB_EXECUTE),1)
UDEFS += -DGDB_USB_EXECUTE=1
endif
UADEFS =
UINCDIR = mbedtls
ULIBDIR =
ULIBS =

RULESPATH = $(CHIBIOS)/os/common/startup/ARM/compilers/GCC

##############################################################################
# Build rules
##############################################################################

# BUILDDIR is normally set by rules.mk; define it early for LDSCRIPT below.
ifeq ($(BUILDDIR),)
ifeq ($(SHELL_ONLY),1)
  BUILDDIR = build/$(BOARD)-shell
else
  BUILDDIR = build/$(BOARD)
endif
endif

DEPDIR = $(BUILDDIR)/.dep

include $(RULESPATH)/rules.mk

ifeq ($(GDB_USB_INSPECT),1)
$(BUILDDIR)/$(PROJECT).elf: gdb_usb_protected.ld
endif

##############################################################################
# Linker script preprocessing: board.h #defines -> memory layout.
# NOTE: this rule must stay after the rules.mk include so that "all" remains
# the default goal.
##############################################################################

IMX23_DEV_DIR = $(CHIBIOS)/os/common/startup/ARM/devices/IMX23

$(LDSCRIPT): $(STARTUPLD)/IMX23.ld $(BOARDINC)/board.h
	@echo "Preprocessing linker script for board $(BOARD)"
	@mkdir -p $(BUILDDIR)
	$(TRGT)gcc -E -P -x c -D__IMX23_LDSCRIPT__ \
	  -I$(BOARDINC) -I$(IMX23_DEV_DIR) \
	  $(STARTUPLD)/IMX23.ld -o $@
ifeq ($(GDB_USB_INSPECT),1)
	@test "$$(grep -c '^INCLUDE rules.ld$$' $@)" -eq 1 || \
	  { echo "Expected exactly one rules.ld inclusion in $@" >&2; exit 1; }
	sed -i 's|^INCLUDE rules.ld$$|INCLUDE $(CURDIR)/gdb_usb_protected.ld\nINCLUDE rules.ld|' $@
endif

##############################################################################
# Custom rules
##############################################################################

# Load with the bootstream (ROM USB boot): the .bin is written to
# 0x40000000 and the ROM CALLs it. Adjust to your bootstream tool.
upload: $(BUILDDIR)/$(PROJECT).bin
	@echo "Load $(BUILDDIR)/$(PROJECT).bin at 0x40000000 and jump (bootstream)"

# Create an .sb bootstream (i.MX23 ROM USB boot) from the ELF and print the
# sb_loader command to push it over USB HID recovery mode.
# bootlets/$(BOARD)/bootlets.bd is a template: %CHIBIOS_ELF% is replaced at
# build time with the absolute path of the built ELF (elftosb resolves the
# other source paths relative to the make working directory).
# env -u LD_LIBRARY_PATH: elftosb is C++ and must not pick up a foreign
# libstdc++ from LD_LIBRARY_PATH.
elftosb: $(BUILDDIR)/$(PROJECT).elf $(BUILDDIR)/$(PROJECT).bin
	sed -e 's|%CHIBIOS_ELF%|$(CURDIR)/$(BUILDDIR)/$(PROJECT).elf|g' \
	    -e 's|%CHIBIOS_BIN%|$(CURDIR)/$(BUILDDIR)/$(PROJECT).bin|g' \
	    bootlets/$(BOARD)/bootlets.bd > $(BUILDDIR)/bootlets.bd
	env -u LD_LIBRARY_PATH tools/elftosb --debug --zero-key \
	    -c $(BUILDDIR)/bootlets.bd -o $(BUILDDIR)/$(PROJECT).sb
	@echo "sudo tools/sb_loader -d -p hid $(BUILDDIR)/$(PROJECT).sb"

.PHONY: upload elftosb
