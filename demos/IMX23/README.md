<!--
    ChibiOS - Copyright (C) 2026 Xael South.

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
-->

# ChibiOS/RT on NXP i.MX23 (ARM926EJ-S)

Branches: `imx23` in both `ChibiOS` (master) and `ChibiOS-Contrib` (chibios-21.11.x).

Boot model: the ROM "bootstream" (USB boot) does power + DRAM init, copies the
`.bin` to `0x40000000` and jumps to it. `__early_init()` copies the 8 exception
vectors into OCRAM at `0x0`, disables MMU/caches and clears the CP15 V bit.

## Layout

- `ChibiOS/os/common/startup/ARM/devices/IMX23/` — armparams, `__early_init`, mem map
- `ChibiOS/os/common/startup/ARM/compilers/GCC/{mk/startup_imx23.mk,ld/IMX23.ld}` —
  the linker script is cpp-preprocessed with the board's `board.h`
- `ChibiOS-Contrib/os/hal/ports/IMX23/IMX23xx/` — platform:
  - `imx23.h` all register maps, `icoll.*` interrupt controller (+ `icoll_tramp.S`)
  - `hal_lld`, `hal_st_lld` (TIMROT 32kHz input, 1kHz periodic tick),
    `hal_pal_lld` (pinctrl),
    `hal_sio_lld` (DUART PL011 + AUART0/1), `hal_spi_lld` (SSP0/1, PIO),
    `hal_i2c_lld` (I2C0 PIO master), `hal_pwm_lld` (5 ch, 24MHz),
    `imx23_dma` (APBH/APBX CCW engine),
    `imx23_clock` (CPU 480/240/120 MHz + VDDD scaling),
    `imx23_lradc`, `imx23_gpmi_nand` + `imx23_romboot` (NAND + ROM boot writer)
  - NAND device helpers are in `os/various/devices_lib/nand/`.
- `ChibiOS-Contrib/os/hal/boards/IMX233_OLINUXINO_MINI/` — 64MB, `IMX23_RAM_SIZE 0x4000000`
- `ChibiOS-Contrib/os/hal/boards/IMX23_EVK/` — 128MB, LCD panel + ENC28J60 defines
- `ChibiOS-Contrib/os/various/devices_lib/ethernet/enc28j60_lld.c` — SPI MAC LLD
- `ChibiOS-Contrib/os/various/cli/` — shared shell commands, telnet, lwIP SIO and LittleFS TFTP services
- `ChibiOS-Contrib/demos/IMX23/RT-IMX23-HELLO/` — application with shell on the DUART;
  its `drivers/` directory contains the MXS DCP, LCDIF, PXP and audio drivers

RAM size: one `#define IMX23_RAM_SIZE` in the board's `board.h`
(`0x4000000` OLIMEX / `0x8000000` EVK); `heap_end` is 0x44000000 / 0x48000000.
OCRAM (32KB at 0x0) is a second linker region (`ram1`) for vectors/stacks.

## Build

Extract the supplied `ChibiOS/ext/lwip-2.1.2.7z` archive into `ChibiOS/ext/`
before building.

```sh
export PATH=/opt/arm-gnu-toolchain-12.3.rel1-x86_64-arm-none-eabi/bin:$PATH
cd ChibiOS-Contrib/demos/IMX23/RT-IMX23-HELLO
make -j8 BOARD=IMX233_OLINUXINO_MINI   # or BOARD=IMX23_EVK
# -> build/<BOARD>/ch.bin  (load at 0x40000000 via bootstream)
```

`SHELL_ONLY` now defaults to 1, so the LCD/LVGL/touch code is not compiled.
TODO: re-enable it later with `SHELL_ONLY=0`.

For the EVK, `make elftosb BOARD=IMX23_EVK` packages the binary together
with the power and DRAM bootlets as `build/IMX23_EVK/ch.sb`.
Each build directory has its own dependency files; use a fresh `BUILDDIR`
when switching from an older build created before this change.
For shell bring-up without the full display application, use
`make elftosb BOARD=IMX23_EVK SHELL_ONLY=1`. On the EVK,
Ethernet starts automatically except when booting from SD; USB starts
automatically, and NAND is not mounted automatically. This builds
`build/IMX23_EVK-shell/ch.sb` and exposes the built-in shell commands,
`devmem`, `fbtest`, `lvgltest`, `touchstat`, and `adc`. `fbtest` displays vertical color
bars; `lvgltest` starts the demo UI with CPU rendering, without PXP or touch.
Use `adc touch` for a raw touch reading, or `lvgltest touch` to enable
uncalibrated touch in the UI. `touchstat` reports
touch sample counts and cumulative handler, flush, and touch timings in system
ticks (1 ms in this demo). Touch conversions currently block the LVGL handler
while the electrodes settle. The LVGL thread defaults to a 512 KiB stack
(`IMX23_LVGL_THREAD_STACK`). Both display tests
use the local U-Boot's 480x272 panel timings and GPIO-controlled panel power
and backlight, not PWM. The color bars fit the connected panel, although the upstream
EVK device tree describes an 800x480 Seiko 43WVF1G instead. This mode uses
the LED rather than console messages for the heartbeat.

On the tested panel, the i.MX23 LRADC touch driver reported press/release and
plausible X/Y readings. The Y axis is inverted for that panel; touch coordinates
still need calibration and may differ on other panels.

For an initial ENC28J60 check in the shell-only EVK image, run `encprobe`.
It resets the Ethernet chip and reads its status, revision and PHY link over
SSP0 at 6 MHz using the native chip select. SSP0 and its pads are shared with
SD; do not use this probe while an SD card is in use. It does not test packet
traffic. `encarp` is a separate raw packet diagnostic: it resets the chip,
sends an ARP request from 192.168.200.2 to 192.168.200.1, and checks for a
reply. It does not configure a network interface or start lwIP.
The experimental USB RNDIS interface starts at boot at 192.168.201.2/24 on
the USB device port. Use `usbnet` to check its status. Configure the host side as
192.168.201.1/24. It shares the lwIP core with `encnet`; the default route
prefers USB when its link is up and falls back to Ethernet when available.
The `ifconfig`, `arp`, `ping`, and `tftp get`
commands work with either interface. RNDIS enumeration and traffic are not yet
production-qualified on the i.MX23. USB mass storage is not implemented.
On the EVK, Linux RNDIS enumeration and ping in both directions have been
tested alongside ENC28J60. A 4 MiB TFTP download over RNDIS also matched its
host SHA-256. The host RNDIS MAC is `02:00:00:00:00:01`,
and the board MAC is `02:00:00:00:00:02`.

The supplied udev rule gives the host RNDIS interface the stable name
`usbch0` and creates a `/dev/ttyUSBCH0` symlink for the CDC ACM interface.
Install it on the Linux host and reload udev, then reconnect the USB device:

```sh
sudo install -m 644 RT-IMX23-HELLO/99-chibios.rules /etc/udev/rules.d/
sudo udevadm control --reload-rules
```

For a Linux host using NetworkManager, create a persistent static configuration:

```sh
nmcli connection add type ethernet con-name imx23-rndis \
  ifname usbch0 802-3-ethernet.mac-address 02:00:00:00:00:01 \
  ipv4.method manual ipv4.addresses 192.168.201.1/24 \
  ipv4.never-default yes ipv6.method disabled connection.autoconnect yes
nmcli connection up imx23-rndis
ping -I usbch0 192.168.201.2
```

If the `imx23-rndis` profile already exists with the previous interface name,
update it with `nmcli connection modify imx23-rndis connection.interface-name usbch0`.
Without the udev rule, use the actual interface name instead. The rule only
names the interface; NetworkManager configures its address.

The same USB device also exposes an experimental CDC ACM serial interface.
On the tested Linux host it appears as `/dev/ttyACM0`. Once USB is configured, run
`usbserial echo` on the board console to echo bytes for ten seconds; it is a
test only, not a GDB server. Serial binary echo and Ethernet/USB ping were
tested together. An opt-in, inspection-only GDB mode is described below.

The rule also tells ModemManager not to probe that serial port. These demo
descriptors have no unique device serial number and use fixed MAC addresses;
the interface name and symlink are intended for one board at a time.
On the tested Linux host, the rule provided both names after a board reset;
the NetworkManager profile restored the address, and binary serial echo passed
while RNDIS ping was running. Before the rule was installed, unsolicited `AT`
bytes were observed after enumeration; none appeared during a ten-second
check with the rule installed. On USB unconfiguration, a blocked serial
reader was released and the controller's non-control endpoint status cleared;
serial echo and RNDIS ping worked after reconfiguration. A USB bus reset also
released a blocked serial reader and networking reconnected. Physical
disconnect and USB suspend/resume have not yet been validated.

The experimental `encnet` command starts lwIP on that same PIO path with
192.168.200.2/24 if it has not already started; `ifconfig`, `arp`, and `ping` use the shared network shell
commands. Basic ARP and bidirectional ping have been tested at 10 Mb/s
half-duplex, including packets spanning the RX ring. A 4 MiB TFTP transfer
also passed a SHA-256 comparison with the host. The PIO path is slow and
link changes have not yet been validated.
Interface creation previously stalled with a zero-length TCP/IP mailbox; the
demo now configures a mailbox capacity of 16. A netif-add timeout reports
stage 0 (callback not entered), 1
(netif creation entered), or 2 (driver initialization entered); reset the
board before retrying. Do not run SD alongside these commands.
The full demo's ENC28J60 MAC configuration and SPI driver are not yet
validated for this wiring; use the shell-only probe for Ethernet bring-up.

The shell-only EVK image also has a 16 MiB FatFs volume backed by the
shared RAM block device. It is formatted on first use and is lost on reset.
After `encnet`, use `tftp get test.bin` to download from 192.168.200.1,
or `tftp get <server-ip> <file>` for another server. Files are stored at the
RAM volume root. `ramfs ls` lists them, `ramfs sha256 <file>` calculates a
SHA-256 checksum, and `ramfs rm <file>` removes one. Downloads use a temporary
file and do not overwrite existing files; remove an old file before retrying.
The SHA-256 is printed after a download; compare it with a trusted host-side
checksum before using a file. Timeout and retransmission recovery remain
unvalidated on hardware.
Neither the RAM filesystem nor the download command writes NAND.
After `dhara mount`, use `cp ram:<name> nand:<name>` or
`cp nand:<name> ram:<name>` for binary copies between the two filesystems.
Names refer to the volume root. Existing destinations are refused unless
`cp -f` is used; forced copies truncate the destination, which may be lost if
the copy fails. `sha256sum ram:<name>` and `sha256sum nand:<name>` calculate
file checksums.
FatFs sources are supplied by ChibiOS as `ext/fatfs-0.14b_patched.7z` and
must be extracted under `ChibiOS/ext/fatfs/` before building this image.

Use `settings list`, `settings get <key>`, and `settings set <key> <value>`
to inspect or change `net.ip`, `net.netmask`, `net.gateway`, `net.mac`, and
`tftp.server` and `syslog.server`. Settings are volatile. Network values are
snapshotted at `encnet` startup, which is automatic on EVK except when booting
from SD; a reset restores defaults. The default
TFTP server is read when each download begins. The syslog server defaults to
192.168.200.1 and takes effect immediately.

The shared `os/various/cli/syslog.c` service owns console output and keeps the
last 32 log records in RAM. `syslog show` displays them, `syslog status` shows
the UDP and console error counters, and `syslog test <message>` creates a log
record. After `encnet` starts, new log records are forwarded as UDP syslog to
port 514; shell responses are not forwarded. Records created before networking
starts are kept locally but are not replayed. Network "ready" means the stack
was started, not that the link or server is reachable. A successful UDP send
does not confirm delivery. On the full demo only local logging is currently enabled.
The history and forwarding queues are bounded; overwrites, skipped messages,
queue drops and send failures are reported by `syslog status`.

The shell keeps a RAM-only command history. Use Up/Down (or Ctrl-P/Ctrl-N) to
recall commands. Ctrl-C does not interrupt a running command; commands execute
synchronously and do not yet support cooperative cancellation.

`os/various/openocd.mk` provides generic OpenOCD GDB-server, reset and flash
targets for a specified target configuration. The EVK's dedicated SJTAG is not
standard JTAG; do not use these targets on it until the adapter wiring and an
i.MX23 target configuration have been verified. In particular, the generic
flash target is not a replacement for the ROM USB bootstream loader.

An experimental **inspection-only** GDB connection is available on the EVK.
Build and flash the opt-in image, keeping its ELF for symbols:

```sh
make -C RT-IMX23-HELLO -j8 BOARD=IMX23_EVK SHELL_ONLY=1 \
  GDB_USB_INSPECT=1 BUILDDIR=build/gdb-running-rx elftosb
```

Wait for the USB device to enumerate, then run `gdbinspect` on the board
console. Within 30 seconds connect on the host:

```sh
gdb-multiarch RT-IMX23-HELLO/build/gdb-running-rx/ch.elf
```

In GDB run `target remote /dev/ttyUSBCH0`, inspect registers or SDRAM, use
`info threads` and `thread <number>` to select a ChibiOS thread, then `detach`
to resume. The snapshot supports up to 32 threads. Suspended threads expose
the registers saved by the ARM context switch (r4-r11, SP and PC); other
registers, including CPSR, are reported unavailable rather than guessed.
This mode stops all threads and interrupts at an explicit trap in the shell
command; its register context is the shell, not an arbitrary application
thread. It only permits reading registers and SDRAM. Breakpoints, stepping,
continue, writes and interrupting a running application are not implemented.
Thread inspection is limited to the snapshot at the
explicit trap. Networking cannot run while stopped. An EP0 control
request or USB bus event aborts the session so the normal USB handler can
resume; after an interrupted session rerun `gdbinspect`, or reset/reconnect
if the board requests it. Keep the CDC port exclusively for GDB. On the EVK,
real GDB thread selection and register/SDRAM reads, detach, abrupt host port
close, and a 15-second stop were tested; serial echo and both network links
recovered afterward.
During an eight-second stop with both links pinging, packets were delayed or
dropped and the ENC28J60 reported a transient pbuf allocation failure; both
links responded again after detach.
Physical cable disconnect and suspend/resume remain unverified.

While waiting for the initial GDB packet, endpoint reception is interrupt
driven and the application continues to run. The inspection build groups the
debugger, USB low-level driver and runtime
library code into a linker-defined region as groundwork for excluding that code
from software breakpoints. The serial queues are suspended while the polling
transport owns its endpoint.

Experimental execution control is separately enabled with:

```sh
make -C RT-IMX23-HELLO -j8 BOARD=IMX23_EVK SHELL_ONLY=1 \
  GDB_USB_INSPECT=1 GDB_USB_EXECUTE=1 \
  BUILDDIR=build/gdb-execute-eval2 elftosb
```

Use the same `gdbinspect` and GDB connection procedure with the ELF
from this build. For VS Code, open `RT-IMX23-HELLO` as the workspace and
select **ChibiOS GDB remote (serial)**. The launcher requires the C/C++
extension and `gdb-multiarch`; choose the ELF matching the flashed image.
It continues execution immediately after connecting, so set breakpoints before
starting it. The TCP configuration is a template only. The launcher is for
execution-enabled builds, not the inspection-only build above.

GDB can insert software breakpoints in unprotected application `.text`,
continue, and step by inserting temporary software breakpoints. Direct
remote single-step commands, register writes and memory writes are unsupported.
GDB cannot step into protected debugger, USB low-level driver or runtime code.
Breakpoints must be removed before resuming at their address. Nested undefined
exceptions are unsupported.

Stops in an unlocked user/system context include a thread snapshot. Other
exception contexts expose only a synthetic current context because the thread
registry may be inconsistent. Ctrl-C is handled by the shell monitor and stops
in that thread, not necessarily the application thread of interest; a
higher-priority thread that never yields can prevent the monitor from running.
Networking stops while GDB has stopped the processor. USB control or bus events
abort the stopped session, and a running-session disconnect removes installed
breakpoints before releasing the endpoint. If breakpoint restoration fails, the
target halts and requires reset.

On the EVK, real GDB hit an ARM breakpoint, continued over it to the next hit,
single-stepped, listed threads, interrupted running execution and detached.
Abrupt GDB termination and USB reset while running restored a breakpoint and
the network links recovered. The VS Code serial launcher hit an ARM breakpoint
and performed source stepping. Thumb breakpoints and stepping, physical cable
disconnect and suspend/resume have not been verified.

Remaining work is tracked in [TODO.md](RT-IMX23-HELLO/TODO.md).

An independent opt-in diagnostic tests undefined-instruction capture and
register restoration in ARM and Thumb system mode and ARM FIQ, IRQ, SVC and
abort modes. Build it with
`GDB_EXCEPTION_TEST=1` and run `gdbexception` in the shell. It replaces the
undefined-instruction handler and increases its stack; it cannot be combined
with `GDB_USB_INSPECT`. Nested exceptions are not supported.

The HELLO image emits boot checkpoints on the bootlet's DUART: `E/e` around
early initialization, `M` at main, `H/h` around `halInit`, `D/d` around DMA
initialization, `T/t` around timer initialization, `K/k` around `chSysInit`,
and `U/u` around starting the console. An uppercase letter without its
lowercase counterpart can indicate the stage did not return, but can also
mean that the DUART stopped working. These markers depend on a working DUART.
After `u`, `C`, `F`, and `S` are the hexadecimal CLKCTRL CPU, FRAC, and
CLKSEQ registers. On the EVK, `L/l`, `V/v`, `P/p`, `F/f`, `A/a`, and `B/b`
trace LVGL port, LVGL core, PXP, LCDIF, UI initialization, and LVGL thread
startup respectively. `R/r`, `X/x`, and `W/w` trace the first LVGL timer
handler, PXP job, and LVGL thread sleep.

## Demo shell commands (DUART, 115200 8N1)

- `freq [0|1|2]` — CPU profile 480/240/120 MHz (+VDDD scale)
- `backlight <0-100>` — EVK LCD backlight (PWM2, GPIO_1_28)
- `pxp` — PXP blit test on the EVK framebuffer
- `tone [hz] [ms]` — sine on the mxs-builtin DAC
- `mac` — ENC28J60 link status (EVK)
- `arp`, `arp <IPv4>`, `arp request <IPv4> [interface]` — inspect the lwIP
  ARP cache or send a request on an active Ethernet interface
- `info`, `systime`, `mem`, `echo` — built-in
- Log lines are prefixed with `[sec.msec]` timestamps.

## NAND / filesystem recommendation

The ROM boot layout has been tested on the EVK, including booting from slot 1
with slot 0 empty. The full demo does not mount NAND automatically, and its
`nand bootwrite <file> [slot]` and `nand bootslot` commands are available
only in the shell (`bootwrite` reads a file staged in the RAM filesystem with
`tftp get`). The ROM layout uses search exponent 1 (2-block search areas, one
block per stride), followed by two 32 MiB bootstream slots from block 12.
In the shell-only EVK build, `nandprobe` initializes the controller and
reports the ID and decoded geometry without scanning. `nandprobe scan`
also scans the factory markers and reads the first two OOB areas and page 0
(raw and BCH). The scan checks the factory marker in the spare area of the
last page for MLC, or the first two pages for SLC. These
operations do not erase or program NAND. A BCH read error on page 0 is
expected when it holds the ROM NCB, which is not BCH protected.
`nandprobe scratch [block]` is destructive: it erases a scratch block (the
last good block by default; blocks below 64 are refused), then programs and
reads back one BCH page and one raw page, and erases it again. It passed on
the K9LBG08 board.
NAND shares LCD pins, so reset before probing if a display test was started.

`nand markbad <block>` attempts to persist a bad-block mark and reports
whether it was verified. `nand eraseall` skips known bad blocks.
`nand scrub yes` erases the entire chip, including factory marks and boot
images; `nand scrub full yes` also reads every page after erasing it.
`nand scrub <block> [full]` operates on one physical block. A successful
erase or read check does not prove that a factory-bad block is reliable.
Scrubbing can permanently lose factory bad-block information.

The EVK shell uses FatFs over Dhara for a disposable NAND volume. Extract
`os/various/dhara-0e083ded62b9.zip` into `os/various` before building;
the archive is pinned to commit `0e083ded62b911dc1eca1ee99176342541af95c5`.
FatFs must also be extracted as described above. The default EVK shell build
enables this integration; use `NAND_DHARA=0` to omit it.

The test volume occupies physical blocks 8128–8191, overlapping any earlier
volume there. `dhara format yes` erases good blocks in that range and creates
a new filesystem. It does not erase the ROM boot area. `dhara mount` opens an
existing volume and never formats it; `dhara unmount` synchronizes and closes
it. Other commands are `dhara ls`, `dhara write <file> <text>`,
`dhara cat <file>` and `dhara rm <file>`.

The shell also provides `ls` (`dir` is an alias), `cp [-f]`, `mkdir`,
`rmdir`, `rm`, `cat`, `mv`, and `sha256sum`. Paths use `ram:` or `nand:`
and may contain subdirectories. `ls` without a path lists the RAM root.
For example:

```
dhara mount
mkdir nand:/backup
cp ram:/image.bin nand:/backup
ls nand:/backup
sha256sum nand:/backup/image.bin
cp nand:/backup/image.bin ram:/copy.bin
```

`cp` refuses to overwrite unless `-f` is supplied; it cannot copy a file
onto itself. `rm` removes files, `rmdir` removes empty directories, and `mv`
works within one volume. The RAM root name `TFTP.TMP` is reserved for TFTP.

Dhara uses the existing `dist3` group-zero mapping: 64 logical pages per
128-page physical block. The fixed FatFs geometry exposes 1536 4096-byte
sectors (6 MiB) and checks the available Dhara capacity on open. The
512-byte RAM volume remains separate. These formats are not compatible with
earlier LittleFS or custom-remap volumes.

This is experimental. A binary file survived a remount and software reset on
the EVK, but power cuts and page-skipping behavior have not been qualified.
FAT metadata updates can be corrupted by power loss even when Dhara preserves
individual sectors. An apparently erased page is conservatively considered
used during Dhara recovery; that policy is not proof of crash safety.
The reusable bindings in `os/various/dhara_bindings` provide sector access,
FatFs disk-I/O helpers and an optional LittleFS block adapter. The LittleFS
adapter is not included in the Hello image. Applications must supply NAND
callbacks, set up filesystem buffers and locking, and synchronize before
closing the Dhara binding.
