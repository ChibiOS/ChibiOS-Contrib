#!/bin/sh
# Copyright (C) 2026 Ricardo Arcos
# SPDX-License-Identifier: Apache-2.0
#
# Copy the parts of the INGCHIPS SDK the ING916 port builds with into
# os/common/ext/INGCHIPS, from a checkout of
# https://github.com/ingchips/ING918XX_SDK_SOURCE at the pinned commit.
#
#   tools/ingchips/vendor_sdk.sh SDK_CHECKOUT
#
# The SDK is Apache-2.0. Only these files are needed: register definitions,
# the FWlib drivers the HAL calls, the flash routines, the gen_os interface,
# the API list of the platform bundle the keyboard runs (noos_mini v2.3.39,
# ING9168xx), for apps using its BLE host the bundle's headers and the
# GATT database builder (att_db_util), and the ADC driver. Keeping the copy in
# the repository makes the port build without the SDK.
set -eu

SDK_COMMIT=103baa7dfe24dac1a3b2d8c4baad3f0e4b2fed89

if [ $# -ne 1 ]; then
    echo "usage: $0 SDK_CHECKOUT" >&2
    exit 2
fi
here=$(cd "$(dirname "$0")/../.." && pwd)
sdk=$1
dst=$here/os/common/ext/INGCHIPS

got=$(git -C "$sdk" rev-parse HEAD)
if [ "$got" != "$SDK_COMMIT" ]; then
    echo "$sdk is at $got, expected $SDK_COMMIT" >&2
    exit 1
fi

files="
LICENSE
bundles/noos_mini/ING9168xx/apis.json
bundles/noos_mini/ING9168xx/meta.json
bundles/noos_mini/inc/att_db.h
bundles/noos_mini/inc/att_dispatch.h
bundles/noos_mini/inc/bluetooth.h
bundles/noos_mini/inc/bt_types.h
bundles/noos_mini/inc/btstack_defines.h
bundles/noos_mini/inc/btstack_event.h
bundles/noos_mini/inc/btstack_linked_list.h
bundles/noos_mini/inc/btstack_util.h
bundles/noos_mini/inc/gap.h
bundles/noos_mini/inc/gatt_client.h
bundles/noos_mini/inc/kv_storage.h
bundles/noos_mini/inc/l2cap.h
bundles/noos_mini/inc/le_device_db.h
bundles/noos_mini/inc/ll_api.h
bundles/noos_mini/inc/platform_api.h
bundles/noos_mini/inc/sm.h
src/BSP/eflash.c
src/BSP/eflash.h
src/FWlib/peripheral_adc.c
src/FWlib/peripheral_adc.h
src/FWlib/peripheral_comparator.h
src/FWlib/peripheral_dma.c
src/FWlib/peripheral_dma.h
src/FWlib/peripheral_efuse.h
src/FWlib/peripheral_gpio.c
src/FWlib/peripheral_gpio.h
src/FWlib/peripheral_i2c.h
src/FWlib/peripheral_i2s.h
src/FWlib/peripheral_ir.h
src/FWlib/peripheral_keyscan.c
src/FWlib/peripheral_keyscan.h
src/FWlib/peripheral_pdm.h
src/FWlib/peripheral_pinctrl.c
src/FWlib/peripheral_pinctrl.h
src/FWlib/peripheral_pte.h
src/FWlib/peripheral_pwm.c
src/FWlib/peripheral_pwm.h
src/FWlib/peripheral_qdec.h
src/FWlib/peripheral_rtc.h
src/FWlib/peripheral_ssp.c
src/FWlib/peripheral_ssp.h
src/FWlib/peripheral_sysctrl.c
src/FWlib/peripheral_sysctrl.h
src/FWlib/peripheral_timer.h
src/FWlib/peripheral_uart.h
src/FWlib/peripheral_usb.h
src/StartUP/__ingsoc.h
src/StartUP/ing916/compiler.h
src/StartUP/ing916/ingsoc.h
src/Tools/att_db_util.c
src/Tools/att_db_util.h
src/Tools/port_gen_os.h
src/Tools/port_gen_os_driver.h
src/Tools/rom_tools.h
"

rm -rf "$dst"
for f in $files; do
    mkdir -p "$dst/$(dirname "$f")"
    cp "$sdk/$f" "$dst/$f"
done

cat > "$dst/README.md" <<EOF
# INGCHIPS SDK subset

Files copied unmodified from the INGCHIPS SDK,
https://github.com/ingchips/ING918XX_SDK_SOURCE, commit \`$SDK_COMMIT\`,
by \`tools/ingchips/vendor_sdk.sh\`. They are licensed under the Apache License 2.0
(\`LICENSE\` in this directory).

The commit is pinned because \`bundles/noos_mini/ING9168xx/apis.json\` must
describe the platform binary on the chip (noos_mini v2.3.39).
Don't edit these files: change the script and run it again.
EOF
echo "copied $(echo $files | wc -w) files to $dst"
