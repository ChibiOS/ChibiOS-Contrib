*****************************************************************************
** SN32F2xx drivers build test.                                            **
*****************************************************************************

This project builds the SN32 port for each supported family, with all the
drivers its platform.mk file includes enabled:

- SN32F240:  PAL, ST, USB, GPT, PWM, EFL
- SN32F240B: the above, plus SPI, I2C, WDG, SERIAL, UART, ADC
- SN32F240C: same as SN32F240B
- SN32F260:  PAL, ST, USB, GPT, PWM, EFL, SPI, I2C, WDG
- SN32F290:  same as SN32F240B

It exists so that CI compiles the SN32 drivers. The application only starts
the HAL and the kernel, it does not test the drivers on hardware.
