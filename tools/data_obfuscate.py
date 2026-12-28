#!/usr/bin/env python3
"""Obfuscate a STORE-only resource ZIP (the release Data file) for the native reader.

Only the ZIP structural records are XORed: every local file header (including its
name and extra field), the central directory, and the end-of-central-directory
record. Entry payloads stay byte-for-byte untouched at their original offsets, so
the client can still mmap them zero-copy once it has decrypted the headers.

The keystream is SplitMix64 keyed by the 32-bit key (sent by the server in the
hello handshake) and indexed by the absolute file offset of each byte. That makes
the transform random-access friendly: the client decrypts just the tail, the
central directory and the one local header it needs in lookup(). The same
operation reverses it, which --deobfuscate uses to verify round trips.
"""
import argparse
import os
import shutil
import struct
import sys

MASK64 = (1 << 64) - 1
EOCD_SIG = b"PK\x05\x06"
CD_SIG = b"PK\x01\x02"
LOCAL_SIG = b"PK\x03\x04"


def mask_word(key, block):
    z = (key + 0x9E3779B97F4A7C15 * block) & MASK64
    z = ((z ^ (z >> 30)) * 0xBF58476D1CE4E5B9) & MASK64
    z = ((z ^ (z >> 27)) * 0x94D049BB133111EB) & MASK64
    return (z ^ (z >> 31)) & MASK64


def xor_region(buf, abs_offset, key):
    i = 0
    n = len(buf)
    while i < n:
        pos = abs_offset + i
        block = pos >> 3
        word = mask_word(key, block)
        within = pos & 7
        take = min(n - i, 8 - within)
        for j in range(take):
            buf[i + j] ^= (word >> ((within + j) * 8)) & 0xFF
        i += take


def find_eocd(tail, size, tail_start):
    last = len(tail) - 22
    if last < 0:
        return -1
    for i in range(last, -1, -1):
        if tail[i:i + 4] == EOCD_SIG:
            comment_len = struct.unpack_from("<H", tail, i + 20)[0]
            if tail_start + i + 22 + comment_len == size:
                return i
    return -1


def parse_regions(path, key, encrypted):
    regions = []
    with open(path, "rb") as f:
        size = os.fstat(f.fileno()).st_size
        if size < 22:
            raise ValueError("zip too small")

        tail_len = min(size, 65557)
        tail_start = size - tail_len
        f.seek(tail_start)
        tail = bytearray(f.read(tail_len))
        if len(tail) != tail_len:
            raise ValueError("short tail read")
        if encrypted:
            xor_region(tail, tail_start, key)

        eocd = find_eocd(tail, size, tail_start)
        if eocd < 0:
            raise ValueError("no end of central directory")
        count = struct.unpack_from("<H", tail, eocd + 10)[0]
        cd_size, cd_off = struct.unpack_from("<II", tail, eocd + 12)
        if count == 0xFFFF or cd_size == 0xFFFFFFFF or cd_off == 0xFFFFFFFF:
            raise ValueError("zip64 not supported")

        eocd_abs = tail_start + eocd
        comment_len = struct.unpack_from("<H", tail, eocd + 20)[0]
        if cd_off > eocd_abs or cd_size > eocd_abs - cd_off:
            raise ValueError("central directory outside archive")

        f.seek(cd_off)
        cd = bytearray(f.read(cd_size))
        if len(cd) != cd_size:
            raise ValueError("short central directory read")
        if encrypted:
            xor_region(cd, cd_off, key)

        p = 0
        for _ in range(count):
            if p + 46 > len(cd) or cd[p:p + 4] != CD_SIG:
                raise ValueError("bad central directory entry")
            method = struct.unpack_from("<H", cd, p + 10)[0]
            comp, uncomp = struct.unpack_from("<II", cd, p + 20)
            nlen, elen, clen = struct.unpack_from("<HHH", cd, p + 28)
            loff = struct.unpack_from("<I", cd, p + 42)[0]
            entry_size = 46 + nlen + elen + clen
            if nlen == 0 or entry_size > len(cd) - p:
                raise ValueError("truncated central directory entry")
            if method != 0 or comp != uncomp:
                raise ValueError("entry is not STORED")

            # Local extra fields can differ from the central copy, so read the
            # actual local header length before deciding the XOR span.
            if loff + 30 > cd_off:
                raise ValueError("local header outside data area")
            f.seek(loff)
            lh = bytearray(f.read(30))
            if len(lh) != 30:
                raise ValueError("short local header read")
            if encrypted:
                xor_region(lh, loff, key)
            if lh[:4] != LOCAL_SIG:
                raise ValueError("bad local header signature")
            if struct.unpack_from("<H", lh, 8)[0] != 0:
                raise ValueError("local entry is not STORED")
            lnlen, lelen = struct.unpack_from("<HH", lh, 26)
            local_len = 30 + lnlen + lelen
            if loff + local_len > cd_off:
                raise ValueError("local header overlaps central directory")
            regions.append((loff, local_len))

            p += entry_size
        if p != len(cd):
            raise ValueError("trailing bytes in central directory")
        regions.append((cd_off, cd_size))
        regions.append((eocd_abs, 22 + comment_len))
    return regions


def transform(src, dst, key, decrypt):
    regions = parse_regions(src, key, decrypt)
    same = os.path.abspath(src) == os.path.abspath(dst)
    if not same:
        tmp = dst + ".tmp"
        shutil.copyfile(src, tmp)
        os.replace(tmp, dst)
    with open(dst, "r+b") as f:
        for off, length in regions:
            f.seek(off)
            buf = bytearray(f.read(length))
            if len(buf) != length:
                raise ValueError("short region read")
            xor_region(buf, off, key)
            f.seek(off)
            f.write(buf)
    return regions


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("input")
    ap.add_argument("output")
    ap.add_argument("--key", required=True,
                    help="32-bit key, decimal or 0x-prefixed hex")
    ap.add_argument("--deobfuscate", action="store_true",
                    help="reverse the transform (input is obfuscated)")
    args = ap.parse_args()
    key = int(args.key, 0) & 0xFFFFFFFF
    if key == 0:
        print("data_obfuscate: key must be non-zero (0 disables decryption in the client)",
              file=sys.stderr)
        return 1
    try:
        regions = transform(args.input, args.output, key, args.deobfuscate)
    except ValueError as err:
        print(f"data_obfuscate: {err}", file=sys.stderr)
        return 1
    print(f"data_obfuscate: {len(regions)} regions -> {args.output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
