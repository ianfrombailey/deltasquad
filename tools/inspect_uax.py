#!/usr/bin/env python3
"""
looks inside Unreal audio packages (.uax) and reports what format their sounds are stored in.

for every export whose class is Sound it finds the embedded audio file (a RIFF wave or an Ogg stream), reads its
format, and prints one line per sound plus a summary. nothing is written unless --extract is given.

usage:
    tools/inspect_uax.py <file.uax or folder> [--list] [--extract DIR] [--limit N]

  --list         print every sound, not just the summary
  --extract DIR  write the first --limit sounds (default 5) of each package into DIR as .wav/.ogg files
"""
import argparse
import os
import re
import struct
import sys
from collections import Counter

TAG = 0x9E2A83C1


class Reader:
    def __init__(self, data):
        self.d = data
        self.p = 0

    def u8(self):
        v = self.d[self.p]
        self.p += 1
        return v

    def i32(self):
        v = struct.unpack_from("<i", self.d, self.p)[0]
        self.p += 4
        return v

    def u32(self):
        v = struct.unpack_from("<I", self.d, self.p)[0]
        self.p += 4
        return v

    def compact(self):
        b = self.u8()
        neg = b & 0x80
        v = b & 0x3F
        if b & 0x40:
            shift = 6
            while True:
                b = self.u8()
                v |= (b & 0x7F) << shift
                shift += 7
                if not b & 0x80:
                    break
        return -v if neg else v

    def string(self):
        n = self.compact()
        if n == 0:
            return ""
        if n < 0:
            raw = self.d[self.p:self.p + 2 * -n]
            self.p += 2 * -n
            return raw.decode("utf-16-le", "replace").rstrip("\0")
        raw = self.d[self.p:self.p + n]
        self.p += n
        return raw.decode("latin-1").rstrip("\0")


class Package:
    def __init__(self, path):
        self.path = path
        self.data = open(path, "rb").read()
        r = Reader(self.data)
        if r.u32() != TAG:
            raise ValueError("not an unreal package")
        version = r.i32()
        self.version = version & 0xFFFF
        self.licensee = version >> 16
        r.u32()  # package flags
        name_count, name_off, export_count, export_off, import_count, import_off = (r.u32() for _ in range(6))
        self.names = []
        r.p = name_off
        for _ in range(name_count):
            self.names.append(r.string())
            r.u32()  # flags
        self.imports = []
        r.p = import_off
        for _ in range(import_count):
            pkg = r.compact()
            cls = r.compact()
            outer = r.i32()
            name = r.compact()
            self.imports.append((pkg, cls, outer, name))
        self.exports = []
        r.p = export_off
        for _ in range(export_count):
            cls = r.compact()
            sup = r.compact()
            outer = r.i32()
            if self.version >= 159:
                r.compact()  # one more index the engine reads here
            name = r.compact()
            flags = r.u32()
            if self.version < 151:
                size = r.compact()
                off = r.compact() if size else 0
            else:
                size = r.i32()
                off = r.i32()
            self.exports.append((cls, sup, outer, name, flags, size, off))

    def name(self, index):
        return self.names[index] if 0 <= index < len(self.names) else "?"

    def class_name(self, ref):
        if ref < 0 and -ref - 1 < len(self.imports):
            return self.name(self.imports[-ref - 1][3])
        if ref > 0 and ref - 1 < len(self.exports):
            return self.name(self.exports[ref - 1][3])
        return "Class"

    def path_name(self, i, depth=0):
        cls, sup, outer, name, flags, size, off = self.exports[i]
        me = self.name(name)
        if 0 < outer <= len(self.exports) and depth < 16:
            return self.path_name(outer - 1, depth + 1) + "." + me
        return me


def describe_wave(blob):
    """format of the RIFF wave at the start of blob: (text, data offset, total length) or None"""
    if blob[:4] != b"RIFF" or blob[8:12] != b"WAVE":
        return None
    total = struct.unpack_from("<I", blob, 4)[0] + 8
    p = 12
    fmt = None
    while p + 8 <= len(blob):
        tag = blob[p:p + 4]
        size = struct.unpack_from("<I", blob, p + 4)[0]
        if tag == b"fmt ":
            f, ch, rate, _, align, bits = struct.unpack_from("<HHIIHH", blob, p + 8)
            extra = ""
            if size >= 20 and f in (2, 0x11, 0x69):
                extra = " samples/block %d" % struct.unpack_from("<H", blob, p + 8 + 18)[0]
            fmt = "wav tag 0x%04x, %d ch, %d Hz, %d bit, block %d%s" % (f, ch, rate, bits, align, extra)
        elif tag == b"data":
            return (fmt or "wav (no fmt chunk)") + ", %d data bytes" % size, 0, total
        p += 8 + size + (size & 1)
    return (fmt or "wav (no fmt chunk)"), 0, total


def find_audio(blob):
    """the embedded audio in a sound export's bytes: (kind, offset, text) or None"""
    riff = blob.find(b"RIFF")
    if riff >= 0 and blob[riff + 8:riff + 12] == b"WAVE":
        info = describe_wave(blob[riff:])
        return ("wav", riff, info[0], info[2] if info else 0)
    ogg = blob.find(b"OggS")
    if ogg >= 0:
        kind = "ogg"
        if b"vorbis" in blob[ogg:ogg + 200]:
            kind = "ogg vorbis"
        return (kind, ogg, kind, len(blob) - ogg)
    return None


def inspect(path, args, totals):
    pkg = Package(path)
    sounds = [i for i, e in enumerate(pkg.exports) if pkg.class_name(e[0]) == "Sound"]
    formats = Counter()
    extracted = 0
    for i in sounds:
        cls, sup, outer, name, flags, size, off = pkg.exports[i]
        blob = pkg.data[off:off + size]
        found = find_audio(blob)
        fmt = found[2] if found else "no audio found (%d bytes)" % size
        # the summary groups equal formats, so the byte count is left out of the key
        formats[re.sub(r", \d+ data bytes", "", fmt)] += 1
        if args.list:
            print("  %s  [%d bytes]  %s" % (pkg.path_name(i), size, fmt))
        if args.extract and found and extracted < args.limit:
            os.makedirs(args.extract, exist_ok=True)
            ext = "wav" if found[0] == "wav" else "ogg"
            out = os.path.join(args.extract, "%s__%s.%s" % (os.path.basename(path), pkg.path_name(i).replace(".", "_"), ext))
            with open(out, "wb") as f:
                f.write(blob[found[1]:found[1] + found[3]])
            extracted += 1
    print("%s: version %d/%d, %d exports, %d sounds, %d bytes" % (os.path.basename(path), pkg.version, pkg.licensee, len(pkg.exports), len(sounds), len(pkg.data)))
    for fmt, n in formats.most_common():
        print("    %5d  %s" % (n, fmt))
    totals.update(formats)
    return len(sounds)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("target")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--extract")
    ap.add_argument("--limit", type=int, default=5)
    args = ap.parse_args()
    if os.path.isdir(args.target):
        paths = sorted(os.path.join(args.target, f) for f in os.listdir(args.target) if f.lower().endswith(".uax"))
    else:
        paths = [args.target]
    totals = Counter()
    count = 0
    for path in paths:
        try:
            count += inspect(path, args, totals)
        except Exception as e:
            print("%s: could not read (%s)" % (os.path.basename(path), e))
    print("\nall packages: %d sounds" % count)
    for fmt, n in totals.most_common():
        print("    %5d  %s" % (n, fmt))


if __name__ == "__main__":
    sys.exit(main())
