# List of the ChibiOS e200z4 MPC5645S startup files.
STARTUPSRC =

STARTUPASM = $(CHIBIOS_CONTRIB)/os/common/startup/e200/devices/MPC5645S/boot.S \
             $(CHIBIOS)/os/common/startup/e200/compilers/GCC/vectors.S \
             $(CHIBIOS)/os/common/startup/e200/compilers/GCC/crt0.S

STARTUPINC = $(CHIBIOS)/os/common/portability/GCC \
             $(CHIBIOS)/os/common/startup/e200/compilers/GCC \
             $(CHIBIOS_CONTRIB)/os/common/startup/e200/compilers/GCC \
             $(CHIBIOS_CONTRIB)/os/common/startup/e200/devices/MPC5645S

STARTUPLD  = $(CHIBIOS)/os/common/startup/e200/compilers/GCC/ld
STARTUPLD_CONTRIB = $(CHIBIOS_CONTRIB)/os/common/startup/e200/compilers/GCC/ld

# The e200 assembler files use VLE mnemonics, without VLE those are translated
# to the Book-E instructions by this header.
ifneq ($(USE_VLE),yes)
  DADEFS += -include booke.h
endif

# Shared variables
ALLXASMSRC += $(STARTUPASM)
ALLCSRC    += $(STARTUPSRC)
ALLINC     += $(STARTUPINC)
