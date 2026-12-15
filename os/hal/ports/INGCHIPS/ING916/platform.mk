# Copyright (C) 2026 Ricardo Arcos
# SPDX-License-Identifier: Apache-2.0
# ChibiOS HAL port for INGCHIPS ING916.
#
# Needs:
#   CHIBIOS          ChibiOS tree
#   CHIBIOS_CONTRIB  ChibiOS-Contrib tree
#   INGCHIPS_SDK     INGCHIPS SDK files (default: the copy in os/common/ext)
#
# The port uses the SDK's register definitions (ingsoc.h) and a few of its
# FWlib drivers (Apache-2.0) for clock gating, pin control, SPI and DMA (the
# DMA driver needs the PWM one), the key scanner, the ADC (its calibration),
# and its flash routines (BSP/eflash.c, which call the chip's mask ROM). Those
# SDK sources are compiled through the ing916_sdk_*.c wrappers.
#
# HAL drivers: PAL, ST, USB, EFL, GPT (TMR0-2), WDG, ADC, SERIAL (UART0-1),
# SPI (SPI0-1), I2C (I2C0-1) and PWM. Each is built only when halconf.h
# enables it, and all but PAL, ST, USB and EFL also need their
# ING916_*_USE_* switches in mcuconf.h.
#
# ing916_gen_os.c is part of the platform: it is the gen_os_driver_t the
# INGCHIPS platform binary needs to start the app (it needs ChibiOS/RT).
# ing916_power.c (the platform's sleep and deep sleep, from the idle hook),
# ing916_rescue.c and ing916_2p4g.c (the proprietary 2.4 GHz mode, see
# os/various/ingchips/ING916_2P4G.md) are optional; unused, they are dropped by the linker.
#
# The app links against the platform binary's API at fixed addresses: the
# linker script (startup_ing916.mk) includes them, generated from the
# bundle's apis.json by tools/ingchips/apis2ld.py.

INGCHIPS_SDK  ?= $(CHIBIOS_CONTRIB)/os/common/ext/INGCHIPS
ING916_HAL    := $(CHIBIOS_CONTRIB)/os/hal/ports/INGCHIPS/ING916

PLATFORMSRC := $(ING916_HAL)/hal_lld.c \
               $(ING916_HAL)/ing916_irq.c \
               $(ING916_HAL)/hal_st_lld.c \
               $(ING916_HAL)/hal_pal_lld.c \
               $(ING916_HAL)/hal_usb_lld.c \
               $(ING916_HAL)/hal_efl_lld.c \
               $(ING916_HAL)/hal_gpt_lld.c \
               $(ING916_HAL)/hal_wdg_lld.c \
               $(ING916_HAL)/hal_adc_lld.c \
               $(ING916_HAL)/hal_serial_lld.c \
               $(ING916_HAL)/hal_spi_v2_lld.c \
               $(ING916_HAL)/hal_i2c_lld.c \
               $(ING916_HAL)/hal_pwm_lld.c \
               $(CHIBIOS_CONTRIB)/os/various/ingchips/ing916_gen_os.c \
               $(CHIBIOS_CONTRIB)/os/various/ingchips/ing916_power.c \
               $(CHIBIOS_CONTRIB)/os/various/ingchips/ing916_rescue.c \
               $(CHIBIOS_CONTRIB)/os/various/ingchips/ing916_2p4g.c \
               $(ING916_HAL)/ing916_sdk_sysctrl.c \
               $(ING916_HAL)/ing916_sdk_pinctrl.c \
               $(ING916_HAL)/ing916_sdk_gpio.c \
               $(ING916_HAL)/ing916_sdk_ssp.c \
               $(ING916_HAL)/ing916_sdk_dma.c \
               $(ING916_HAL)/ing916_sdk_pwm.c \
               $(ING916_HAL)/ing916_sdk_keyscan.c \
               $(ING916_HAL)/ing916_sdk_eflash.c \
               $(ING916_HAL)/ing916_sdk_adc.c

PLATFORMINC := $(CHIBIOS)/os/hal/ports/common/ARMCMx \
               $(ING916_HAL) \
               $(CHIBIOS_CONTRIB)/os/various/ingchips \
               $(INGCHIPS_SDK)/src/FWlib \
               $(INGCHIPS_SDK)/src/BSP \
               $(INGCHIPS_SDK)/src/Tools \
               $(INGCHIPS_SDK)/bundles/noos_mini/inc

# The platform API headers check for these.
PLATFORMDEFS_ING916 := -DUSE_STDPERIPH_DRIVER

# Shared variables
ALLCSRC += $(PLATFORMSRC)
ALLINC  += $(PLATFORMINC)
