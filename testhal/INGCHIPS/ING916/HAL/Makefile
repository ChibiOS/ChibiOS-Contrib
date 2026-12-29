##############################################################################
# Copyright (C) 2026 Ricardo Arcos
# SPDX-License-Identifier: Apache-2.0
#
# ING916 ChibiOS port: HAL driver test (GPT, WDG, ADC, SERIAL, SPI, I2C,
# PWM, power saving), driven over USB serial, on the ZUOYA GMK68.
#
#   make            build build/ing916_haltest.{elf,bin} and the update file
#                   build/ing916_haltest_update.bin (128-byte INGCHIPS header + app)
#                   for the vendor USB bootloader
#

# Compiler options here.
ifeq ($(USE_OPT),)
  USE_OPT = -O2 -ggdb -fomit-frame-pointer -falign-functions=16
endif

# C specific options here (added to USE_OPT).
ifeq ($(USE_COPT),)
  USE_COPT =
endif

# C++ specific options here (added to USE_OPT).
ifeq ($(USE_CPPOPT),)
  USE_CPPOPT = -fno-rtti
endif

# Enable this if you want the linker to remove unused code and data.
ifeq ($(USE_LINK_GC),)
  USE_LINK_GC = yes
endif

# Linker extra options here.
ifeq ($(USE_LDOPT),)
  USE_LDOPT =
endif

# Enable this if you want link time optimizations (LTO).
ifeq ($(USE_LTO),)
  USE_LTO = no
endif

# Enable this if you want to see the full log while compiling.
ifeq ($(USE_VERBOSE_COMPILE),)
  USE_VERBOSE_COMPILE = no
endif

# If enabled, this option makes the build process faster by not compiling
# modules not used in the current configuration.
ifeq ($(USE_SMART_BUILD),)
  USE_SMART_BUILD = yes
endif

# Stack size for the main() thread (process stack) and for exceptions.
ifeq ($(USE_PROCESS_STACKSIZE),)
  USE_PROCESS_STACKSIZE = 0x800
endif
ifeq ($(USE_EXCEPTIONS_STACKSIZE),)
  USE_EXCEPTIONS_STACKSIZE = 0x600
endif

# FPU: the ING916 is a Cortex-M4F. The platform binary is not linked, and no
# platform call used here passes floating point values, so hard float is
# fine (it is what QMK uses for Cortex-M4F boards).
ifeq ($(USE_FPU),)
  USE_FPU = hard
endif

##############################################################################
# Project, target, sources and paths
#

PROJECT = ing916_haltest
MCU     = cortex-m4

CHIBIOS         := ../../../../../ChibiOS
CHIBIOS_CONTRIB := ../../../..
CONFDIR      := ./cfg
BUILDDIR     := ./build
DEPDIR       := ./.dep

# Licensing files.
include $(CHIBIOS)/os/license/license.mk
# Startup files.
include $(CHIBIOS_CONTRIB)/os/common/startup/ARMCMx/compilers/GCC/mk/startup_ing916.mk
# HAL-OSAL files (optional).
include $(CHIBIOS)/os/hal/hal.mk
include $(CHIBIOS_CONTRIB)/os/hal/ports/INGCHIPS/ING916/platform.mk
include $(CHIBIOS_CONTRIB)/os/hal/boards/ZUOYA_GMK68/board.mk
include $(CHIBIOS)/os/hal/osal/rt-nil/osal.mk
# RTOS files (optional).
include $(CHIBIOS)/os/rt/rt.mk
include $(CHIBIOS)/os/common/ports/ARMv7-M/compilers/GCC/mk/port.mk
include $(CHIBIOS)/os/hal/lib/streams/streams.mk

# Define linker script file here.
LDSCRIPT = $(STARTUPLD_CONTRIB)/ING9168xx_app.ld

# C sources.
CSRC = $(ALLCSRC) \
       usbcfg.c \
       main.c

# C++ sources.
CPPSRC = $(ALLCPPSRC)

# List ASM source files here.
ASMSRC = $(ALLASMSRC)

# List ASM with preprocessor source files here.
ASMXSRC = $(ALLXASMSRC)

# Inclusion directories.
INCDIR = $(CONFDIR) $(ALLINC)

# Define C warning options here.
CWARN = -Wall -Wextra -Wundef -Wstrict-prototypes

# Define C++ warning options here.
CPPWARN = -Wall -Wextra -Wundef

##############################################################################
# Start of user section
#

# List all user C define here, like -D_DEBUG=1
UDEFS = $(PLATFORMDEFS_ING916)

# Define ASM defines here
UADEFS =

# List all user directories here
UINCDIR =

# List the user directory to look for the libraries here. The generated
# platform symbol script is found through it.
ULIBDIR = $(STARTUPLD_CONTRIB)

# List all user libraries here
ULIBS =

#
# End of user section
##############################################################################

##############################################################################
# Common rules
#

RULESPATH = $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC/mk
include $(RULESPATH)/arm-none-eabi.mk
include $(RULESPATH)/rules.mk

#
# Common rules
##############################################################################

##############################################################################
# Custom rules
#

# The update file for the vendor USB bootloader (128-byte INGCHIPS header +
# app), loaded by a tool speaking its protocol (such as gmk68flash). The
# header's fixed fields default to those the GMK68's bootloader accepts; set
# UPDATE_TEMPLATE to an update file to take them from it instead.
MKUPDATE_FLAGS := $(if $(UPDATE_TEMPLATE),--template $(UPDATE_TEMPLATE))

POST_MAKE_ALL_RULE_HOOK: $(BUILDDIR)/$(PROJECT)_update.bin

$(BUILDDIR)/$(PROJECT)_update.bin: $(BUILDDIR)/$(PROJECT).bin $(CHIBIOS_CONTRIB)/tools/ingchips/mkupdate.py
	python3 -I $(CHIBIOS_CONTRIB)/tools/ingchips/mkupdate.py $(MKUPDATE_FLAGS) $< $@

#
# Custom rules
##############################################################################
