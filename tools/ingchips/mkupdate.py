#!/usr/bin/env python3
# Copyright (C) 2026 Ricardo Arcos
# SPDX-License-Identifier: Apache-2.0
"""Wrap an app image in the vendor update format (128-byte INGCHIPS header + app).

The vendor bootloader checks the header's chip ID and HW/SW item strings. By
default they are the values the bootloader of the ZUOYA GMK68 keyboard (USB ID
36b0:3057) accepts: chip "ING91680C_TB", project "HS_KB_WH_V01", HW and SW
"V0.0.1". With --template, every field is taken from an update file the target
bootloader is known to accept instead. Either way only the fields that depend
on the image are computed:

  0x3E  payload CRC16-Modbus (big endian)
  0x44  number of 256-byte blocks (u16)
  0x6A  load address (u32), 0x02027000
  0x6E  payload size (u32)
  0x7E  header CRC16-Modbus (big endian)

usage: mkupdate.py [--template UPDATE_FILE] APP_BIN OUT
"""
import argparse

APP_BASE = 0x02027000
APP_LIMIT = 0x02069000      # first settings sector of the GMK68 stock firmware
HDR_LEN = 128
BLOCK = 256


def crc16_modbus(d):
    c = 0xFFFF
    for x in d:
        c ^= x
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return c


def default_header():
    """The fixed fields of the header the GMK68 3057 accepts."""
    h = bytearray(b'\xff' * HDR_LEN)
    h[0x00:0x08] = b'INGCHIPS'

    def put(off, s, room):
        assert len(s) <= room
        h[off] = len(s)
        h[off + 1:off + 1 + len(s)] = s

    put(0x08, b'ING91680C_TB', 15)      # chip ID
    put(0x18, b'HS_KB_WH_V01', 23)      # project (item info)
    h[0x30:0x36] = b'V0.0.1'            # HW version
    h[0x36:0x3C] = b'V0.0.1'            # SW version
    h[0x3C:0x3E] = b'\x00\x02'          # as in the stock headers (upgrade type / encryption)
    h[0x42:0x44] = BLOCK.to_bytes(2, 'little')
    h[0x46:0x48] = b'\x00\x00'
    h[0x6A:0x6E] = APP_BASE.to_bytes(4, 'little')
    return h


def template_header(path):
    h = bytearray(open(path, 'rb').read()[:HDR_LEN])
    if len(h) != HDR_LEN or h[:8] != b'INGCHIPS':
        raise SystemExit('%s: not an INGCHIPS update file' % path)
    if crc16_modbus(h[:0x7E]) != int.from_bytes(h[0x7E:0x80], 'big'):
        raise SystemExit('%s: unknown header format (header CRC mismatch)' % path)
    if int.from_bytes(h[0x42:0x44], 'little') != BLOCK:
        raise SystemExit('%s: block size is not %d' % (path, BLOCK))
    return h


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--template', help='take the fixed header fields from this update file')
    ap.add_argument('app')
    ap.add_argument('out')
    args = ap.parse_args()

    hdr = template_header(args.template) if args.template else default_header()
    img = open(args.app, 'rb').read()

    load = int.from_bytes(hdr[0x6A:0x6E], 'little')
    if load != APP_BASE:
        raise SystemExit('header load address 0x%08X, expected 0x%08X' % (load, APP_BASE))
    if APP_BASE + len(img) > APP_LIMIT:
        raise SystemExit('%s: %d bytes, the app must end below 0x%08X' % (args.app, len(img), APP_LIMIT))

    hdr[0x3E:0x40] = crc16_modbus(img).to_bytes(2, 'big')
    hdr[0x44:0x46] = ((len(img) + BLOCK - 1) // BLOCK).to_bytes(2, 'little')
    hdr[0x6E:0x72] = len(img).to_bytes(4, 'little')
    hdr[0x7E:0x80] = crc16_modbus(hdr[:0x7E]).to_bytes(2, 'big')

    with open(args.out, 'wb') as f:
        f.write(bytes(hdr) + img)
    print('%s: %d bytes at 0x%08X, payload CRC 0x%04X' % (args.out, len(img), APP_BASE, crc16_modbus(img)))


if __name__ == '__main__':
    main()
