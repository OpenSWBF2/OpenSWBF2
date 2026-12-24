"""Write the PS2 v1.01 shell and common script manifest from the disc.

Usage:
  py -3.13 -I tools/console_shell/extract_scripts.py --scratch artifacts/p78/ps2
      --manifest mods/ConsoleShell/scripts.json

Extracts SHELL.LVL and COMMON.LVL into <scratch> (see ps2disc.py), dumps every
scr_ BODY payload to <scratch>/bodies/<lvl>/<name>.luac and writes <manifest>
as {"scripts": [...]} sorted by lvl then name. Each record has the string
fields name, lvl, body_sha256 (sha256 of the BODY payload with its trailing
NUL), source, reference and deviations. reference and deviations are kept from
an existing manifest. Exits 1 unless SHELL.LVL has 91 scripts and COMMON.LVL 42.
"""

import argparse
import hashlib
import json
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ps2disc

LVLS = (("common", r"DATA\_LVL_PS2\COMMON.LVL", 42), ("shell", r"DATA\_LVL_PS2\SHELL.LVL", 91))


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--scratch", required=True)
    parser.add_argument("--manifest", required=True)
    args = parser.parse_args(argv)

    ps2disc.extract_ps2(args.scratch)
    old = {}
    if os.path.isfile(args.manifest):
        with open(args.manifest, encoding="utf-8") as f:
            for r in json.load(f)["scripts"]:
                old[(r["lvl"], r["name"])] = r

    records = []
    for lvl, member, expected in LVLS:
        with open(os.path.join(args.scratch, member), "rb") as f:
            data = f.read()
        found = {}
        for name, body in ps2disc.scripts(data):
            if name in found:
                print("duplicate script %s/%s" % (lvl, name), file=sys.stderr)
                return 1
            found[name] = body
        if len(found) != expected:
            print("%s has %d scripts, expected %d" % (member, len(found), expected), file=sys.stderr)
            return 1
        out = os.path.join(args.scratch, "bodies", lvl)
        os.makedirs(out, exist_ok=True)
        for name in sorted(found):
            body = found[name]
            with open(os.path.join(out, name + ".luac"), "wb") as f:
                f.write(body)
            prior = old.get((lvl, name), {})
            records.append({
                "name": name,
                "lvl": lvl,
                "body_sha256": hashlib.sha256(body).hexdigest(),
                "source": "mods/ConsoleShell/scripts/%s/%s.lua" % (lvl, name),
                "reference": prior.get("reference", ""),
                "deviations": prior.get("deviations", ""),
            })

    os.makedirs(os.path.dirname(os.path.abspath(args.manifest)), exist_ok=True)
    text = json.dumps({"scripts": records}, indent=2) + "\n"
    with open(args.manifest, "w", encoding="utf-8", newline="\r\n") as f:
        f.write(text)
    print("%d scripts written to %s" % (len(records), args.manifest))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
