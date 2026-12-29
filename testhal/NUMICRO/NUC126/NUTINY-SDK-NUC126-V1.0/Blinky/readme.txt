*****************************************************************************
** ChibiOS/HAL - Blinky demo for NUC126.                                   **
*****************************************************************************

** TARGET **

The demo runs on a NUTINY-SDK-NUC126-V1.0 board with a NUC126VG4AE MCU.

** The Demo **

The application demonstrates the use of the NUC126 platform driver, and a little
bit of the PAL. A successful run of the test involves the on-board LED blinking at .5 Hz
(on for 1 second, then off for one second).

** Board Setup **

- None

** Build Procedure **

Run make with an arm-none-eabi GCC toolchain in the PATH, or set TRGT to use
another toolchain prefix.
