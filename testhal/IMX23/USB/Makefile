CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -Werror -fsanitize=address,undefined -g

.PHONY: test clean
test: test_rndis test_rndis_composite test_lwip_routes
	./test_rndis
	./test_rndis_composite
	./test_lwip_routes

test_rndis: test_rndis.c hal.h hal_usb.h ../../../os/various/devices_lib/usb_net/usb_rndis.c ../../../os/various/devices_lib/usb_net/usb_rndis.h
	$(CC) $(CFLAGS) -I. test_rndis.c -o $@

test_rndis_composite: test_rndis.c hal.h hal_usb.h ../../../os/various/devices_lib/usb_net/usb_rndis.c ../../../os/various/devices_lib/usb_net/usb_rndis.h
	$(CC) $(CFLAGS) -DUSB_RNDIS_USE_SERIAL=1 -DHAL_USE_SERIAL_USB=1 -I. test_rndis.c -o $@

test_lwip_routes: test_lwip_routes.c ../../../demos/IMX23/RT-IMX23-HELLO/lwip_start.c ../../../demos/IMX23/RT-IMX23-HELLO/lwip_start.h
	$(CC) $(CFLAGS) -I../../../../ChibiOS/os/rt/include -I../../../../ChibiOS/os/hal/include -I../../../../ChibiOS/ext/lwip/src/include test_lwip_routes.c -o $@

clean:
	rm -f test_rndis test_rndis_composite test_lwip_routes
