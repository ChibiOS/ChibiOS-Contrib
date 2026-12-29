# SN32F290 build.
SN32_FAMILY  = SN32F290
SN32_STARTUP = startup_sn32f29x.mk

# Free running system timer, the other families use the periodic one.
SN32_DEFS    = -DCH_CFG_ST_TIMEDELTA=2 -DCH_CFG_ST_RESOLUTION=16

include ./make/common.mk
