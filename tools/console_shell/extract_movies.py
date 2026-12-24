"""Write the console shell movie container from the PS2 v1.01 disc.

Usage:
  py -3.13 -I tools/console_shell/extract_movies.py --scratch artifacts/p78/ps2 --out mods/ConsoleShell/movies/shell.mvs

The PS2 DATA/_LVL_PS2/MOVIES/SHELL.MVS uses the same RedMovie layout as the PC
_lvl_pc/movies/shell.mvs: ucfb, RedMovie, info with the Segment list, then Data
at 0x800 holding each segment followed by its padding. Only the payloads
differ: MPEG-2 program streams instead of Bink. The PC reader takes the file as
it is, so the layout is checked and the bytes are written unchanged.
"""

import argparse
import hashlib
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ps2disc

MEMBER = r"DATA\_LVL_PS2\MOVIES\SHELL.MVS"
REDMOVIE = (b"\x60\x70\x1f\x2f", b"\x18\x05\xf4\xf9")
INFO = b"\x05\x07\xb4\x0f"
DATA = b"\xa5\xe2\x72\xd8"
NUM_SEGMENTS = 0x40FBDEBD
SEGMENT = 0xF3C342E6
NAME = 0x8D39BDE6
LENGTH = 0x83D03615
PADDING = 0x809608B6
SEGMENT_END = 0x7DB1D043


def segments(info):
    words = struct.unpack_from("<%dI" % (len(info) // 4), info)
    count = None
    out = []
    i = 0
    while i < len(words):
        w = words[i]
        if w == NUM_SEGMENTS and count is None:
            count = words[i + 1]
            i += 2
            continue
        if w == SEGMENT:
            seg = {}
            i += 1
            while i < len(words) and words[i] != SEGMENT_END:
                if words[i] in (NAME, LENGTH, PADDING):
                    seg[words[i]] = words[i + 1]
                    i += 2
                else:
                    i += 1
            out.append((seg.get(NAME, 0), seg.get(LENGTH, 0), seg.get(PADDING, 0)))
            if len(out) == count:
                break
        i += 1
    if count is None or len(out) != count:
        raise ValueError("info lists %r segments, read %d" % (count, len(out)))
    return out


def find(data, start, end, tag):
    for t, payload, finish, _ in ps2disc._children(data, start, end):
        if t == tag:
            return payload, finish
    raise ValueError("no chunk %r" % tag)


def check(data):
    if data[:4] != b"ucfb":
        raise ValueError("not a ucfb file")
    (size,) = struct.unpack_from("<I", data, 4)
    start, end = find(data, 8, 8 + size, REDMOVIE[0])
    start, end = find(data, start, end, REDMOVIE[1])
    info_start, info_end = find(data, start, end, INFO)
    body_offset, body_end = find(data, start, end, DATA)
    info = data[info_start:info_end]
    body = memoryview(data)[body_offset:body_end]
    segs = segments(info)
    pos = 0
    for name, length, padding in segs:
        if bytes(body[pos:pos + 4]) != b"\x00\x00\x01\xba":
            raise ValueError("segment %08x at %d is not an MPEG-PS pack" % (name, body_offset + pos))
        pos += length + padding
    if pos != len(body):
        raise ValueError("segments cover %d of %d Data bytes" % (pos, len(body)))
    return segs, body_offset


def main(argv):
    ap = argparse.ArgumentParser()
    ap.add_argument("--scratch", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args(argv)
    src = os.path.join(args.scratch, MEMBER)
    if not os.path.isfile(src):
        ps2disc.extract_ps2(args.scratch)
    with open(src, "rb") as f:
        data = f.read()
    segs, body_offset = check(data)
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    tmp = args.out + ".tmp"
    with open(tmp, "wb") as f:
        f.write(data)
    os.replace(tmp, args.out)
    print("%d segments, Data at 0x%x, %d bytes, sha256 %s" % (
        len(segs), body_offset, len(data), hashlib.sha256(data).hexdigest()))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
