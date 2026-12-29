# Copyright (C) 2026 Ricardo Arcos
# SPDX-License-Identifier: Apache-2.0
# ZUOYA GMK68 board files.
BOARDSRC = $(CHIBIOS_CONTRIB)/os/hal/boards/ZUOYA_GMK68/board.c
BOARDINC = $(CHIBIOS_CONTRIB)/os/hal/boards/ZUOYA_GMK68

ALLCSRC += $(BOARDSRC)
ALLINC  += $(BOARDINC)
