/*
    ChibiOS port for INGCHIPS ING916 - Copyright (C) 2026 Ricardo Arcos

    Licensed under the Apache License, Version 2.0 (the "License");
    you may not use this file except in compliance with the License.
    You may obtain a copy of the License at

        http://www.apache.org/licenses/LICENSE-2.0

    Unless required by applicable law or agreed to in writing, software
    distributed under the License is distributed on an "AS IS" BASIS,
    WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
    See the License for the specific language governing permissions and
    limitations under the License.
*/

/*
 * ING9168xx app image, linked to run on top of the INGCHIPS platform binary
 * (noos_mini bundle v2.3.39), at the addresses the GMK68 / P75 firmware uses.
 *
 *   0x02002000  platform binary (vector table, BLE stack, platform_* API)
 *   0x02027000  app image (this)
 *   0x02069000  first settings sector used by the P75 firmware: the app
 *               must end below it
 *   0x02078000  vendor USB bootloader
 *
 *   0x20000000  platform RAM (17332 bytes for v2.3.39)
 *   0x200043B8  app RAM (same start as the stock firmware)
 *   0x2000DE08  end of app RAM (same as the stock firmware's initial SP;
 *               the bytes above it are left alone)
 */
MEMORY
{
    flash0 (rx) : org = 0x02027000, len = 0x02069000 - 0x02027000
    flash1 (rx) : org = 0x00000000, len = 0
    flash2 (rx) : org = 0x00000000, len = 0
    flash3 (rx) : org = 0x00000000, len = 0
    flash4 (rx) : org = 0x00000000, len = 0
    flash5 (rx) : org = 0x00000000, len = 0
    flash6 (rx) : org = 0x00000000, len = 0
    flash7 (rx) : org = 0x00000000, len = 0
    ram0   (wx) : org = 0x200043B8, len = 0x2000DE08 - 0x200043B8
    ram1   (wx) : org = 0x00000000, len = 0
    ram2   (wx) : org = 0x00000000, len = 0
    ram3   (wx) : org = 0x00000000, len = 0
    ram4   (wx) : org = 0x00000000, len = 0
    ram5   (wx) : org = 0x00000000, len = 0
    ram6   (wx) : org = 0x00000000, len = 0
    ram7   (wx) : org = 0x00000000, len = 0
}

/* The app header is two words, see crt0_ing916.S. No alignment beyond the
   image start is needed since it is not a vector table for the core.*/
__vectors_align__ = 4;

REGION_ALIAS("VECTORS_FLASH", flash0);
REGION_ALIAS("VECTORS_FLASH_LMA", flash0);
REGION_ALIAS("XTORS_FLASH", flash0);
REGION_ALIAS("XTORS_FLASH_LMA", flash0);
REGION_ALIAS("TEXT_FLASH", flash0);
REGION_ALIAS("TEXT_FLASH_LMA", flash0);
REGION_ALIAS("RODATA_FLASH", flash0);
REGION_ALIAS("RODATA_FLASH_LMA", flash0);
REGION_ALIAS("VARIOUS_FLASH", flash0);
REGION_ALIAS("VARIOUS_FLASH_LMA", flash0);
REGION_ALIAS("RAM_INIT_FLASH_LMA", flash0);

REGION_ALIAS("MAIN_STACK_RAM", ram0);
REGION_ALIAS("PROCESS_STACK_RAM", ram0);
REGION_ALIAS("DATA_RAM", ram0);
REGION_ALIAS("DATA_RAM_LMA", flash0);
REGION_ALIAS("BSS_RAM", ram0);
REGION_ALIAS("HEAP_RAM", ram0);

/* Addresses of the platform API of the noos_mini bundle v2.3.39, generated
   from its apis.json by tools/ingchips/apis2ld.py.*/
INCLUDE ING9168xx_noos_mini_2_3_39.ld

INCLUDE rules.ld
