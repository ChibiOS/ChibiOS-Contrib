PLATFORMSRC += $(CHIBIOS_CONTRIB)/os/hal/ports/ES32/LLD/TIMv2/hal_st_lld.c

ifeq ($(USE_SMART_BUILD),yes)
ifneq ($(findstring HAL_USE_PWM TRUE,$(HALCONF)),)
PLATFORMSRC += $(CHIBIOS_CONTRIB)/os/hal/ports/ES32/LLD/TIMv2/hal_pwm_lld.c
endif
else
PLATFORMSRC += $(CHIBIOS_CONTRIB)/os/hal/ports/ES32/LLD/TIMv2/hal_pwm_lld.c
endif

# Headers are shared with TIMv1.
PLATFORMINC += $(CHIBIOS_CONTRIB)/os/hal/ports/ES32/LLD/TIMv1
