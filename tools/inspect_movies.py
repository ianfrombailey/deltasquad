#!/usr/bin/env python3
"""
reports the video and audio formats of the pc game's movies (.avi and .mpg) from their headers. reads only the start of
each file and changes nothing.

usage:  tools/inspect_movies.py <folder or file> [...]
"""
import os
import struct
import sys


def avi(path):
    d = open(path, "rb").read(1 << 20)
    out = []
    if d[:4] != b"RIFF" or d[8:12] != b"AVI ":
        return ["not an avi"]

    def walk(p, end):
        while p + 8 <= end:
            tag = d[p:p + 4]
            size = struct.unpack_from("<I", d, p + 4)[0]
            if tag == b"LIST":
                kind = d[p + 8:p + 12]
                if kind in (b"hdrl", b"strl"):
                    walk(p + 12, min(p + 8 + size, end))
            elif tag == b"avih":
                us, _, _, _, frames = struct.unpack_from("<IIIII", d, p + 8)
                w, h = struct.unpack_from("<II", d, p + 8 + 32)
                out.append("avi header: %dx%d, %d frames, %.2f fps" % (w, h, frames, 1e6 / us if us else 0))
            elif tag == b"strh":
                walk.kind = d[p + 8:p + 12]
                walk.handler = d[p + 12:p + 16]
                scale, rate = struct.unpack_from("<II", d, p + 8 + 20)
                walk.rate = rate / scale if scale else 0
            elif tag == b"strf":
                if walk.kind == b"vids":
                    comp = d[p + 8 + 16:p + 8 + 20]
                    w, h = struct.unpack_from("<ii", d, p + 8 + 4)
                    bits = struct.unpack_from("<H", d, p + 8 + 14)[0]
                    out.append("video: codec '%s' (handler '%s'), %dx%d, %d bit, %.2f fps" % (
                        comp.decode("latin-1"), walk.handler.decode("latin-1"), w, abs(h), bits, walk.rate))
                elif walk.kind == b"auds":
                    tagv, ch, rate = struct.unpack_from("<HHI", d, p + 8)
                    out.append("audio: format tag 0x%04x, %d ch, %d Hz" % (tagv, ch, rate))
            p += 8 + size + (size & 1)
    walk.kind = b""
    walk.handler = b""
    walk.rate = 0
    walk(12, len(d))
    return out or ["no stream headers found"]


def mpg(path):
    d = open(path, "rb").read(1 << 20)
    out = []
    if d[:4] == b"\x00\x00\x01\xba":
        out.append("program stream, %s" % ("mpeg-2 pack header" if d[4] >> 6 == 1 else "mpeg-1 pack header"))
    elif d[:1] == b"\x47":
        out.append("transport stream")
    else:
        out.append("unknown start bytes %s" % d[:8].hex())
    i = d.find(b"\x00\x00\x01\xb3")
    if i >= 0:
        w = (d[i + 4] << 4) | (d[i + 5] >> 4)
        h = ((d[i + 5] & 15) << 8) | d[i + 6]
        rates = {1: 23.976, 2: 24, 3: 25, 4: 29.97, 5: 30, 6: 50, 7: 59.94, 8: 60}
        out.append("video: mpeg sequence header %dx%d, %s fps" % (w, h, rates.get(d[i + 7] & 15, "?")))
        ext = d.find(b"\x00\x00\x01\xb5", i, i + 64)
        out.append("   %s" % ("mpeg-2 video (sequence extension present)" if ext >= 0 else "mpeg-1 video"))
    streams = sorted({d[k + 3] for k in range(len(d) - 4) if d[k:k + 3] == b"\x00\x00\x01" and d[k + 3] >= 0xBD and d[k + 3] != 0xBA} if len(d) < 400000 else set())
    names = []
    for s in streams:
        if 0xC0 <= s <= 0xDF:
            names.append("mpeg audio stream 0x%02x" % s)
        elif 0xE0 <= s <= 0xEF:
            names.append("video stream 0x%02x" % s)
        elif s == 0xBD:
            names.append("private stream 1 (ac3 or pcm audio)")
    out.append("streams: " + (", ".join(names) if names else "(not found in the first part)"))
    return out


def main():
    paths = []
    for a in sys.argv[1:] or ["."]:
        if os.path.isdir(a):
            paths += sorted(os.path.join(a, f) for f in os.listdir(a) if f.lower().endswith((".avi", ".mpg", ".mpeg")))
        else:
            paths.append(a)
    for p in paths:
        print("%s  (%d bytes)" % (os.path.basename(p), os.path.getsize(p)))
        try:
            for line in (avi(p) if p.lower().endswith(".avi") else mpg(p)):
                print("    " + line)
        except Exception as e:
            print("    could not read: %s" % e)


if __name__ == "__main__":
    main()
