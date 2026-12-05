#!/usr/bin/env python3
"""Imita la sortida de `msxdump -g` per provar la interfície sense maquinari."""
import os, sys, time, zlib
scen = os.environ.get("FAKE_SCENARIO", "ok")
args = sys.argv[1:]
def err(s): sys.stderr.write(s + "\n"); sys.stderr.flush()
if scen == "noreader":
    err("No MSX Game Reader found or it could not be opened (expected VID 1125 PID AC01 ASCII or AC02 Sunrise).")
    sys.exit(1)
if "-t" in args:
    print("--- USB probe (read-only) ---"); print("1) GET_DESCRIPTOR device: 18 bytes"); print("3) slot status request: ok in 52 ms"); sys.exit(0)
out = args[-1]
err("Slot status bytes: 01 FF 00"); err("Reader: enabled=1 inserted=1"); err("Probing bank registers...")
err("Windows changed per register (4000/6000/8000/A000): 5000:.... 6000:4... 7800:...A")
err("Mapper: ASCII8 (8KB banks)"); err("Size: 32 banks x 8 KB = 256 KB")
data = bytearray()
for b in range(32):
    time.sleep(0.15 if scen == "slow" else 0.002)
    chunk = bytes([b]) * 8192; data += chunk
    state = " [= ref]   " if b not in (0, 11, 12) else " [DIFFERS] "
    err("Reading bank %3d/32 @ ROM offset 0x%06X | data: %s%s" % (b+1, b*8192, " ".join("%02X" % x for x in chunk[:8]), state))
    if b in (0, 11, 12): err("  -> bank %d differs from the reference and matches no reference bank." % b)
err("Reference check: 29 of 32 banks identical.")
open(out, "wb").write(data)
err("Wrote %d bytes (%d KB, ASCII8 (8KB banks)) to %s  CRC32=%08X" % (len(data), len(data)//1024, out, zlib.crc32(data) & 0xFFFFFFFF))
err("Reference CRC32=243215E9, size 262144 bytes: the dump DIFFERS from the reference")
