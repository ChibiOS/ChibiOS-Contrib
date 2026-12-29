*****************************************************************************
** ChibiOS/RT port for PowerPC e200z4 MPC5645S.                            **
*****************************************************************************

** TARGET **

The demo runs on any MPC5645S board, no external connections are required
except the JTAG port. The pads are left in their after reset state.

The default settings require an 8MHz crystal. With a different one, change
SPC5_XOSC_CLK in board.h and the SPC5_FMPLLx settings in mcuconf.h.

** The Demo **

The demo tests the system clock setting and the interrupts then executes the
ChibiOS/RT and ChibiOS/LIB test suites, this takes about one minute. The
results are left in the following variables:

- demo_state,   1=started, 2=testing, 3=passed, 4=failed.
- demo_irqs,    served software interrupts, 100 is expected.
- demo_sysclk,  system clock in Hertz, 124000000 is expected.
- demo_seconds, seconds counter, compare it with a clock in order to verify
                the crystal and PLL settings.
- demo_log,     test suites report, zero terminated text.

A LED can be toggled every second by defining LINE_LED in board.h.

** Build Procedure **

Run make with a powerpc-linux-gnu GCC toolchain in the PATH, or set TRGT to
use another toolchain prefix. This produces Book-E code.

- USE_VLE=yes,  produces VLE code, it requires a VLE toolchain, the default
                prefix is powerpc-eabivle-.
- USE_GRAM=yes, places the application in the graphics RAM. It can only be
                started by a debugger, the flash is not modified.

Run "make clean" when changing an option.

** JTAG Procedure **

The debugger must support the e200z4 core. Start with the graphics RAM image,
it does not require to erase the flash. Before programming the other image,
save the flash content if it could be needed again, the image is placed at
address zero and replaces the existing boot sector.

1) Reset the device and halt the core before any code is executed. The clocks
   initialization only works after a reset, repeat this before each run.
2) Map the memory. After reset the MMU only maps the last 4kB of the address
   space, usually the debugger initialization script creates a 4GB entry. The
   VLE attribute of this entry must match the build: set with USE_VLE=yes,
   not set in the default mode. An exception on the first instructions means
   that the attribute is wrong.
3) Load ch.elf.
4) Set the PC to _reset_address, not required if the image is in flash and
   the device is started by a normal reset.
5) Run for about one minute, halt then inspect the above variables. Using GDB:

     p demo_state
     p demo_irqs
     p demo_sysclk
     p demo_seconds
     printf "%s", demo_log

   Then resume for some seconds and verify that demo_seconds increases. The RAM
   keeps its content across a reset, if it does not increase then the values
   could be those of a previous run.

If demo_state is zero, or if demo_seconds does not increase, then the start
failed, look at the PC:

- halSPCSetRunMode(), it could be inlined in spc_clock_init(), the crystal or
  a PLL is not starting. ME_GS (0xC3FDC000) shows the stable clock sources,
  S_FXOSC is 0x20 and S_FMPLL0 is 0x40.
- chSysHalt(), the clock settings have been rejected or the device was not in
  DRUN mode, the reset at step 1 is missing.
- _unhandled_exception(), SRR0 is the address of the failed instruction.

** Notes **

The watchdog is disabled by the startup code, see SPC5_DISABLE_WATCHDOG in
mcuconf.h.
