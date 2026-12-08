"""Draw and compare the interface layout dumps written by BattlefrontII.exe.

Write a dump (no window, no screenshots):
  BattlefrontII.exe <mission> -norender -win -resolution <w> <h> -hudscale <50..200>
      -hudwidth <0..100>
      -nosound -fixedrate 30 -nowait -seed 1 -layoutdump <file> <turn> <screen|->
  <screen> is the script screen that must be current (ifs_sideselect1 is the team
  select screen), or - to dump whatever is up at <turn>. Add -inputscript <csv> to
  spawn the player first. The game removes an old <file> at start and exits
  non-zero without writing one when the dump cannot be made.

Dump lines:
  screen <w> <h> hudscale <s> hudwidth <p> mission <m|-> turn <t> ifscreen <name|->
  (a dump written before hudwidth existed has no hudwidth field and reads as 0)
  hud <id> <factory> <name>
  el <full|viewN> <group>/<path> <type> <crc> <id> <on> <vis> <alpha>
     <x0> <y0> <x1> <y1> <sx> <sy>
     <font crc> <font h> <text sx> <text sy> <box w> <box h>
  <on> is the element's own enable flag, <vis> is 1 when it and every parent are
  enabled, <alpha> is the alpha it is drawn with (0-255, 0 is not drawn). The
  rectangle is in screen pixels and is - - - - for groups, models and text that
  is not drawn. <sx> <sy> are screen pixels per element unit. The last six
  columns are - for everything but text.

Usage:
  layoutdump.py draw <dump> <out.png>
  layoutdump.py diff <dumpA> <dumpB>
  layoutdump.py --selftest

Only elements that are shown (vis 1, alpha above 0, a rectangle with an area)
are drawn and compared. diff matches elements by screen and tree path, scales
both to a screen height of 1, and flags an element whose size, vertical position
or horizontal position (against the left edge, the centre or the right edge of
the screen, or the left or right edge of the HUD anchor area that the dump's
hudwidth gives) is off by more than one pixel of the smaller dump. It prints
the hudscale and hudwidth of both dumps and flags each one that differs as its
own row. Text is also flagged when its
font differs or when its glyph size (font h x text scale x sx, sy) or its box
(box x sx, sy) is off by more than that pixel. The 16:9 column is the rectangle
inside the centred 16:9 area. Exit code 1 when anything is flagged.
"""
import sys

COLOURS = {"bitmap": (0, 200, 255), "border": (255, 160, 0), "text": (120, 255, 120),
           "other": (255, 80, 255)}


def load(lines):
    dump = {"hud": {}, "el": {}}
    for line in lines:
        f = line.split()
        if not f:
            continue
        if f[0] == "screen":
            head = dict(zip(f[3::2], f[4::2]))
            dump.update(w=int(f[1]), h=int(f[2]), hudscale=int(head["hudscale"]),
                        hudwidth=int(head.get("hudwidth", 0)))
        elif f[0] == "hud":
            dump["hud"][f[1]] = " ".join(f[3:])
        elif f[0] == "el":
            rect = None if f[9] == "-" else tuple(float(v) for v in f[9:13])
            text = None if f[15] == "-" else (f[15],) + tuple(float(v) for v in f[16:21])
            dump["el"][f[1] + " " + f[2]] = {
                "type": f[3], "name": dump["hud"].get(f[5], ""), "vis": f[7] == "1",
                "alpha": int(f[8]), "rect": rect, "scale": (float(f[13]), float(f[14])),
                "text": text}
    return dump


def load_file(path):
    with open(path) as handle:
        return load(handle)


def shown(dump):
    return {k: e for k, e in dump["el"].items() if e["vis"] and e["alpha"] and e["rect"]
            and e["rect"][0] < e["rect"][2] and e["rect"][1] < e["rect"][3]}


def draw(dump, out):
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        print("draw needs Pillow: python -m pip install pillow")
        return 1
    image = Image.new("RGB", (dump["w"], dump["h"]), (16, 16, 16))
    pen = ImageDraw.Draw(image)
    for element in shown(dump).values():
        colour = COLOURS[element["type"]]
        x0, y0, x1, y1 = element["rect"]
        pen.rectangle((x0, y0, max(x0, x1 - 1), max(y0, y1 - 1)), outline=colour)
        if element["name"]:
            pen.text((x0 + 2, y0 + 1), element["name"], fill=colour)
    image.save(out)
    return 0


def norm(dump, rect):
    w, h = dump["w"], dump["h"]
    left = (w - h * 16.0 / 9.0) / 2.0
    w169 = (h * 16 + 8) // 9
    area = w169 + (w - w169) * dump["hudwidth"] // 100 if w > w169 else w
    edge = int((w - area) * 0.5)
    return ([v / h for v in rect],
            [(rect[0] - left) / h, rect[1] / h, (rect[2] - left) / h, rect[3] / h],
            ((rect[0] - edge) / h, (edge + area - rect[2]) / h))


def text_sizes(dump, element):
    sx, sy = (v / dump["h"] for v in element["scale"])
    _, font_h, text_sx, text_sy, box_w, box_h = element["text"]
    return (font_h * text_sx * sx, font_h * text_sy * sy), (box_w * sx, box_h * sy)


def diff(a, b):
    px = 1.0 / min(a["h"], b["h"])
    tol = px * 1.0001
    sa, sb = shown(a), shown(b)
    rows = [(True, key, "A %d B %d" % (a[key], b[key])) for key in ("hudscale", "hudwidth")
            if a[key] != b[key]]
    for key in sorted(set(sa) | set(sb)):
        ea, eb = sa.get(key), sb.get(key)
        e = ea or eb
        label = "%s %s %s" % (key, e["type"], e["name"] or "-")
        if not ea or not eb:
            rows.append((True, label, "only in %s" % ("A" if ea else "B")))
            continue
        if ea["type"] != eb["type"]:
            rows.append((True, label, "type differs, B is %s" % eb["type"]))
            continue
        (na, wa, ha), (nb, wb, hb) = norm(a, ea["rect"]), norm(b, eb["rect"])
        aspect_a, aspect_b = a["w"] / a["h"], b["w"] / b["h"]
        size = max(abs((na[2] - na[0]) - (nb[2] - nb[0])), abs((na[3] - na[1]) - (nb[3] - nb[1])))
        moves = {"left": abs(na[0] - nb[0]), "centre": abs(wa[0] - wb[0]),
                 "right": abs((aspect_a - na[2]) - (aspect_b - nb[2])),
                 "area-left": abs(ha[0] - hb[0]), "area-right": abs(ha[1] - hb[1])}
        anchor = min(moves, key=moves.get)
        why = []
        if size > tol:
            why.append("size %.2fpx" % (size / px))
        if abs(na[1] - nb[1]) > tol:
            why.append("y %.2fpx" % (abs(na[1] - nb[1]) / px))
        if moves[anchor] > tol:
            why.append("x %.2fpx" % (moves[anchor] / px))
        if ea["text"] and eb["text"]:
            if ea["text"][0] != eb["text"][0]:
                why.append("font differs")
            for name, pa, pb in zip(("text scale", "box"), text_sizes(a, ea), text_sizes(b, eb)):
                off = max(abs(pa[0] - pb[0]), abs(pa[1] - pb[1]))
                if off > tol:
                    why.append("%s %.2fpx" % (name, off / px))
        text = "A h[%s] 16:9[%s] B h[%s] 16:9[%s] anchor=%s" % tuple(
            [" ".join("%.4f" % v for v in r) for r in (na, wa, nb, wb)] + [anchor])
        rows.append((bool(why), label, text + (" " + ", ".join(why) if why else "")))
    return rows


def selftest():
    head = "screen %d %d hudscale 100 mission - turn 1 ifscreen -\nhud 01 Bitmap left\nhud 02 Bitmap mid\n"
    body = "el full 0/0 bitmap 0x1 01 1 1 255 %g %g %g %g 1 1 - - - - - -\n" \
           "el full 0/1 bitmap 0x2 02 1 1 255 %g %g %g %g 1 1 - - - - - -\n" \
           "el full 0/2 bitmap 0x3 03 1 0 255 0 0 9 9 1 1 - - - - - -\n" \
           "el full 0/3 bitmap 0x4 04 1 1 0 0 0 9 9 1 1 - - - - - -\n" \
           "el full 0/4 text 0x5 05 1 1 0 - - - - 1 1 0xF 13 1 1 0 0\n" \
           "el full 0/5 group 0x6 06 1 1 255 - - - - 1 1 - - - - - -\n"
    text = "el full 0/6 text 0x7 07 1 1 255 10 10 50 30 %g %g %s 20 1 1 %d 0\n"
    a = load((head % (1920, 1080) + body % (10, 10, 110, 60, 910, 500, 1010, 580)).splitlines())
    twice = load((head % (3840, 2160) + body % (20, 20, 220, 120, 1820, 1000, 2020, 1160)).splitlines())
    wide = load((head % (2560, 1080) + body % (10, 10, 110, 60, 1230, 500, 1330, 580)).splitlines())
    bad = load((head % (2560, 1080) + body % (10, 10, 140, 60, 1100, 500, 1200, 580)).splitlines())
    assert a["w"] == 1920 and a["h"] == 1080 and len(a["el"]) == 6 and a["hudwidth"] == 0
    new = load(["screen 3840 1080 hudscale 100 hudwidth 55 mission geo1c_con turn 300 ifscreen -"])
    assert new["w"] == 3840 and new["h"] == 1080 and new["hudwidth"] == 55
    assert a["el"]["full 0/0"]["name"] == "left" and sorted(shown(a)) == ["full 0/0", "full 0/1"]
    assert a["el"]["full 0/3"]["alpha"] == 0 and a["el"]["full 0/4"]["rect"] is None
    assert a["el"]["full 0/4"]["text"] == ("0xF", 13.0, 1.0, 1.0, 0.0, 0.0)
    assert [r[0] for r in diff(a, twice)] == [False, False]
    rows = diff(a, wide)
    assert [r[0] for r in rows] == [False, False]
    assert "anchor=left" in rows[0][2] and "anchor=centre" in rows[1][2]
    assert [r[0] for r in diff(a, bad)] == [True, True]

    half = head.replace("hudscale 100", "hudscale 100 hudwidth 50")
    sides = ((2560, 1080, 170, 10, 270, 60, 2290, 500, 2390, 580),
             (3840, 1080, 490, 10, 590, 60, 3250, 500, 3350, 580))
    h2560, h3840 = (load((half % s[:2] + body % s[2:]).splitlines()) for s in sides)
    assert h2560["hudwidth"] == 50 and h2560["hudscale"] == 100
    rows = diff(h2560, h3840)
    assert [r[0] for r in rows] == [False, False]
    assert "anchor=area-left" in rows[0][2] and "anchor=area-right" in rows[1][2]
    z2560, z3840 = (load((head % s[:2] + body % s[2:]).splitlines()) for s in sides)
    assert [r[0] for r in diff(z2560, z3840)] == [True, True]
    assert diff(z2560, h2560)[0] == (True, "hudwidth", "A 0 B 50")
    scaled = load((head % sides[0][:2]).replace("hudscale 100", "hudscale 150").splitlines())
    assert diff(z2560, scaled)[0] == (True, "hudscale", "A 100 B 150")

    one = "el full 0/0 bitmap 0x1 01 1 1 255 10 10 110 60 1 1 - - - - - -\n"
    other = "el full 0/0 border 0x1 01 1 1 255 10 10 110 60 1 1 - - - - - -\n"
    extra = "el full 0/9 bitmap 0x9 09 1 1 255 0 0 9 9 1 1 - - - - - -\n"
    base = load((head % (1920, 1080) + one).splitlines())
    rows = diff(base, load((head % (1920, 1080) + other).splitlines()))
    assert [(r[0], r[2]) for r in rows] == [(True, "type differs, B is border")]
    more = load((head % (1920, 1080) + one + extra).splitlines())
    assert [r[0] for r in diff(base, more)] == [False, True]
    assert diff(base, more)[1][2] == "only in B" and diff(more, base)[1][2] == "only in A"

    plain = load((head % (1920, 1080) + text % (1, 1, "0xA", 100)).splitlines())
    same = load((head % (3840, 2160) + (text % (2, 2, "0xA", 100)).replace(
        "10 10 50 30", "20 20 100 60")).splitlines())
    assert [r[0] for r in diff(plain, same)] == [False]
    for line, why in ((text % (1, 1, "0xB", 100), "font differs"),
                      (text % (1, 1.2, "0xA", 100), "text scale 4.00px"),
                      (text % (1, 1, "0xA", 120), "box 20.00px")):
        rows = diff(plain, load((head % (1920, 1080) + line).splitlines()))
        assert rows[0][0] and rows[0][2].endswith(why), rows
    print("selftest ok")


def main(argv):
    if argv[1:] == ["--selftest"]:
        selftest()
        return 0
    if len(argv) == 4 and argv[1] == "draw":
        return draw(load_file(argv[2]), argv[3])
    if len(argv) == 4 and argv[1] == "diff":
        a, b = load_file(argv[2]), load_file(argv[3])
        for name, dump in (("A", a), ("B", b)):
            print("%s %dx%d hudscale %d hudwidth %d" % (name, dump["w"], dump["h"],
                                                        dump["hudscale"], dump["hudwidth"]))
        rows = diff(a, b)
        for flagged, label, text in rows:
            print("%s %s %s" % ("FLAG" if flagged else "ok  ", label, text))
        count = sum(1 for row in rows if row[0])
        print("%d rows, %d flagged" % (len(rows), count))
        return 1 if count else 0
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
