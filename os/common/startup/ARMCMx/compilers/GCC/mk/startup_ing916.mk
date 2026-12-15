# Copyright (C) 2026 Ricardo Arcos
# SPDX-License-Identifier: Apache-2.0
# ChibiOS startup files for an app on top of the INGCHIPS ING916 platform.
#
# Needs:
#   CHIBIOS          ChibiOS tree
#   CHIBIOS_CONTRIB  ChibiOS-Contrib tree
#   INGCHIPS_SDK     INGCHIPS SDK files (default: the copy in os/common/ext)

INGCHIPS_SDK ?= $(CHIBIOS_CONTRIB)/os/common/ext/INGCHIPS

STARTUPSRC = $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC/crt1.c

STARTUPASM = $(CHIBIOS_CONTRIB)/os/common/startup/ARMCMx/compilers/GCC/crt0_ing916.S

STARTUPINC = $(CHIBIOS)/os/common/portability/GCC \
             $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC \
             $(CHIBIOS_CONTRIB)/os/common/startup/ARMCMx/devices/ING916 \
             $(CHIBIOS)/os/common/ext/ARM/CMSIS/Core/Include \
             $(INGCHIPS_SDK)/src/StartUP/ing916 \
             $(INGCHIPS_SDK)/src

# The ChibiOS rules_*.ld files live in STARTUPLD; the device script and the
# platform API addresses it includes live in STARTUPLD_CONTRIB, which the
# link must search (ULIBDIR).
STARTUPLD         = $(CHIBIOS)/os/common/startup/ARMCMx/compilers/GCC/ld
STARTUPLD_CONTRIB = $(CHIBIOS_CONTRIB)/os/common/startup/ARMCMx/compilers/GCC/ld

# Shared variables
ALLXASMSRC += $(STARTUPASM)
ALLCSRC    += $(STARTUPSRC)
ALLINC     += $(STARTUPINC)
