# i.MX23 TODO

These items were moved from the session tracker. Some original statuses predate
later board tests; those results are noted below rather than marking unfinished
work complete.

## Platform and display

- [ ] Enable the MMU with a flat section map and I/D caches. Add guard mappings
  for null pointers, unmapped holes and stack guards, with a data-abort report
  and reboot.
- [ ] Before enabling caches for DMA, reserve a physically contiguous,
  DMA-accessible pool for descriptors, buffers and LVGL framebuffers shared with
  LCDIF/PXP. Map it non-cacheable, enforce alignment and avoid cacheable aliases;
  use explicit cache maintenance where non-cacheable buffers are impractical.
  Validate GPMI/BCH, SSP, USB, LCDIF/PXP, DCP and audio. A static reservation
  can provide this without implementing Linux CMA.
- [ ] Re-enable and validate the full LCD/LVGL/touch build (`SHELL_ONLY=0`).
- [ ] Implement an `i2c-detect` command to scan for devices on an I2C bus.

## NAND

- [ ] Validate Dhara recovery under real power cuts and program/erase failures.
  FAT filesystem metadata is not transactional, and the `dist3` mapping has
  not been qualified for this chip's power-loss behavior.
- [ ] Protect raw NAND shell operations against concurrent FatFs access.
- [ ] Use BCH corrected-bit counts to refresh blocks approaching the
  correction limit, and investigate factory-bad marker scan gaps.
- [ ] Validate NAND DMA buffers and cache maintenance before enabling caches.
- [ ] Validate the reusable Dhara binding and supported geometries beyond the
  EVK test partition.
- [x] A binary file survived a Dhara/FatFs remount and software reset on the EVK.

## USB and networking

- [ ] **usb-protocol** (originally in progress): Verify RNDIS descriptors,
  control messages, OIDs and packet framing against the protocol and maintain
  focused host tests.
- [ ] **usb-integration:** Complete USB RNDIS integration in the shell-only EVK
  alongside ENC28J60 using one lwIP core, without disrupting Ethernet or NAND
  boot. USB-only TFTP, Ethernet-only ping and USB-preferred default-route
  switching have been tested. Depends on `usb-protocol`.
- [ ] **usb-board:** Complete board validation of enumeration, host binding,
  bidirectional ping and traffic; document limitations. Depends on
  `usb-integration`. Enumeration and both network links have already been
  exercised.
- [ ] **usb-serial:** Complete USB serial integration and stable Linux udev
  naming (`/dev/ttyUSBCH0`). The current CDC interface, udev link and binary
  echo have been tested.

## Debugging

- [ ] **gdb-remote-stub:** Complete generic reusable GDB remote support with
  serial and network transports and separate architecture-specific target
  hooks. Consider a `gdbserver <serial-port|address:port>` shell interface,
  access control and RTOS thread awareness.
- [ ] **gdb-design** (in progress): Complete the all-stop design, including a
  transport independent of stopped application threads and safe handling of
  RTOS and interrupt critical sections. Account for ARM926 exception stack
  requirements.
- [ ] **gdb-protocol** (originally in progress): Complete reusable RSP framing,
  command dispatch, session state, target operations and GDB interoperability.
  Protocol components and real-GDB simulator tests now exist. Depends on
  `gdb-design`.
- [ ] **gdb-target:** Finish ARM926 exception, stepping and breakpoint
  integration and validation without board-specific protocol logic. Depends on
  `gdb-design`.
- [ ] **gdb-transports:** Complete serial and network transports for the
  all-stop design and test on target. Depends on `gdb-design`.
- [ ] **debug-ownership** (in progress): Make dedicated USB serial ownership
  safe across stop, resume and disconnect. Running close and USB-reset
  recovery have been tested; further interleavings remain to validate.
- [ ] **debug-breakpoints:** Complete and validate ARM/Thumb software
  breakpoint handling, continuation and cleanup. ARM breakpoint hit,
  step-over and cleanup have been tested on the EVK; Thumb remains unverified.
  Depends on `debug-ownership`.
- [ ] **debug-step:** Validate real GDB software stepping, including Thumb and
  broader source stepping. ARM instruction and VS Code source stepping have
  been tested. Depends on `debug-breakpoints`.
- [ ] **debug-verification:** Complete GDB and VS Code validation, thread
  inspection and USB/Ethernet recovery testing and documentation. Depends on
  `debug-step`. Ctrl-C, ARM stepping, thread listing, running disconnect and
  USB reset, and VS Code ARM breakpoint/source stepping have been tested;
  physical disconnect and suspend/resume remain.
- [ ] **restructure-main:** Restructure `main.c` after debugger work.
