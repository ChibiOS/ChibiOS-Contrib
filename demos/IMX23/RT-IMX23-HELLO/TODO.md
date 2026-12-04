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

## NAND and LittleFS

- [ ] **nand-l2p-shift:** Fix logical block renumbering. `l2p[]` is rebuilt at
  boot, so a new bad mark shifts LittleFS block numbers. Consider physical
  numbers with `LFS_ERR_CORRUPT`, or a persistent remap table; `lerase`
  currently marks bad blocks only in RAM.
- [ ] **nand-prog-fail-mark:** Distinguish bad-block program failures from
  controller errors and make LittleFS relocate blocks, alongside stable mapping
  or a persistent remap.
- [ ] **nand-mlc-slc-mode:** Investigate pseudo-SLC for non-boot data only,
  using unpaired pages or redundant erase blocks to avoid power-cut corruption.
  The preliminary K9LBG08U0D datasheet's paired-page table differs from the
  local Linux Samsung `dist3` mapping: for example, pages 1 and 5 are a pair
  on this device but both are used by Linux's group zero. Investigate using
  the first page from each device pair (64 pages per physical block); verify
  whether skipping paired pages is allowed before enabling it. Keep boot blocks
  in plain MLC and account for stable numbering after the boot reserve.
- [ ] **nand-mlc-prog-order:** Enforce the verified K9LBG08 programming rules
  across resets as part of the persistent remap. The preliminary K9LBG08U0D
  datasheet requires sequential addressing and at most one program per page
  between erases; it also warns that an aborted program can damage its paired
  page. A host test using consecutive pages passes normal LittleFS workloads,
  but a simulated interrupted program with no visible bit changes makes
  LittleFS retry that page after remount. The test's no-visible-change model
  is conservative and does not model paired-page damage. A RAM-only counter
  or erased-page scan cannot resolve the ambiguous page after a reset.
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
  recovery, fixed LittleFS superblocks and MLC constraints. Use redundant
  copy-on-write blocks to preserve the last committed data while programming a
  replacement, including when a paired page is disturbed. Formatting existing
  NAND is permitted; preserve the boot region and avoid unnecessary erasure of
  known bad blocks. Candidate: map stable LittleFS blocks to physical blocks,
  persist an intent before programming or erasing, and relocate ambiguous
  blocks to erased spares on recovery before allowing further writes. Do not
  assume prior pages in that block survive: an aborted program can damage a
  paired page, so protect those pages before programming. Publish replacement
  mappings only after copied data is durable; recover interrupted
  relocation and garbage collection without recycling live blocks. Reserve and
  protect metadata outside the physical boot area, fail closed on missing or
  ambiguous metadata or exhausted spares, and initialize only on explicit
  request. Metadata writes themselves must survive interrupted programs and
  paired-page disturbance; never assume an apparently erased page was not
  attempted. Check the complete replacement and metadata before publishing them;
  retain the previously committed copies until publication is durable. Account
  for metadata wear and verify page-skipping and interrupted-erase behavior before
  selecting the journal format or treating pseudo-SLC as safe.
- [ ] **linux-mlc-pairing:** For the EVK's K9LBG08U0D, replace the local
  Linux `dist3` pairing selection with a device-specific scheme after verifying
  page skipping. The mapping changes the on-flash layout: back up and migrate
  existing `slc-mode` volumes explicitly; do not reinterpret them in place or
  change the ROM boot area.
- [ ] **remap-implement:** Implement the approved remap design and integrate it
  with NAND/LittleFS. Fresh-volume initialization must be explicit. Depends on
  `remap-design`. An experimental prototype combines physical-block mappings,
  copy-on-write data blocks and redundant metadata snapshots. An opt-in EVK
  test build connects it to a disposable, overlapping physical range; the
  normal EVK LittleFS path is unchanged. A failed journal slot currently fails
  closed instead of being replaced, and committed data has no permanent second
  copy. Each page update copies through the highest logical page written since
  erase and rewrites metadata. Slots erased during the current session can be
  reused without another erase; after reopening, they are erased before reuse
  even if they look blank. Measure write amplification and metadata endurance.
  Redesign the update and metadata paths before general use, while
  preserving recovery from interrupted programs, erases and paired-page
  disturbance.
- [ ] **remap-test:** Fault-inject torn updates, bad blocks, spare exhaustion and
  reboot recovery; build and validate on the board. Depends on
  `remap-implement`. Host tests exercise data and metadata interruptions,
  bad-block retirement, spare exhaustion and LittleFS remounts at small and
  EVK-like geometries. On the EVK, the disposable test range passed a binary
  copy, repeated writes, hash, remount and software-reset recovery; hardware
  power cuts remain to be tested.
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
