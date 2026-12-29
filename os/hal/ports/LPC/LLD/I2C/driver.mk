# There is no hardware driver, set USE_HAL_I2C_FALLBACK = yes for the SW driver.
ifeq ($(USE_HAL_I2C_FALLBACK),yes)
  ifeq ($(USE_SMART_BUILD),yes)
    ifneq ($(findstring HAL_USE_I2C TRUE,$(HALCONF)),)
      PLATFORMSRC += $(CHIBIOS_CONTRIB)/os/hal/lib/fallback/I2C/hal_i2c_lld.c
    endif
  else
    PLATFORMSRC += $(CHIBIOS_CONTRIB)/os/hal/lib/fallback/I2C/hal_i2c_lld.c
  endif
  PLATFORMINC += $(CHIBIOS_CONTRIB)/os/hal/lib/fallback/I2C
endif
