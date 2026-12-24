"""Convert the PS2 shell textures and the Xbox button glyphs into PC tex_ chunks.

Usage:
  py -3.13 -I tools/console_shell/extract_assets.py --scratch artifacts/p78
      --out mods/ConsoleShell [--textures-only]

Extracts the PS2 lvls into <scratch>/ps2 and the Xbox common.lvl into
<scratch>/xbox (see ps2disc.py). Every PS2 tex_ in SHELL.LVL and COMMON.LVL is
decoded (RLE palette and pixels as ps2RedTexture.cpp reads them) into an
A8R8G8B8 PC tex_ of the same name. Every Xbox btn* tex_ becomes xbox_<name>:
format 0x0E BODY is copied into a DXT3 tex_, format 0x1A (16 bpp swizzled A8L8
per the XBE D3D format table) is unswizzled into A8R8G8B8.

Unless --textures-only, the four PS2 CORE.LVL gamefonts get their FTEX pages
converted the same way (HEAD, NAME and FBOD copied), and the six CORE.LVL Locl
and two SHELL.LVL mcfg chunks are copied byte for byte. <out>/assets.lvl is a
ucfb of textures by name, fonts, Locl, mcfg. <out>/assets.json lists the
textures and each font's HEAD metrics.
"""

import argparse
import json
import os
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ps2disc

PS2_LVLS = (("ps2:shell", r"DATA\_LVL_PS2\SHELL.LVL", 56), ("ps2:common", r"DATA\_LVL_PS2\COMMON.LVL", 80))
PS2_CORE = r"DATA\_LVL_PS2\CORE.LVL"
FONTS = ("gamefont_large", "gamefont_medium", "gamefont_small", "gamefont_tiny")
XBOX_COMMON = ps2disc.XBOX_MEMBERS[0]
FORMAT_A8R8G8B8 = 21
FORMAT_DXT3 = 0x33545844
FORMAT_NAMES = {FORMAT_A8R8G8B8: "A8R8G8B8", FORMAT_DXT3: "DXT3"}
XBOX_DXT23 = 0x0E
XBOX_A8L8 = 0x1A


def kids(buf):
    return [(t.decode("latin-1"), buf[s:f]) for t, s, f, _ in ps2disc._children(buf, 0, len(buf))]


def top(path):
    with open(path, "rb") as f:
        data = f.read()
    if data[:4] != b"ucfb":
        raise ValueError(path + " is not a ucfb file")
    (size,) = struct.unpack_from("<I", data, 4)
    if size > len(data) - 8:
        raise ValueError(path + " ucfb ends past file")
    return kids(data[8:8 + size])


def only(children, tag, where):
    found = [p for t, p in children if t == tag]
    if len(found) != 1:
        raise ValueError("%s has %d %s chunks" % (where, len(found), tag))
    return found[0]


def cname(payload):
    return payload.split(b"\0", 1)[0].decode("latin-1")


def chunk(tag, payload):
    return tag.encode("latin-1") + struct.pack("<I", len(payload)) + payload + b"\0" * (-len(payload) & 3)


def rle(body, count, unit, where):
    out = bytearray()
    p = 0
    while len(out) < count * unit:
        if p >= len(body):
            raise ValueError(where + " RLE BODY ends early")
        c = body[p]
        p += 1
        if c & 0x80:
            run = body[p:p + unit] * (c + 1 - 0x80)
            p += unit
        else:
            run = body[p:p + (c + 1) * unit]
            p += (c + 1) * unit
        if p > len(body):
            raise ValueError(where + " RLE BODY ends early")
        out += run
    if len(out) != count * unit or p != len(body):
        raise ValueError(where + " RLE BODY does not match its declared size")
    return bytes(out)


def ps2_palette(pal, where):
    k = kids(pal)
    entries, bits = struct.unpack_from("<HH", only(k, "INFO", where + " pal_"))
    if bits not in (24, 32) or not 0 < entries <= 256:
        raise ValueError("%s palette %d entries %d bits" % (where, entries, bits))
    unit = bits // 8
    raw = rle(only(k, "BODY", where + " pal_"), entries, unit, where + " palette")
    out = []
    for i in range(entries):
        q = raw[i * unit:(i + 1) * unit]
        a, b, g, r = q if unit == 4 else (255,) + tuple(q)
        out.append(bytes((b, g, r, a)))
    return out


def ps2_texture(payload, where):
    k = kids(payload)
    name = cname(only(k, "NAME", where))
    w, h, bpp, _ = struct.unpack_from("<HHHH", only(k, "INFO", name))
    if bpp not in (4, 8):
        raise ValueError("%s has %d bpp" % (name, bpp))
    palette = ps2_palette(only(k, "pal_", name), name)
    indices = rle(only(k, "BODY", name), w * h * bpp // 8, 1, name)
    if bpp == 4:
        indices = bytes(n for b in indices for n in (b & 15, b >> 4))
    if max(indices) >= len(palette):
        raise ValueError(name + " index past its palette")
    return name, w, h, b"".join(palette[i] for i in indices)


def swizzle_masks(w, h):
    mx = my = 0
    bit = mbit = 1
    while bit < w or bit < h:
        if bit < w:
            mx |= mbit
            mbit <<= 1
        if bit < h:
            my |= mbit
            mbit <<= 1
        bit <<= 1
    return mx, my


def xbox_a8l8(body, w, h):
    mx, my = swizzle_masks(w, h)
    out = bytearray()
    oy = 0
    for _ in range(h):
        ox = 0
        for _ in range(w):
            p = (ox + oy) * 2
            lum, alpha = body[p], body[p + 1]
            out += bytes((lum, lum, lum, alpha))
            ox = (ox - mx) & mx
        oy = (oy - my) & my
    return bytes(out)


def xbox_texture(payload):
    k = kids(payload)
    name = cname(only(k, "NAME", "xbox tex_"))
    w, h, depth, mips, kind, fmt, size = struct.unpack("<HHHHIII", only(k, "INFO", name))
    body = only(k, "BODY", name)
    if depth != 1 or mips != 1 or kind != 1 or size != len(body):
        raise ValueError("%s: depth %d mips %d type %d size %d body %d" % (name, depth, mips, kind, size, len(body)))
    if fmt == XBOX_DXT23 and size == w * h:
        return name, w, h, FORMAT_DXT3, body, fmt
    if fmt == XBOX_A8L8 and size == w * h * 2:
        return name, w, h, FORMAT_A8R8G8B8, xbox_a8l8(body, w, h), fmt
    raise ValueError("%s: Xbox format 0x%02X with %d bytes" % (name, fmt, size))


def pc_texture(name, w, h, fmt, body):
    level = chunk("LVL_", chunk("INFO", struct.pack("<II", 0, len(body))) + chunk("BODY", body))
    info = struct.pack("<IHHHHBBH", fmt, w, h, 1, 1, 1, 0, 0)
    return chunk("tex_", chunk("NAME", name.encode("latin-1") + b"\0") + chunk("INFO", struct.pack("<II", 1, fmt)) +
                 chunk("FMT_", chunk("INFO", info) + chunk("FACE", level)))


def textures(scratch):
    ps2 = os.path.join(scratch, "ps2")
    ps2disc.extract_ps2(ps2)
    ps2disc.extract_xbox(os.path.join(scratch, "xbox"))
    out = {}
    for source, member, expected in PS2_LVLS:
        found = 0
        for tag, payload in top(os.path.join(ps2, member)):
            if tag == "tex_":
                name, w, h, pixels = ps2_texture(payload, member)
                out[name] = ({"name": name, "source": source, "width": w, "height": h, "format": "A8R8G8B8"},
                             pc_texture(name, w, h, FORMAT_A8R8G8B8, pixels))
                found += 1
        if found != expected:
            raise ValueError("%s has %d textures, expected %d" % (member, found, expected))
    for tag, payload in top(os.path.join(scratch, "xbox", XBOX_COMMON)):
        if tag != "tex_":
            continue
        name = cname(only(kids(payload), "NAME", "xbox tex_"))
        if not name.startswith("btn"):
            continue
        name, w, h, fmt, body, xfmt = xbox_texture(payload)
        pc_name = "xbox_" + name
        if pc_name in out:
            raise ValueError("duplicate texture " + pc_name)
        out[pc_name] = ({"name": pc_name, "source": "xbox:common", "width": w, "height": h,
                         "format": FORMAT_NAMES[fmt], "xbox_format": "0x%02X" % xfmt},
                        pc_texture(pc_name, w, h, fmt, body))
    return [out[n] for n in sorted(out)]


def font(payload):
    k = kids(payload)
    name = cname(only(k, "NAME", "font"))
    glyphs, num_textures, height, ascent, descent = struct.unpack("<HBBBB", only(k, "HEAD", name))
    if len(only(k, "FBOD", name)) != glyphs * 24:
        raise ValueError(name + " FBOD size does not match HEAD")
    out = b""
    pages = []
    for tag, child in k:
        if tag == "FTEX":
            ftex = kids(child)
            if len(ftex) != num_textures * 2:
                raise ValueError(name + " FTEX page count does not match HEAD")
            converted = b""
            for (ntag, page_name), (ttag, page) in zip(ftex[0::2], ftex[1::2]):
                if ntag != "NAME" or ttag != "tex_":
                    raise ValueError(name + " FTEX is not NAME/tex_ pairs")
                tex_name, w, h, pixels = ps2_texture(page, name)
                if tex_name != cname(page_name):
                    raise ValueError(name + " FTEX NAME differs from its tex_")
                converted += chunk("NAME", page_name) + pc_texture(tex_name, w, h, FORMAT_A8R8G8B8, pixels)
                pages.append({"name": tex_name, "width": w, "height": h})
            out += chunk("FTEX", converted)
        else:
            out += chunk(tag, child)
    record = {"name": name, "numGlyphs": glyphs, "numTextures": num_textures, "height": height,
              "ascent": ascent, "descent": descent, "pages": pages}
    return record, chunk("font", out)


def core_chunks(scratch):
    fonts, locl = [], []
    for tag, payload in top(os.path.join(scratch, "ps2", PS2_CORE)):
        if tag == "font":
            fonts.append(font(payload))
        elif tag == "Locl":
            locl.append(chunk(tag, payload))
    names = [r["name"] for r, _ in fonts]
    if names != list(FONTS) or len(locl) != 6:
        raise ValueError("CORE.LVL fonts %s, %d Locl" % (names, len(locl)))
    mcfg = [chunk(t, p) for t, p in top(os.path.join(scratch, "ps2", PS2_LVLS[0][1])) if t == "mcfg"]
    if len(mcfg) != 2:
        raise ValueError("SHELL.LVL has %d mcfg" % len(mcfg))
    return fonts, locl, mcfg


def write_json(path, data):
    with open(path, "w", encoding="utf-8", newline="\r\n") as f:
        f.write(json.dumps(data, indent=2) + "\n")


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--scratch", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--textures-only", action="store_true")
    args = parser.parse_args(argv)
    tex = textures(args.scratch)
    os.makedirs(args.out, exist_ok=True)
    data = {"textures": [record for record, _ in tex]}
    xbox = sum(r["source"] == "xbox:common" for r, _ in tex)
    print("textures %d (ps2 %d, xbox %d)" % (len(tex), len(tex) - xbox, xbox))
    if not args.textures_only:
        fonts, locl, mcfg = core_chunks(args.scratch)
        data["fonts"] = [record for record, _ in fonts]
        body = b"".join([c for _, c in tex] + [c for _, c in fonts] + locl + mcfg)
        with open(os.path.join(args.out, "assets.lvl"), "wb") as f:
            f.write(b"ucfb" + struct.pack("<I", len(body)) + body)
        print("fonts %d, Locl %d, mcfg %d, assets.lvl %d bytes" % (len(fonts), len(locl), len(mcfg), len(body) + 8))
    write_json(os.path.join(args.out, "assets.json"), data)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
