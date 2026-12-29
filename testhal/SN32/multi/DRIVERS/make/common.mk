##############################################################################
# Common part of the SN32 builds. SN32_FAMILY and SN32_STARTUP are set by the
# makefile of each family.
#

USE_OPT                  ?= -O2 -ggdb -fomit-frame-pointer -falign-functions=16
USE_COPT                 ?=
USE_CPPOPT               ?= -fno-rtti
USE_LINK_GC              ?= yes
USE_LDOPT                ?=
USE_LTO                  ?= no
USE_VERBOSE_COMPILE      ?= no
# All the drivers are compiled, enabled or not.
USE_SMART_BUILD          ?= no
USE_PROCESS_STACKSIZE    ?= 0x200
USE_EXCEPTIONS_STACKSIZE ?= 0x200
USE_FPU                  ?= no

# Project name and target settings.
PROJECT = ch
MCU     = cortex-m0

# Imported source files and paths.
CHIBIOS         := ../../../../../ChibiOS
CHIBIOS_CONTRIB := ../../../..
CONFDIR         := ./cfg
BUILDDIR        := ./build/$(SN32_FAMILY)
DEPDIR          := ./.dep/$(SN32_FAMILY)

# Licensing files.
include $(CHIBIOS)/os/license/license.mk
# Startup files.
include $(CHIBIOS_CONTRIB)/os/common/startup/ARMCMx/compilers/GCC/mk/$(SN32_STARTUP)
# HAL-OSAL files.
include $(CHIBIOS)/os/hal/hal.mk
include $(CHIBIOS_CONTRIB)/os/hal/ports/SN32/$(SN32_FAMILY)/platform.mk
include $(CHIBIOS_CONTRIB)/os/hal/boards/SN_$(SN32_FAMILY)/board.mk
include $(CHIBIOS)/os/hal/osal/rt-nil/osal.mk
# RTOS files.
include $(CHIBIOS)/os/rt/rt.mk
include $(CHIBIOS)/os/common/ports/ARMv6-M/compilers/GCC/mk/port.mk

# Linker script file.
LDSCRIPT = $(STARTUPLD_CONTRIB)/$(SN32_FAMILY).ld

# The SN32 driver.mk files add most drivers to PLATFORMSRC and PLATFORMINC,
# which platform.mk does not add to the shared variables.
CSRC    = $(ALLCSRC) $(PLATFORMSRC) main.c
CPPSRC  = $(ALLCPPSRC)
ASMSRC  = $(ALLASMSRC)
ASMXSRC = $(ALLXASMSRC)
INCDIR  = $(CONFDIR) $(ALLINC) $(PLATFORMINC)

# Warning options.
CWARN   = -Wall -Wextra -Wundef -Wstrict-prototypes
CPPWARN = -Wall -Wextra -Wundef

# User section.
UDEFS   = $(SN32_DEFS)
UADEFS  =
UINCDIR =
ULIBDIR =
ULIBS   =

RULESPATH = $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC/mk
include $(RULESPATH)/arm-none-eabi.mk
include $(RULESPATH)/rules.mk
