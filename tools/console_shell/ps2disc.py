"""Disc extraction and lvl chunk walk shared by the console_shell tools.

Usage:
  py -3.13 -I tools/console_shell/ps2disc.py ps2 <dest>
  py -3.13 -I tools/console_shell/ps2disc.py xbox <dest>

ps2 pulls the v1.01 ISO out of the solid 7z into <dest>, extracts SHELL.LVL,
COMMON.LVL, CORE.LVL and MOVIES/SHELL.MVS from it with their disc paths, then
deletes the ISO. xbox extracts common.lvl from the Xbox retail archive. Members
that already exist under <dest> are not extracted again.

SWBF2_SEVENZIP names 7z.exe and SWBF2_CONSOLE_REFS the folder that holds the
PS2 and Xbox archives; without them the paths of the original machine are used.

walk(data) yields (id, payload, offset) for every chunk below the root ucfb and
descends into lvl_ and scr_ the way tools/lvl_build.cpp parse does. A chunk
that runs past its parent raises ValueError.
"""

import os
import struct
import subprocess
import sys

SEVENZIP = os.environ.get("SWBF2_SEVENZIP", r"C:\Program Files\7-Zip\7z.exe")
REFS = os.environ.get("SWBF2_CONSOLE_REFS", r"C:\Dev\swbf2decomp\.refs\SWBF Builds\SWBF2")
PS2_ARCHIVE = REFS + r"\PS2\Star Wars - Battlefront II (v1.01).7z"
PS2_ISO = "Star Wars - Battlefront II (v1.01).iso"
PS2_MEMBERS = [
    r"DATA\_LVL_PS2\SHELL.LVL",
    r"DATA\_LVL_PS2\COMMON.LVL",
    r"DATA\_LVL_PS2\CORE.LVL",
    r"DATA\_LVL_PS2\MOVIES\SHELL.MVS",
]
XBOX_ARCHIVE = REFS + r"\Xbox\Star Wars Battlefront II.7z"
XBOX_MEMBERS = [r"Star Wars Battlefront II\Data\_LVL_XBOX\common.lvl"]
CONTAINERS = (b"ucfb", b"lvl_", b"scr_")


def _run(args):
    result = subprocess.run(args, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    if result.returncode != 0:
        raise RuntimeError("7z failed: " + result.stdout.decode(errors="replace")[-2000:])


def extract(archive, iso_name, members, dest):
    os.makedirs(dest, exist_ok=True)
    wanted = [m for m in members if not os.path.isfile(os.path.join(dest, m))]
    if not wanted:
        return [os.path.join(dest, m) for m in members]
    source = archive
    iso = None
    if iso_name:
        iso = os.path.join(dest, iso_name)
        if not os.path.isfile(iso):
            _run([SEVENZIP, "x", "-y", "-o" + dest, archive, iso_name])
        source = iso
    try:
        _run([SEVENZIP, "x", "-y", "-o" + dest, source] + wanted)
    finally:
        if iso and os.path.isfile(iso):
            os.remove(iso)
    missing = [m for m in members if not os.path.isfile(os.path.join(dest, m))]
    if missing:
        raise RuntimeError("not in archive: " + ", ".join(missing))
    return [os.path.join(dest, m) for m in members]


def extract_ps2(dest):
    return extract(PS2_ARCHIVE, PS2_ISO, PS2_MEMBERS, dest)


def extract_xbox(dest):
    return extract(XBOX_ARCHIVE, None, XBOX_MEMBERS, dest)


def _children(data, start, end):
    pos = start
    while pos < end:
        if end - pos < 8:
            raise ValueError("truncated chunk header at %d" % pos)
        tag = data[pos:pos + 4]
        (size,) = struct.unpack_from("<I", data, pos + 4)
        payload = pos + 8
        if size > end - payload:
            raise ValueError("chunk %r at %d ends past parent" % (tag, pos))
        finish = payload + size
        aligned = (finish + 3) & ~3
        if aligned > end and finish != end:
            raise ValueError("padding past parent at %d" % pos)
        yield tag, payload, finish, pos
        pos = min(aligned, end)


def walk(data):
    if len(data) < 8 or data[:4] != b"ucfb":
        raise ValueError("not a ucfb file")
    (size,) = struct.unpack_from("<I", data, 4)
    if size > len(data) - 8:
        raise ValueError("ucfb ends past file")
    stack = [(8, 8 + size)]
    while stack:
        start, end = stack.pop()
        nested = []
        for tag, payload, finish, offset in _children(data, start, end):
            yield tag.decode("latin-1"), data[payload:finish], offset
            if tag in CONTAINERS:
                nested.append((payload, finish))
        stack.extend(reversed(nested))


def scripts(data):
    for tag, payload, offset in walk(data):
        if tag != "scr_":
            continue
        fields = {}
        for sub, start, finish, _ in _children(payload, 0, len(payload)):
            fields.setdefault(sub.decode("latin-1"), payload[start:finish])
        if "NAME" not in fields or "BODY" not in fields:
            raise ValueError("scr_ at %d lacks NAME or BODY" % offset)
        yield fields["NAME"].split(b"\0", 1)[0].decode("latin-1"), fields["BODY"]


def main(argv):
    if len(argv) != 2 or argv[0] not in ("ps2", "xbox"):
        print(__doc__)
        return 2
    paths = extract_ps2(argv[1]) if argv[0] == "ps2" else extract_xbox(argv[1])
    for path in paths:
        print(path)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
