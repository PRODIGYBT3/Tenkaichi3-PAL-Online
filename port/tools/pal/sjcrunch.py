#!/usr/bin/env python3
"""Unpacks a SjCRUNCH v0.3 packed PS2 executable (the European SLES_549.45 is one) into the flat memory image the
loader writes, exactly as the loader stub does it.

    python port/tools/pal/sjcrunch.py <SLES_549.45> <out.bin> [--json info.json]

Format, read from the stub's own code (main at 0x01B00238, unpack at 0x01B00650 of SLES_549.45):
  the stub's .data holds patch tables, then at some offset a 0x10-byte record
      u32 packed_total, u32 unpacked_total, u32 load_address, u32 entry_point
  followed by the 32-byte text "SjCRUNCH v0.3 - By Sjeep" and a list of blocks
      u32 unpacked_len, u32 packed_len, packed_len bytes   (LZO1X when packed_len < unpacked_len, else stored)
  ending with unpacked_len == 0. Blocks are written one after another from load_address.
The tool finds the record by the second SjCRUNCH text (the one 0x10 bytes after a record whose load address and
entry point lie in PS2 main memory), and checks every block's length as the stub does."""
import argparse, hashlib, json, pathlib, struct, sys
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import lzo1x

TAG = b"SjCRUNCH v0.3 - By Sjeep"


def find_record(elf):
    at = 0
    while True:
        at = elf.find(TAG, at + 1)
        if at < 0:
            raise ValueError("no SjCRUNCH v0.3 block list in this file")
        if at >= 0x10:
            packed, unpacked, load, entry = struct.unpack_from("<4I", elf, at - 0x10)
            if 0 < load < 0x2000000 and load <= entry < load + unpacked and 0 < packed <= len(elf) and unpacked < 0x2000000:
                return at - 0x10, packed, unpacked, load, entry


def unpack(elf):
    rec, packed, unpacked, load, entry = find_record(elf)
    pos = rec + 0x10 + 0x20
    out = bytearray()
    blocks = 0
    while True:
        ulen, plen = struct.unpack_from("<II", elf, pos)
        if ulen == 0:
            break
        body = elf[pos + 8:pos + 8 + plen]
        if plen < ulen:
            data, end = lzo1x.decompress(body)
            if len(data) != ulen:
                raise ValueError(f"block {blocks}: {len(data):#x} bytes instead of {ulen:#x}")
        else:
            data = body[:ulen]
        out += data
        pos += 8 + plen
        blocks += 1
    if len(out) != unpacked:
        raise ValueError(f"unpacked {len(out):#x} bytes, the header says {unpacked:#x}")
    return bytes(out), dict(record_offset=rec, packed=packed, unpacked=unpacked, load=load, entry=entry, blocks=blocks)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("elf")
    ap.add_argument("out")
    ap.add_argument("--json")
    a = ap.parse_args()
    elf = pathlib.Path(a.elf).read_bytes()
    img, info = unpack(elf)
    pathlib.Path(a.out).write_bytes(img)
    info["sha1"] = hashlib.sha1(img).hexdigest()
    if a.json:
        pathlib.Path(a.json).write_text(json.dumps(info, indent=1))
    print(f"unpacked {info['blocks']} blocks, {len(img):#x} bytes loaded at {info['load']:#010x}, entry {info['entry']:#010x}, sha1 {info['sha1']}")


if __name__ == "__main__":
    main()
