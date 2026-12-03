# i.MX23 TODO

These items were moved from the session tracker. Some original statuses predate
later board tests; those results are noted below rather than marking unfinished
work complete.

## Platform and display

- [ ] Enable the MMU with a flat section map and I/D caches, plus non-cacheable
  DMA buffers for GPMI/BCH, SSP, LCDIF, DCP and audio. Add guard mappings for
  null pointers, unmapped holes and stack guards, with a data-abort report and
  reboot.
- [ ] Re-enable and validate the full LCD/LVGL/touch build (`SHELL_ONLY=0`).

## NAND and LittleFS

- [ ] **nand-l2p-shift:** Fix logical block renumbering. `l2p[]` is rebuilt at
  boot, so a new bad mark shifts LittleFS block numbers. Consider physical
  numbers with `LFS_ERR_CORRUPT`, or a persistent remap table; `lerase`
  currently marks bad blocks only in RAM.
- [ ] **nand-prog-fail-mark:** Distinguish bad-block program failures from
  controller errors and make LittleFS relocate blocks, alongside stable mapping
  or a persistent remap.
- [ ] **nand-mlc-slc-mode:** Investigate pseudo-SLC for non-boot data only,
  using lower pages or paired erase blocks to avoid power-cut corruption. Obtain
  the K9LBG08 pairing table; Linux uses `mtd_pairing_scheme`. Keep boot blocks
  in plain MLC and account for stable numbering after the boot reserve.
- [ ] **nand-mlc-prog-order:** Verify LittleFS writes pages sequentially within
  each block, or enforce this in the adapter.
- [ ] **nand-thread-safety:** Protect shared NAND driver and adapter buffers
  with a mutex and enable `LFS_THREADSAFE`; shell NAND operations can race
  LittleFS.
- [ ] **nand-bitflip-refresh:** Use BCH corrected-bit counts to refresh blocks
  approaching the 16-bit correction limit.
- [ ] **nand-mark-origin:** Distinguish factory and runtime bad marks, perhaps
  using a different spare-area pattern or a bad-block table.
- [ ] **nand-reserve-shift:** Prevent bad blocks in the 144-block boot reserve
  from shifting the LittleFS base.
- [ ] **nand-scan-gap:** Detect factory-bad blocks whose marked page reads as
  valid BCH with `0xFF` metadata.
- [ ] **nand-scrub-factory:** Decide whether scrub should clear factory marks;
  compare vendor guidance and U-Boot behavior.
- [ ] **nand-dma-cache:** Make NAND DMA buffers safe when caches are enabled,
  using non-cacheable memory or appropriate maintenance.
- [ ] **nand-lfs-tuning:** Verify LittleFS `block_cycles` and cache sizes for
  this MLC device; consider read caching.
- [ ] **remap-design** (in progress): Design a non-boot persistent remap with
  bounded metadata and spares, redundant checksummed power-loss-safe commits,
  recovery, fixed LittleFS superblocks and MLC constraints. Formatting existing
  NAND is permitted; preserve the boot region and avoid unnecessary erasure of
  known bad blocks.
- [ ] **remap-implement:** Implement the approved remap design and integrate it
  with NAND/LittleFS. Fresh-volume initialization must be explicit. Depends on
  `remap-design`.
- [ ] **remap-test:** Fault-inject torn updates, bad blocks, spare exhaustion and
  reboot recovery; build and validate on the board. Depends on
  `remap-implement`.
- [x] **nand-scrub-test:** Scratch block 100 persistent marking and both
  single-block scrub modes were verified; both boot slots passed read-back and
  NAND booted after power cycle. Full-chip scrub and separate boot of each slot
  were not retested.

## USB and networking

- [ ] **usb-protocol** (originally in progress): Verify RNDIS descriptors,
  control messages, OIDs and packet framing against the protocol and maintain
  focused host tests.
- [ ] **usb-integration:** Complete USB RNDIS integration in the shell-only EVK
  alongside ENC28J60 using one lwIP core, without disrupting Ethernet or NAND
  boot. Depends on `usb-protocol`.
- [ ] **usb-board:** Complete board validation of enumeration, host binding,
  bidirectional ping and traffic; document limitations. Depends on
  `usb-integration`. Enumeration and both network links have already been
  exercised.
- [ ] **usb-serial:** Complete USB serial integration and stable Linux udev
  naming (`/dev/ttyUSBCH0`, with additional numbered links if needed). The
  current CDC interface, udev link and binary echo have been tested.
- [ ] **usb-storage:** After debugging, implement RAM disk and safely
  translated non-boot NAND USB mass storage, with exclusive ownership and
  validation. The existing RAM-backed FatFs volume is not USB mass storage.
  Depends on `gdb-protocol`, `gdb-target` and `gdb-transports`.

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
