# ChibiOS port for the INGCHIPS ING916 (ING9168x)

A ChibiOS/RT and HAL port for the INGCHIPS ING9168x family (Cortex-M4F, up to 112 MHz, Bluetooth LE), as found in the
ZUOYA GMK68 keyboard, on which everything here was tested. QMK runs on it there, wired, over Bluetooth LE and in
INGCHIPS's proprietary 2.4 GHz mode.

## How the port fits on the chip

The ING916 doesn't boot the app directly. It boots the INGCHIPS **platform binary** (at 0x02002000), which owns the
vector table and the Bluetooth stack, and which ships on the chip. The port runs on the `noos_mini` bundle v2.3.39;
the platform binary is not part of this repository and is not linked into the app: the app calls it at fixed
addresses, listed in `os/common/startup/ARMCMx/compilers/GCC/ld/ING9168xx_noos_mini_2_3_39.ld` (generated from the
bundle's `apis.json` by `tools/ingchips/apis2ld.py`). The linker warns "Forcing branch to absolute symbol in Thumb
mode" for each such call; the addresses carry the Thumb bit and the calls are right.

The platform starts the app in two calls, and the port splits ChibiOS's startup across them (`crt0_ing916.S`):

| Step | What happens |
| --- | --- |
| Word 1 of the app image (0x02027000), called like a C function on the platform's stack | FPU setup, `.data`/`.bss`, `__early_init()`, constructors, then `ing916_app_entry()`, which returns a `gen_os_driver_t`: the platform's interface to the OS (timers, tasks, queues, critical sections) |
| `os_start()` from that driver, which never returns | Moves threads to the process stack and exceptions to the main stack, then calls `main()`: from there on an ordinary ChibiOS application |

`os/various/ingchips/ing916_gen_os.c` is that driver on ChibiOS/RT. It also runs the platform's BLE host task as a
ChibiOS thread (`ing916BleStart()`), for apps that use Bluetooth.

### Interrupts

The vector table stays the platform's. SysTick, PendSV and SVC reach ChibiOS through the driver's `tick_isr`,
`pendsv_isr` and `svc_isr`, which the v2.3.39 platform forwards with plain tail-jumps. Peripheral IRQs are callbacks
registered with the platform (`ing916IrqRegister()`), written as:

```c
ING916_IRQ_HANDLER(my_isr) {
  OSAL_IRQ_PROLOGUE();
  ...
  OSAL_IRQ_EPILOGUE();
  return 0U;
}
```

The platform's own handlers call OS services (`event_set`, `queue_send_msg`) from interrupts where no ChibiOS
epilogue runs. For those the driver signals with I-class calls and pends a spare IRQ (`ING916_RESCHEDULE_IRQ`, the
unused PDM block) whose handler is only a prologue and an epilogue. Hence two kernel settings, checked at compile
time:

* `CORTEX_SIMPLIFIED_PRIORITY TRUE`: the kernel lock is PRIMASK, since the platform's interrupts call into the OS
  and can't be kept above a BASEPRI threshold.
* `CH_CFG_ST_TIMEDELTA 0` with a tick rate that divides 32768, e.g. 1024 Hz: SysTick counts the 32 kHz real-time
  clock, as in the SDK's own RTOS ports. That clock comes from an internal RC oscillator, which ran 10.6 % fast
  untuned on the GMK68; `hal_lld_init()` tunes it with `platform_rt_rc_auto_tune()` (about 250 ms), after which the
  system time is within 0.2 % of real time. `ING916_TUNE_RT_RC = FALSE` skips that, for a board with a crystal.

The gen_os driver also needs `CH_CFG_USE_HEAP`, `CH_CFG_USE_DYNAMIC`, `CH_CFG_USE_WAITEXIT` and
`CH_CFG_USE_REGISTRY`; the platform allocates about 2.5 KB before the kernel starts
(`ING916_GEN_OS_EARLY_ARENA_SIZE`, 4096 by default).

## Drivers

Each driver is built when `halconf.h` enables it; all but PAL, ST, USB and EFL also need their `ING916_*_USE_*`
switch in `mcuconf.h`. Configs name their pads (`ING916_NO_PAD` for none); the pin controller allows each function on
some pads only, and a refused pad fails the driver's start.

| Driver | Hardware | Notes |
| --- | --- | --- |
| PAL | GPIO0/GPIO1, pads 0–41 | No pad events (callbacks and waits) yet. A pad whose output driver is on reads 0 as an input. |
| ST | SysTick on the 32 kHz clock | Periodic tick only. |
| USB | Synopsys DWC2, full speed | Same structures and API as ChibiOS's OTGv1 driver. Buffer DMA mode (the only one the SDK uses), one packet at a time through per-endpoint bounce buffers, so any buffer alignment works; endpoints 0–5, at most 64-byte packets, no isochronous endpoints. `ING916_USB_TRACE` records the first 128 driver events in `ing916_usb_trace`. |
| EFL | Embedded flash, 4 KB sectors | Exposes only a settings window, 0x02069000–0x02076FFF by default (`ING916_EFL_BASE`/`_SIZE`), so no call can reach the platform, the app or the vendor bootloader. Erase and program call the chip's mask ROM through the SDK's `eflash.c`. A sector erase takes 18.7 ms with no interrupt served; programming 256 bytes takes 10.5 ms with interrupts held off up to 4.2 ms. |
| GPT | TMR0–2 | 32-bit down counters, on the APB clock, the 24 MHz oscillator divided by 1–15 (one divider for all three), or the 32 kHz clock (`ING916_GPT_FREQ_32K`). |
| WDG | Two-stage watchdog | Stage lengths in `WDGConfig` (`ING916_WDG_STAGE1_*`, 2 ms–65536 s; `ING916_WDG_STAGE2_*`, 4–500 ms); nominal at 32768 Hz. |
| ADC | 14-bit SAR, channels 0–11 | Linear and circular conversions. `adcStart()` calibrates (about 2 ms), with the chip's factory data when there is a valid copy (`ing916AdcFactoryReady()`); `adcING916ToVolts()` converts. The port never writes the factory data sector (the SDK's getters may, so the port builds the SDK code with read-only ones). |
| SERIAL | UART0–1 (PL011) | Up to 1.5 Mbit/s, 5–8 data bits, parity, two stop bits, internal loopback. |
| SPI | SPI0 (AHB), SPI1 (APB) | HAL SPI v2, masters; 24 MHz or 12 MHz / 1–255, 1–32-bit frames, modes 0–3, MSB or LSB first. Reception needs an SCK pad (the controller samples MISO with its routed clock input). |
| I2C | I2C0–1 | Masters, 7-bit addresses, up to 1 MHz; write, read, and write then read with a repeated start, 1–256 bytes each. |
| PWM | Three channels | Output A, and its complement on B if `pad_b` is set; 24 MHz / 1–15 or 32 kHz, one clock for the block. No callbacks (the block has no interrupts). |

The port compiles a few of the SDK's FWlib drivers (sysctrl, pinctrl, gpio, ssp, dma, pwm, keyscan, adc) through the
`ing916_sdk_*.c` wrappers, with their warnings off, so that apps building with `-Werror` can use them.

## Platform support

In `os/various/ingchips/`, each optional except the gen_os driver; unused, the linker drops them.

* **`ing916_gen_os.c`**: the `gen_os_driver_t` and the BLE host thread. The idle host thread runs the platform's
  controller and waits for a message, a platform event or `ING916_BLE_HOST_IDLE_TICKS` (default 1), changeable at run
  time with `ing916BleSetIdleTicks()`; `ing916BleHostStats()` counts what ends the waits.
* **`ing916_power.c`**: the platform's sleep and deep sleep from the idle thread. `CH_CFG_IDLE_LOOP_HOOK` calls
  `ing916PowerIdle()`, which hands the ticks until the next virtual timer to the platform's sleep procedure, as the
  SDK's RT-Thread and LiteOS ports do; ChibiOS stays in tick mode and the ticks that passed are added afterwards,
  timed with `platform_get_us_time()` (the platform's sleep changes the SysTick, so counting it, as the SDK's
  FreeRTOS-derived ports do, made the system time run ten times too fast). After a deep sleep it restores what the
  sleep loses: pins (and GPIO interrupt settings), clock gates, enabled IRQs and the FPU's `FPCCR`. An app calls
  `ing916PowerStart()`/`ing916PowerStop()`, gives the idle thread a stack (`PORT_IDLE_THREAD_STACK_SIZE`, 1024 in the
  HAL test), starts the BLE controller before allowing deep sleep (the platform's sleep timer needs it), and stops
  the HAL drivers other than PAL and ST while deep sleep is allowed. Its `prepare` and `wakeup` callbacks run with
  interrupts masked inside the platform's sleep: they may read registers and call I-class functions only. Turn the
  platform's automatic clock reduction (`PLATFORM_CFG_AUTO_REDUCE_CLOCK_FREQ`) off while USB is in use: it stops USB
  while the chip sleeps.
* **`ing916_rescue.c`**: a fault, failed assertion or halt records what happened in `ing916_crash` and leaves for
  the vendor USB bootloader (or stops there, with `ING916_RESCUE_STOP`, for a debugger). `ing916JumpToBootloader()`
  also works from a running app: it disables and clears every NVIC interrupt (the platform keeps IRQ 9 enabled,
  which the bootloader never serves) and restores the pins saved at start-up. Before jumping, turn the USB PHY off for
  about 500 ms (`SYSCTRL_USBPhyConfig(0, 0)`): a soft disconnect alone isn't seen by the host reliably.
* **`ing916_2p4g.c`**: an open driver for INGCHIPS's proprietary 2.4 GHz mode (the master side: enter and leave the
  mode, channel, power, access address, one acknowledged transfer and its reply). It is written from
  `ING916_2P4G.md`, a description of the hardware's registers and sequences. That description was made by observing
  INGCHIPS's closed 2.4G library (`BLE_2P4G_Switch.lib` V1.2.2); no code of the library is included, and the driver
  needs neither the library nor its headers. Tested against the GMK68's stock dongle.

## Memory

| Range | Use |
| --- | --- |
| 0x02002000 | Platform binary (noos_mini v2.3.39) |
| 0x02027000 – 0x02069000 | App image |
| 0x02069000 – 0x02077000 | Settings, the EFL driver's device |
| 0x02078000 | Vendor USB bootloader (on the GMK68) |
| 0x20000000 – 0x200043B4 | Platform RAM |
| 0x200043B8 – 0x2000DE08 | App RAM |

## Building and loading

The demos and tests build like the rest of ChibiOS-Contrib, with `arm-none-eabi-gcc` and Python 3 (which only wraps
the image for the bootloader):

```sh
cd testhal/INGCHIPS/ING916/HAL
make
```

Each build gives `build/<project>.bin`, the raw app image for 0x02027000, and `build/<project>_update.bin`, the same
with the 128-byte header the vendor USB bootloader expects (`tools/ingchips/mkupdate.py`). The header's chip ID and
HW/SW strings default to those the GMK68's bootloader accepts; `make UPDATE_TEMPLATE=FILE` takes them from an update
file another bootloader accepts. A tool speaking the bootloader's protocol, such as
[gmk68flash](https://github.com/rarcos/gmk68flash), loads it.

**Set up a way back before loading anything.** The vendor bootloader can only be entered from a running app; an app
that dies early needs the chip's ROM loader and SWD to recover. The tests try to end in the bootloader whatever
happens, but can't cover everything.

The SDK files the port needs are copied, unmodified, into `os/common/ext/INGCHIPS` from a pinned commit of
[ING918XX_SDK_SOURCE](https://github.com/ingchips/ING918XX_SDK_SOURCE) by `tools/ingchips/vendor_sdk.sh`.

## Tests

All on the ZUOYA GMK68 (`os/hal/boards/ZUOYA_GMK68`). The keyboard has no debug output, so the first three report
through when they leave for the vendor bootloader (USB 36b0:33ff).

| Project | What it checks | Result |
| --- | --- | --- |
| `demos/INGCHIPS/RT-ING916-ZUOYA_GMK68` | The tick runs and matches the core clock within 3 %; 1000 thread switches; a ChibiOS ISR registered as a platform IRQ callback; a reschedule from a handler without a ChibiOS epilogue; heap; a virtual timer | Bootloader after about 4–5 s: passed; 10–12 s: a test failed (`selftest_result.failed_test`); under 1 s: a fault or halt; about 20 s: a test hung |
| `testhal/INGCHIPS/ING916/EFL` | Erase, program (unaligned, across a page, from flash), refusal of 0-to-1 writes, the neighbouring sector untouched; only the window's last sector is written | As above (`efl_result.failed_test`) |
| `testhal/INGCHIPS/ING916/USB_CDC` | Enumeration, control transfers both ways, bulk and interrupt endpoints: a CDC-ACM serial port (1209:0001) that echoes; `boot` leaves for the bootloader | Echoes |
| `testhal/INGCHIPS/ING916/HAL` | A console over USB serial (1209:0001): `gpt`, `wdg`, `adc`, `uart`, `spi`, `i2c`, `pwm`, `pads`, `efl` (interrupt hold-off), `keys` (loopbacks through held keys), `ds off`/`light`/`deep` (power saving and deep sleep), `boot` | Each command prints `ok` or `FAIL` |

Checked on the GMK68 with these tests and with QMK (2026-12-09 to 2026-12-15): all of the above; the UARTs, SPI
(both controllers, all modes, 8–32-bit frames) and PWM over loopbacks through the keyboard's matrix; I2C NACKs and
timeout recovery with nothing attached; 1 s sleeps within 0.8 ms over 10 s; deep sleeps woken by the timer, a key and
USB VBUS (with QMK: 143 sleeps of up to 1 s, all deep, 93.0 s asleep of 93.4 s); USB suspend, resume and remote
wake-up; the BLE host (pairing, typing and reconnection under QMK) and the 2.4 GHz driver.

Not checked yet:

* I2C transfers to a device (nothing was attached).
* Deep sleep while a BLE connection or advertising is active.
* RAM surviving `platform_reset()`, and the platform returning from a hard fault after its callback.
* Three back-to-back USB SETUP packets would be read wrongly.
* Holding the USB core soft-disconnected for over a second after `usbStart()` makes the host's first enumeration
  attempts fail; connecting at once (as QMK does) enumerates cleanly.

## Licence

The port is Apache-2.0, copyright (C) 2026 Ricardo Arcos; files derived from ChibiOS keep Giovanni Di Sirio's
copyright and say they were modified. The INGCHIPS SDK files are Apache-2.0 (`os/common/ext/INGCHIPS/LICENSE`). The
platform binary is closed and is not distributed here. The ChibiOS/RT kernel is GPLv3 (or commercial), so an image
that links it is GPLv3 as a whole.
