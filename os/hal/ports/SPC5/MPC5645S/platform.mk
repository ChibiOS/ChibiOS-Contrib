# List of all the MPC5645S platform files.
PLATFORMSRC = $(CHIBIOS_CONTRIB)/os/hal/ports/SPC5/MPC5645S/hal_lld.c \
              $(CHIBIOS_CONTRIB)/os/hal/ports/SPC5/LLD/SIUL_MPC56xxS/hal_pal_lld.c \
              $(CHIBIOS)/os/hal/ports/SPC5/LLD/STM_v1/hal_st_lld.c

# Required include directories
PLATFORMINC = $(CHIBIOS_CONTRIB)/os/hal/ports/SPC5/MPC5645S \
              $(CHIBIOS_CONTRIB)/os/hal/ports/SPC5/LLD/SIUL_MPC56xxS \
              $(CHIBIOS)/os/hal/ports/SPC5/LLD/STM_v1

# Shared variables
ALLCSRC += $(PLATFORMSRC)
ALLINC  += $(PLATFORMINC)
