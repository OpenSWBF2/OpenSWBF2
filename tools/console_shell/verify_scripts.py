"""Check the console shell sources against the PS2 v1.01 script hashes.

Usage:
  py -3.13 -I tools/console_shell/verify_scripts.py --manifest mods/ConsoleShell/scripts.json
      --luac bin/Win32/Debug/LuaCompiler.exe [--bodies artifacts/p78/ps2/bodies]
      [--scratch artifacts/p78/ps2] [--only NAME] [--list NAME [--source FILE]]

Every manifest record whose source file exists is compiled with LuaCompiler -s,
a NUL is appended and the sha256 is compared with body_sha256. One line per
script reads exact, differs or missing <lvl>/<name>, then a total line
exact=N differs=N missing=N. Exit 0 only when no script differs.

--only NAME checks one script. NAME is <name> or <lvl>/<name>.
--list NAME parses the PS2 body from --bodies and the compiled source (the
manifest source, or --source FILE) and prints every function in depth-first
order with lineDefined, numparams, maxstacksize and the constant count of
both, followed by their string constants, so a reconstruction can align its
lines with the PS2 bytecode.
"""

import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
HEADER = bytes.fromhex("1b4c7561500104040406080909") + b"\x04"


class Reader:
    def __init__(self, data):
        self.data = data
        self.pos = 0

    def take(self, n):
        if n < 0 or self.pos + n > len(self.data):
            raise ValueError("bytecode truncated at %d" % self.pos)
        out = self.data[self.pos:self.pos + n]
        self.pos += n
        return out

    def byte(self):
        return self.take(1)[0]

    def int(self):
        return struct.unpack("<i", self.take(4))[0]

    def string(self):
        size = struct.unpack("<I", self.take(4))[0]
        return None if size == 0 else self.take(size)[:-1].decode("latin-1")


def parse_function(r, depth, out):
    r.string()
    record = {"depth": depth, "line": r.int()}
    r.byte()
    record["numparams"] = r.byte()
    r.byte()
    record["maxstack"] = r.byte()
    r.take(4 * r.int())
    for _ in range(r.int()):
        r.string()
        r.int()
        r.int()
    for _ in range(r.int()):
        r.string()
    strings = []
    count = r.int()
    for _ in range(count):
        kind = r.byte()
        if kind == 3:
            r.take(4)
        elif kind == 4:
            strings.append(r.string())
        elif kind != 0:
            raise ValueError("bad constant type %d" % kind)
    record["constants"] = count
    record["strings"] = strings
    out.append(record)
    for _ in range(r.int()):
        parse_function(r, depth + 1, out)
    r.take(4 * r.int())


def parse(data):
    if data.endswith(b"\0"):
        data = data[:-1]
    if data[:len(HEADER)] != HEADER:
        raise ValueError("not Lua 5.0 bytecode with the PS2/PC header")
    r = Reader(data)
    r.take(len(HEADER) + 4)
    out = []
    parse_function(r, 0, out)
    if r.pos != len(data):
        raise ValueError("%d bytes after the main function" % (len(data) - r.pos))
    return out


def compile_source(luac, source, scratch):
    work = tempfile.mkdtemp(dir=scratch)
    try:
        target = os.path.join(work, "out.luac")
        result = subprocess.run([luac, "-s", "-o", target, source], stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT)
        if result.returncode != 0:
            raise RuntimeError("LuaCompiler failed on %s: %s" % (source, result.stdout.decode(errors="replace")))
        with open(target, "rb") as f:
            return f.read() + b"\0"
    finally:
        shutil.rmtree(work)


def select(records, name):
    hits = [r for r in records if name in (r["name"], r["lvl"] + "/" + r["name"])]
    if len(hits) != 1:
        raise SystemExit("%s matches %d scripts" % (name, len(hits)))
    return hits[0]


def listing(record, bodies, source_bytes):
    with open(os.path.join(bodies, record["lvl"], record["name"] + ".luac"), "rb") as f:
        ps2 = parse(f.read())
    src = parse(source_bytes) if source_bytes is not None else []
    print("fn depth | ps2 line np ms k | src line np ms k")
    for i in range(max(len(ps2), len(src))):
        a = ps2[i] if i < len(ps2) else None
        b = src[i] if i < len(src) else None
        cols = []
        for f in (a, b):
            cols.append("%8d %2d %2d %3d" % (f["line"], f["numparams"], f["maxstack"], f["constants"]) if f else "%17s" % "-")
        depth = (a or b)["depth"]
        mark = "" if a and b and (a["line"], a["numparams"], a["maxstack"], a["constants"]) == (
            b["line"], b["numparams"], b["maxstack"], b["constants"]) else "  <>"
        print("%2d %5d | %s | %s%s" % (i, depth, cols[0], cols[1], mark))
        sa = a["strings"] if a else []
        sb = b["strings"] if b else []
        if sa == sb:
            print("         k: " + " ".join(repr(s) for s in sa))
        else:
            print("     ps2 k: " + " ".join(repr(s) for s in sa))
            print("     src k: " + " ".join(repr(s) for s in sb))


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--manifest", required=True)
    parser.add_argument("--luac", required=True)
    parser.add_argument("--bodies", default=os.path.join("artifacts", "p78", "ps2", "bodies"))
    parser.add_argument("--scratch", default=os.path.join("artifacts", "p78", "ps2"))
    parser.add_argument("--only")
    parser.add_argument("--list")
    parser.add_argument("--source")
    args = parser.parse_args(argv)

    if not os.path.isfile(args.luac):
        print("LuaCompiler not found: %s (build LuaCompiler.vcxproj first)" % args.luac, file=sys.stderr)
        return 1
    args.luac = os.path.abspath(args.luac)
    with open(args.manifest, encoding="utf-8") as f:
        records = json.load(f)["scripts"]
    os.makedirs(args.scratch, exist_ok=True)

    if args.list:
        record = select(records, args.list)
        source = args.source or os.path.join(ROOT, record["source"])
        data = compile_source(args.luac, source, args.scratch) if os.path.isfile(source) else None
        listing(record, args.bodies, data)
        return 0

    if args.only:
        records = [select(records, args.only)]
    counts = {"exact": 0, "differs": 0, "missing": 0}
    for record in records:
        source = os.path.join(ROOT, record["source"])
        if not os.path.isfile(source):
            state = "missing"
        else:
            digest = hashlib.sha256(compile_source(args.luac, source, args.scratch)).hexdigest()
            state = "exact" if digest == record["body_sha256"] else "differs"
        counts[state] += 1
        print("%s %s/%s" % (state, record["lvl"], record["name"]))
    print("exact=%d differs=%d missing=%d" % (counts["exact"], counts["differs"], counts["missing"]))
    return 1 if counts["differs"] else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
