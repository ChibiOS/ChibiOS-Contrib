# List of all the board related files.
BOARDSRC = $(CHIBIOS_CONTRIB)/os/hal/boards/GENERIC_MPC5645S/board.c

# Required include directories
BOARDINC = $(CHIBIOS_CONTRIB)/os/hal/boards/GENERIC_MPC5645S

# Shared variables
ALLCSRC += $(BOARDSRC)
ALLINC  += $(BOARDINC)
