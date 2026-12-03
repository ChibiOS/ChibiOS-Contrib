CC ?= cc
ROOT := ../../..
PORT := $(ROOT)/os/hal/ports/IMX23/IMX23xx
NAND := $(ROOT)/os/various/devices_lib/nand
LFS := $(ROOT)/../ChibiOS/ext/littlefs
CFLAGS := -std=c11 -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
          -I. -I$(PORT) -I$(NAND) -I$(ROOT)/os/various
LDFLAGS := -Wl,--gc-sections

.PHONY: test clean
test: test_nand test_dma test_nand_lfs test_lfs_integration test_lfs_integration_mlc test_lfs_integration_dist3
	./test_nand
	./test_dma
	./test_nand_lfs
	./test_lfs_integration
	./test_lfs_integration_mlc
	./test_lfs_integration_dist3

test_nand: test_nand.c hal.h $(PORT)/imx23_gpmi_nand.c $(NAND)/nand_chips.c $(ROOT)/os/various/bitmap.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ test_nand.c $(NAND)/nand_chips.c $(ROOT)/os/various/bitmap.c

test_dma: test_dma.c hal.h $(PORT)/imx23_dma.c
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ test_dma.c

test_nand_lfs: test_nand_lfs.c hal.h $(NAND)/nand_lfs.c $(NAND)/nand_lfs.h
	$(CC) $(CFLAGS) -I$(LFS) -DLFS_CONFIG=nand_lfs_config.h $(LDFLAGS) -o $@ test_nand_lfs.c

test_lfs_integration: test_lfs_integration.c hal.h $(NAND)/nand_lfs.c $(NAND)/nand_lfs.h $(LFS)/lfs.c
	$(CC) $(CFLAGS) -I$(LFS) -DLFS_CONFIG=nand_lfs_config.h $(LDFLAGS) -o $@ test_lfs_integration.c $(NAND)/nand_lfs.c $(LFS)/lfs.c

test_lfs_integration_mlc: test_lfs_integration.c hal.h $(NAND)/nand_lfs.c $(NAND)/nand_lfs.h $(LFS)/lfs.c
	$(CC) $(CFLAGS) -I$(LFS) -DLFS_CONFIG=nand_lfs_config.h -DBLOCK_SIZE=524288U -DPAGE_SIZE=4096U $(LDFLAGS) -o $@ test_lfs_integration.c $(NAND)/nand_lfs.c $(LFS)/lfs.c

test_lfs_integration_dist3: test_lfs_integration.c hal.h $(NAND)/nand_lfs.c $(NAND)/nand_lfs.h $(LFS)/lfs.c
	$(CC) $(CFLAGS) -I$(LFS) -DLFS_CONFIG=nand_lfs_config.h -DBLOCK_SIZE=524288U -DPAGE_SIZE=4096U -DNAND_TEST_DIST3 $(LDFLAGS) -o $@ test_lfs_integration.c $(NAND)/nand_lfs.c $(LFS)/lfs.c

clean:
	rm -f test_nand test_dma test_nand_lfs test_lfs_integration test_lfs_integration_mlc test_lfs_integration_dist3
