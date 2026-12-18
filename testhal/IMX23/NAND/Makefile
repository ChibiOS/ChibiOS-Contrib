CC ?= cc
ROOT := ../../..
PORT := $(ROOT)/os/hal/ports/IMX23/IMX23xx
NAND := $(ROOT)/os/various/devices_lib/nand
LFS := $(ROOT)/../ChibiOS/ext/littlefs
DHARA := $(ROOT)/os/various/dhara-0e083ded62b9
DHARA_BINDINGS := $(ROOT)/os/various/dhara_bindings
FATFS := $(ROOT)/../ChibiOS/ext/fatfs/source
DEMO := $(ROOT)/demos/IMX23/RT-IMX23-HELLO
CFLAGS := -std=c11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
          -I. -I$(PORT) -I$(NAND) -I$(ROOT)/os/various
LDFLAGS := -Wl,--gc-sections

.PHONY: test test-dhara clean
test: test_nand test_dma
	./test_nand
	./test_dma

test-dhara: test_fatfs_ram test_nand_dhara_adapter
	./test_fatfs_ram
	./test_nand_dhara_adapter

test_nand: test_nand.c hal.h $(PORT)/imx23_gpmi_nand.c $(NAND)/nand_chips.c $(ROOT)/os/various/bitmap.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ test_nand.c $(NAND)/nand_chips.c $(ROOT)/os/various/bitmap.c

test_dma: test_dma.c hal.h $(PORT)/imx23_dma.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ test_dma.c

test_fatfs_ram: test_fatfs_ram.c hal.h fatfs_stub/board.h fatfs_stub/ramdisk.h $(DEMO)/fatfs_ramdisk.c $(DEMO)/cfg/ffconf.h $(FATFS)/ff.c $(FATFS)/ffunicode.c
	$(CC) -Ifatfs_stub $(CFLAGS) -I$(DEMO)/cfg -I$(FATFS) -DIMX23_HELLO_SHELL_ONLY=1 $(LDFLAGS) -o $@ test_fatfs_ram.c $(FATFS)/ff.c $(FATFS)/ffunicode.c

test_nand_dhara_adapter: test_nand_dhara_adapter.c chprintf.h hal.h fatfs_stub/board.h fatfs_stub/ramdisk.h $(DEMO)/nand_dhara.c $(DEMO)/nand_dhara.h $(DEMO)/fatfs_ramdisk.c $(DEMO)/fatfs_shell.c $(DEMO)/fatfs_shell.h $(DEMO)/cfg/ffconf.h $(FATFS)/ff.c $(FATFS)/ffunicode.c $(LFS)/lfs.c $(LFS)/lfs_util.c $(DHARA_BINDINGS)/dhara_fatfs.c $(DHARA_BINDINGS)/dhara_fatfs.h $(DHARA_BINDINGS)/dhara_littlefs.c $(DHARA_BINDINGS)/dhara_littlefs.h $(DHARA_BINDINGS)/dhara_bindings.c $(DHARA_BINDINGS)/dhara_bindings.h $(DHARA)/dhara/map.c $(DHARA)/dhara/journal.c $(DHARA)/dhara/error.c
	$(CC) -Ifatfs_stub $(CFLAGS) -Wno-error=sign-compare -Wno-error=unused-parameter -I$(DEMO) -I$(DEMO)/cfg -I$(FATFS) -I$(LFS) -I$(DHARA_BINDINGS) -I$(DHARA)/include -DNAND_DHARA=1 -DIMX23_HELLO_SHELL_ONLY=1 $(LDFLAGS) -o $@ test_nand_dhara_adapter.c $(DEMO)/fatfs_shell.c $(FATFS)/ff.c $(FATFS)/ffunicode.c $(LFS)/lfs.c $(LFS)/lfs_util.c $(DHARA_BINDINGS)/dhara_fatfs.c $(DHARA_BINDINGS)/dhara_littlefs.c $(DHARA_BINDINGS)/dhara_bindings.c $(DHARA)/dhara/map.c $(DHARA)/dhara/journal.c $(DHARA)/dhara/error.c

clean:
	rm -f test_nand test_dma test_fatfs_ram test_nand_dhara_adapter
