import argparse
import json
import math
import os
import sys

DESCRIPTION = """Compare -uidump directories in frame-relative dp.

  uidiff.py OLD_DIR NEW_DIR [--tol 0.5] [--otol 0.0001] [--screen NAME]
  uidiff.py --held NEW_DIR [--tol 0.5] [--screen NAME]
  uidiff.py --selftest

OLD_DIR NEW_DIR: engine elements are matched old to new by first Lua alias,
then tree path, and their four rect_dp edges compared. When only NEW_DIR has
RmlUi documents (old UI against new UI), each visible RmlUi element is matched
to an old engine element by mirror.engine, then inside the document's held
set (or the visible engine elements when nothing is held) by equal text or
equal texture hash, then nearest centre among the boxes whose four edges are
all within 8 dp. Text and texture matches are one to one: all candidate pairs
are scored (text by the alignment anchor distance used for the compare, plus
the baseline distance outside the engine box; texture by centre distance) and
assigned from the smallest score, each engine element at most once. A pair
over 32 dp is not taken; an element left without a match that had candidates
is listed as ambiguous. When both dumps have RmlUi documents (two platforms or
two builds), the RmlUi elements are compared with each other by document and
element index instead.

--held NEW_DIR: the same RmlUi-to-engine match inside one dump, held engine
elements against the RmlUi elements that replace them.

RmlUi elements under a CSS transform carry rect_dp_xf (the transformed box)
and transform; those are used instead of the layout box, and transformed text
is placed by mapping its line ends through the transform.

An RmlUi image is compared with its engine element's rect_drawn_dp (the
rounded vertices the engine draws) when that element has one, otherwise with
rect_dp. Box deltas over --tol are flagged. Text is compared by its alignment anchor
(left, centre or right edge) and flagged over --tol; the width difference is
listed as "text width (font)" and the baseline must fall inside the engine
text box. Alpha of pulsed elements is listed, not flagged. Every rect_dp is
checked against its rect_px and the frame (engine: px * dp_per_px; RmlUi:
(px - rml_frame origin) / dp_ratio). Rects written as null (non-finite) are
left out and counted per screen.

HUD (rml_hud): each RmlUi HUD record is matched to its engine leaf by path
(--held: the same dump; old UI against new UI: the old dump's leaf). A quad's
drawn mesh bounds are compared with the engine's drawn rect (rect_drawn_dp,
rect_shadow_dp for its shadow copy), never with rect_dp; its texture hash and
UVs must equal the engine's and its colour bytes the engine's rgba (shadow:
0, 0, 0, a >> 1), with the vertex colour the premultiplied bytes. A text
line's anchor and RmlUi baseline must be within --tol of the engine's
anchor_dp and baseline_dp for that line, and the baseline inside the engine
box; its width is listed as "text width (font)". Old against new, colour is
compared by rgb and a changed alpha is listed as a pulse. A model's mesh_dp
must lie inside its rect_drawn_dp, and engine-kept leaves keep their old box,
alpha and colour. Two dumps that both have rml_hud are compared record by
record: boxes, anchors and baselines within --tol, colour bytes equal.

--otol is the RmlUi opacity tolerance between two dumps. Win32 runs the x87
unit at 24-bit precision (RedMatchDirect3D9FpuPrecision), and RmlUi adds the
start delay to the clock on the x87 unit (Element::StartAnimation and
StartTransition), so Win32 animation start times are rounded to float while
Win64 keeps double. An animated opacity can then differ by half a float ulp
of the run time times the keyframe slope, under 1e-4 for runs below 1024 s.

The report goes to stdout. A compare always exits 0."""

FRAME_EPS = 0.01
NEAR_DP = 8.0
MATCH_CAP = 4 * NEAR_DP
RECT_KEYS = ("rect_px", "rect_dp", "rect_px_xf", "rect_dp_xf")


def drop_null_rects(screen):
    count = 0
    items = list(screen.get("engine", []))
    for doc in screen.get("rml", []):
        items.extend(doc.get("elements", []))
    for e in items:
        for key in RECT_KEYS:
            if key in e and (e[key] is None or None in e[key]):
                del e[key]
                count += 1
    screen["null_rects"] = count
    return screen


def load_dir(path):
    with open(os.path.join(path, "index.json"), encoding="utf-8") as f:
        index = json.load(f)
    screens = {}
    for item in index.get("screens", []):
        name = item.get("file")
        full = os.path.join(path, name) if name else None
        if full and os.path.exists(full):
            with open(full, encoding="utf-8") as f:
                screens[name[:-5]] = drop_null_rects(json.load(f))
    return {"index": index, "screens": screens}


def fmt_rect(r):
    return "[" + " ".join("%.3f" % v for v in r) + "]"


def edge_deltas(a, b):
    return [round(b[i] - a[i], 3) for i in range(4)]


def worst(d):
    return max(abs(v) for v in d)


def centre(r):
    return ((r[0] + r[2]) / 2.0, (r[1] + r[3]) / 2.0)


def dist(a, b):
    return math.hypot(a[0] - b[0], a[1] - b[1])


def rml_frame(screen):
    f = screen.get("rml_frame") or {}
    if not f.get("available") or not f.get("rect") or not f.get("dp_ratio"):
        return None
    return f["rect"][0], f["rect"][1], f["dp_ratio"]


def box(el):
    return el.get("rect_dp_xf") or el.get("rect_dp")


def frame_check(screen, side, out, flag):
    k = (screen.get("engine_frame") or {}).get("dp_per_px")
    for e in screen.get("engine", []):
        if k and e.get("rect_px") and e.get("rect_dp"):
            want = [v * k for v in e["rect_px"]]
            if worst(edge_deltas(want, e["rect_dp"])) > FRAME_EPS:
                flag("frame %s engine %s rect_dp %s, rect_px * dp_per_px is %s" % (
                    side, e["path"], fmt_rect(e["rect_dp"]), fmt_rect(want)))
    rf = rml_frame(screen)
    if not rf:
        return
    ox, oy, ratio = rf
    for doc in screen.get("rml", []):
        for el in doc.get("elements", []):
            for px_key, dp_key in (("rect_px", "rect_dp"), ("rect_px_xf", "rect_dp_xf")):
                px = el.get(px_key)
                if not px or dp_key not in el:
                    continue
                want = [(px[0] - ox) / ratio, (px[1] - oy) / ratio, (px[2] - ox) / ratio, (px[3] - oy) / ratio]
                if worst(edge_deltas(want, el[dp_key])) > FRAME_EPS:
                    flag("frame %s rml %s#%d %s %s, from %s is %s" % (
                        side, doc.get("model"), el["index"], dp_key, fmt_rect(el[dp_key]), px_key, fmt_rect(want)))


def match_engine(old, new):
    new_lua = {}
    new_path = {}
    for e in new.get("engine", []):
        new_path[e["path"]] = e
        if e.get("lua"):
            new_lua.setdefault(e["lua"][0], e)
    pairs = []
    unmatched_old = []
    used = set()
    for e in old.get("engine", []):
        n = None
        via = None
        if e.get("lua") and e["lua"][0] in new_lua:
            n, via = new_lua[e["lua"][0]], "lua"
        elif e["path"] in new_path:
            n, via = new_path[e["path"]], "path"
        if n is None or n["path"] in used:
            unmatched_old.append(e)
            continue
        used.add(n["path"])
        pairs.append((e, n, via))
    unmatched_new = [e for e in new.get("engine", []) if e["path"] not in used]
    return pairs, unmatched_old, unmatched_new


def label(e):
    return "%s (%s)" % (e["path"], e["lua"][0]) if e.get("lua") else e["path"]


def text_of(el):
    return (el.get("text") or "").strip()


def is_text_el(e):
    return e.get("type") in ("text", "flashy_text") and e.get("text") is not None


def pick_nearest(cands, point):
    return min(cands, key=lambda e: dist(centre(e["rect_dp"]), point), default=None)


def xf_point(m, x, y):
    w = m[12] * x + m[13] * y + m[15]
    return (m[0] * x + m[1] * y + m[3]) / w, (m[4] * x + m[5] * y + m[7]) / w


def rml_text_geometry(el, frame):
    ox, oy, ratio = frame
    lines = el.get("lines") or [{"pos": [0.0, 0.0], "width": 0}]
    x0 = min(ln["pos"][0] for ln in lines)
    x1 = max(ln["pos"][0] + ln.get("width", 0) for ln in lines)
    y = lines[0]["pos"][1]
    m = el.get("transform")
    if m and el.get("rect_px"):
        cx = el["rect_px"][0] - ox
        cy = el["rect_px"][1] - oy
        p0 = xf_point(m, cx + x0, cy + y)
        p1 = xf_point(m, cx + x1, cy + y)
        return p0[0] / ratio, p0[1] / ratio, (p1[0] - p0[0]) / ratio
    left = el["rect_dp"][0] + x0 / ratio
    baseline = el["rect_dp"][1] + y / ratio
    return left, baseline, (x1 - x0) / ratio


def text_anchor(el, e, frame):
    left, baseline, width = rml_text_geometry(el, frame)
    r = e["rect_dp"]
    align = (e.get("align") or [0, 0])[0]
    if align == 2:
        anchor, d = "centre", (left + width / 2.0) - (r[0] + r[2]) / 2.0
    elif align == 1:
        anchor, d = "right", (left + width) - r[2]
    else:
        anchor, d = "left", left - r[0]
    return anchor, d, left, baseline, width


def text_score(el, e, frame):
    _, d, _, baseline, _ = text_anchor(el, e, frame)
    r = e["rect_dp"]
    dy = 0.0 if r[1] <= baseline <= r[3] else min(abs(baseline - r[1]), abs(baseline - r[3]))
    return math.hypot(d, dy)


def compare_text(el, e, frame, tol, out, flag, where):
    anchor, d, left, baseline, width = text_anchor(el, e, frame)
    r = e["rect_dp"]
    d = round(d, 3)
    wd = round(width - (r[2] - r[0]), 3)
    line = "  %s text %r -> %s: %s %+.3f, baseline-top %.3f, text width (font) %+.3f" % (
        where, text_of(el), label(e), anchor, d, baseline - r[1], wd)
    out.append(line)
    if abs(d) > tol:
        flag("%s text %r anchor %s off by %+.3f dp" % (where, text_of(el), anchor, d))
    if not (r[1] - tol <= baseline <= r[3] + tol):
        flag("%s text %r baseline %.3f outside engine box %.3f-%.3f" % (where, text_of(el), baseline, r[1], r[3]))
    return wd != 0


def held_stage(doc, old_engine):
    held = set(doc.get("held", []))
    roots = [p[:-4] for p in held if p.endswith("root")]
    return [e for e in old_engine if e["path"] in held or any(e["path"].startswith(r) for r in roots)]


def rml_to_engine(new, old, new2old, tol, out, flag, stats):
    frame = rml_frame(new) or (0.0, 0.0, 1.0)
    old_engine = [e for e in old.get("engine", []) if "rect_dp" in e]
    for doc in new.get("rml", []):
        stages = []
        if doc.get("held"):
            stages.append(("held:", held_stage(doc, old_engine)))
        stages.append(("", [e for e in old_engine if e.get("vis") and e.get("alpha", 0) > 0]))
        els = []
        for el in doc.get("elements", []):
            r = box(el)
            if not el.get("visible") or r is None:
                continue
            is_text = el.get("tag") == "#text"
            if is_text and not text_of(el):
                continue
            if not is_text and (r[2] - r[0] <= 0 or r[3] - r[1] <= 0):
                continue
            els.append(el)
        match = {}
        had = set()
        used = set()
        for el in els:
            if el.get("mirror"):
                e = new2old.get(el["mirror"]["engine"])
                if e is not None:
                    match[el["index"]] = (e, "mirror")
        for pre, cands in stages:
            pairs = []
            for el in els:
                if el["index"] in match:
                    continue
                if el.get("tag") == "#text":
                    for c in cands:
                        if is_text_el(c) and c["text"].strip() == text_of(el):
                            pairs.append((text_score(el, c, frame), el["index"], c["path"], el, c, "text"))
                elif el.get("image"):
                    hashes = {s.get("hash") for s in el["image"].get("sources", [])}
                    for c in cands:
                        if c.get("texture") in hashes or (c.get("border") or {}).get("texture") in hashes:
                            pairs.append((dist(centre(c["rect_dp"]), centre(box(el))), el["index"], c["path"], el, c, "texture"))
            pairs.sort(key=lambda p: p[:3])
            for score, i, path, el, c, kind in pairs:
                had.add(i)
                if i in match or path in used or score > MATCH_CAP:
                    continue
                match[i] = (c, pre + kind)
                used.add(path)
            for el in els:
                i = el["index"]
                if i in match or el.get("tag") == "#text":
                    continue
                r = box(el)
                near = [c for c in cands if not is_text_el(c) and worst(edge_deltas(c["rect_dp"], r)) <= NEAR_DP]
                e = pick_nearest(near, centre(r))
                if e is not None:
                    match[i] = (e, pre + "nearest")
        for el in els:
            is_text = el.get("tag") == "#text"
            r = box(el)
            where = "%s#%d" % (doc.get("model"), el["index"])
            if el["index"] not in match:
                kind = "ambiguous" if el["index"] in had else "unmatched"
                stats[kind] += 1
                out.append("  %s rml %s %s id=%s %s %s" % (
                    kind, where, el.get("tag"), el.get("id"), fmt_rect(r), repr(text_of(el)) if is_text else ""))
                continue
            e, via = match[el["index"]]
            stats[via.split(":")[-1]] = stats.get(via.split(":")[-1], 0) + 1
            if "rect_dp" not in e:
                stats["no engine box"] = stats.get("no engine box", 0) + 1
                out.append("  %s %s id=%s via %s -> %s %s: no engine box" % (
                    where, el.get("tag"), el.get("id"), via, label(e), e.get("type")))
                continue
            if is_text:
                if compare_text(el, e, frame, tol, out, flag, where + " via " + via):
                    stats["font"] += 1
            else:
                drawn = bool(el.get("image")) and e.get("rect_drawn_dp") is not None
                d = edge_deltas(e["rect_drawn_dp"] if drawn else e["rect_dp"], r)
                out.append("  %s %s id=%s via %s -> %s%s: %s" % (
                    where, el.get("tag"), el.get("id"), via, label(e), " drawn" if drawn else "",
                    " ".join("%+.3f" % v for v in d)))
                if worst(d) > tol:
                    flag("%s id=%s via %s box off by %s" % (where, el.get("id"), via, " ".join("%+.3f" % v for v in d)))
            alpha = e.get("alpha", 255) / 255.0
            if alpha < 1.0 or el.get("opacity", 1.0) < 1.0:
                out.append("  %s alpha (pulse) engine %.3f rml opacity %.6f" % (where, alpha, el.get("opacity", 1.0)))


def rml_to_rml(old, new, tol, otol, out, flag, stats):
    old_docs = {(d.get("model"), d.get("table"), d.get("popup")): d for d in old.get("rml", [])}
    for doc in new.get("rml", []):
        key = (doc.get("model"), doc.get("table"), doc.get("popup"))
        od = old_docs.pop(key, None)
        if od is None:
            out.append("  rml document %s only in new" % (key,))
            continue
        olds = od.get("elements", [])
        for el in doc.get("elements", []):
            i = el["index"]
            o = olds[i] if i < len(olds) else None
            where = "%s#%d" % (doc.get("model"), i)
            if o is None or (o.get("tag"), o.get("id"), o.get("class")) != (el.get("tag"), el.get("id"), el.get("class")):
                stats["unmatched"] += 1
                out.append("  unmatched rml %s %s id=%s" % (where, el.get("tag"), el.get("id")))
                continue
            stats["index"] += 1
            for key_dp in ("rect_dp", "rect_dp_xf"):
                if (key_dp in o) != (key_dp in el):
                    flag("%s %s present %s -> %s" % (where, key_dp, key_dp in o, key_dp in el))
                    continue
                if key_dp in o:
                    d = edge_deltas(o[key_dp], el[key_dp])
                    if worst(d) > tol:
                        flag("%s rml %s off by %s" % (where, "box" if key_dp == "rect_dp" else "transformed box",
                                                      " ".join("%+.3f" % v for v in d)))
            if o.get("visible") != el.get("visible"):
                flag("%s visible %s -> %s" % (where, o.get("visible"), el.get("visible")))
            if o.get("text") != el.get("text"):
                flag("%s text %r -> %r" % (where, o.get("text"), el.get("text")))
            od_ = abs(o.get("opacity", 1.0) - el.get("opacity", 1.0))
            if od_ > otol:
                flag("%s opacity %.6f -> %.6f" % (where, o.get("opacity", 1.0), el.get("opacity", 1.0)))
            elif od_ > 0:
                stats["opacity_within"] += 1
                stats["opacity_max"] = max(stats["opacity_max"], od_)
                out.append("  %s opacity %.6f -> %.6f (within --otol)" % (where, o.get("opacity", 1.0), el.get("opacity", 1.0)))
    for key in old_docs:
        out.append("  rml document %s only in old" % (key,))


HUD_EPS = 1e-3
UV_EPS = 1e-5
LEAF_TYPES = ("bitmap", "border", "text", "flashy_text", "model", "masked_bitmap")


def hud_of(screen):
    h = screen.get("rml_hud") or {}
    return h if h.get("available") else None


def premultiply(rgba, additive):
    a = rgba[3]
    return [(c * a + 127) // 255 for c in rgba[:3]] + [0 if additive else a]


def engine_texture(e):
    return e.get("texture") or (e.get("border") or {}).get("texture")


def engine_uv(e):
    return e.get("uv") or (e.get("border") or {}).get("uv")


def hud_frame_check(screen, side, flag):
    h = hud_of(screen)
    if not h:
        return
    k = h.get("dp_per_px")
    ox, oy = (h.get("rect") or [0, 0])[:2]
    for i, r in enumerate(h.get("elements", [])):
        px, dp = r.get("rect_px"), r.get("rect_dp")
        if k and px and dp:
            want = [(px[0] - ox) * k, (px[1] - oy) * k, (px[2] - ox) * k, (px[3] - oy) * k]
            if worst(edge_deltas(want, dp)) > FRAME_EPS:
                flag("frame %s rml_hud #%d %s rect_dp %s, (rect_px - origin) * dp_per_px is %s" % (
                    side, i, r.get("engine"), fmt_rect(dp), fmt_rect(want)))


def hud_where(i, r):
    return "hud#%d %s %s%s%s" % (i, r.get("part"), r.get("engine"), " shadow" if r.get("shadow") else "",
                                 " line %d" % r["line"] if r.get("part") == "text" else "")


def hud_colour(r, e, held, where, out, flag):
    want = list(e.get("rgba") or [])
    if len(want) != 4:
        out.append("  %s no engine rgba" % where)
        return
    if r.get("shadow"):
        want = [0, 0, 0, want[3] >> 1]
    got = list(r.get("rgba") or [])
    if held:
        if got != want:
            flag("%s rgba %s, engine %s" % (where, got, want))
    elif got[:3] != want[:3]:
        flag("%s rgb %s, old engine %s" % (where, got[:3], want[:3]))
    elif got[3] != want[3]:
        out.append("  %s alpha (pulse) %d, old engine %d" % (where, got[3], want[3]))
    if r.get("part") != "text" and r.get("vertex_rgba") is not None:
        vwant = premultiply(got, r.get("additive"))
        if list(r["vertex_rgba"]) != vwant:
            flag("%s vertex_rgba %s, premultiplied rgba is %s" % (where, list(r["vertex_rgba"]), vwant))


def hud_quad(r, e, ref_eng, tol, where, out, flag):
    key = "rect_shadow_dp" if r.get("shadow") else "rect_drawn_dp"
    ref = ref_eng.get(key) if ref_eng is not None else None
    if ref is None:
        ref = e.get(key)
    if r.get("rect_dp") is None:
        out.append("  %s hidden (texture not loaded)" % where)
        return
    if ref is None:
        flag("%s no engine %s" % (where, key))
        return
    d = edge_deltas(ref, r["rect_dp"])
    out.append("  %s -> %s: %s" % (where, key, " ".join("%+.3f" % v for v in d)))
    if worst(d) > tol:
        flag("%s box off the engine %s by %s" % (where, key, " ".join("%+.3f" % v for v in d)))
    tex = engine_texture(e)
    if tex is not None and r.get("texture") != tex:
        flag("%s texture %s, engine %s" % (where, r.get("texture"), tex))
    uv = engine_uv(e)
    if uv is not None and r.get("uv") is not None and worst(edge_deltas(uv, r["uv"])) > UV_EPS:
        flag("%s uv %s, engine %s" % (where, fmt_rect(r["uv"]), fmt_rect(uv)))


def hud_text(r, e, tol, where, out, flag):
    line = r.get("line", 0)
    pre = "shadow_" if r.get("shadow") else ""
    anchors, bases = e.get(pre + "anchor_dp") or [], e.get(pre + "baseline_dp") or []
    if r.get("anchor_dp") is None or line >= len(anchors) or line >= len(bases):
        flag("%s no laid-out line or no engine %sbaseline_dp for it" % (where, pre))
        return
    da = round(r["anchor_dp"] - anchors[line], 3)
    db = round(r["baseline_dp"] - bases[line], 3)
    dd = round((r.get("baseline_drawn_dp") or r["baseline_dp"]) - bases[line], 3)
    box = e.get("rect_dp")
    wd = round((r["x_dp"][1] - r["x_dp"][0]) - (box[2] - box[0]), 3) if box and r.get("x_dp") else 0.0
    out.append("  %s %r %s: anchor %+.3f, baseline %+.3f, drawn baseline %+.3f, text width (font) %+.3f" % (
        where, r.get("text"), r.get("font"), da, db, dd, wd))
    if abs(da) > tol:
        flag("%s %r anchor off by %+.3f dp" % (where, r.get("text"), da))
    if abs(db) > tol:
        flag("%s %r baseline off the engine baseline by %+.3f dp" % (where, r.get("text"), db))
    if not pre and box and not (box[1] - tol <= r["baseline_dp"] <= box[3] + tol):
        flag("%s %r baseline %.3f outside engine box %.3f-%.3f" % (where, r.get("text"), r["baseline_dp"],
                                                                    box[1], box[3]))
    lines = (e.get("lines") or "").split("\n")
    want = lines[line].strip() if line < len(lines) else None
    if want is not None and "{" not in want and (r.get("text") or "").strip() != want:
        flag("%s text %r, engine line %r" % (where, r.get("text"), want))
    return wd != 0


def hud_models(screen, side, out, flag, stats):
    for e in screen.get("engine", []):
        if e.get("type") != "model" or not e.get("vis") or not e.get("alpha"):
            continue
        box, mesh = e.get("rect_drawn_dp"), e.get("mesh_dp")
        if box is None or mesh is None:
            stats["mesh_missing"] += 1
            out.append("  %s model %s no mesh box (points %s, boned %s, unread %s)" % (
                side, e["path"], e.get("mesh_points"), e.get("mesh_boned"), e.get("mesh_unread")))
            continue
        stats["models"] += 1
        if (mesh[0] < box[0] - HUD_EPS or mesh[1] < box[1] - HUD_EPS or
                mesh[2] > box[2] + HUD_EPS or mesh[3] > box[3] + HUD_EPS):
            flag("%s model %s mesh %s outside rect_drawn %s" % (side, e["path"], fmt_rect(mesh), fmt_rect(box)))


def hud_groups(h):
    return {"/".join((r.get("engine") or "").split("/")[:2]) for r in h.get("elements", []) if r.get("engine")}


def hud_compare(old, new, held, tol, out, flag):
    stats = {"quad": 0, "text": 0, "shadow": 0, "icon": 0, "kept": 0, "font": 0, "models": 0, "mesh_missing": 0,
             "unmatched": 0}
    oh, nh = hud_of(old), hud_of(new)
    if not nh and not (old.get("rml_hud") or new.get("rml_hud")):
        return
    out.append("  hud:")
    hud_frame_check(old, "old", flag)
    if not held:
        hud_frame_check(new, "new", flag)
    hud_models(new, "new", out, flag, stats)
    if not held:
        hud_models(old, "old", out, flag, stats)
    if not nh:
        out.append("  hud: no RmlUi HUD in new")
    elif oh and not held:
        hud_rml_to_rml(oh, nh, tol, out, flag, stats)
    else:
        new_eng = {e["path"]: e for e in new.get("engine", [])}
        old_eng = {e["path"]: e for e in old.get("engine", [])}
        for i, r in enumerate(nh.get("elements", [])):
            where = hud_where(i, r)
            part = r.get("part")
            stats[part] = stats.get(part, 0) + 1
            if r.get("shadow"):
                stats["shadow"] += 1
            e = old_eng.get(r.get("engine"))
            if e is None:
                stats["unmatched"] += 1
                flag("%s no engine leaf %s in %s" % (where, r.get("engine"), "the dump" if held else "old"))
                continue
            if part == "icon":
                out.append("  %s %s" % (where, fmt_rect(r["rect_dp"]) if r.get("rect_dp") else "hidden"))
                continue
            hud_colour(r, e, held, where, out, flag)
            if part == "text":
                if hud_text(r, e, tol, where, out, flag):
                    stats["font"] += 1
            else:
                ref = e if "rect_drawn_dp" in e or held else new_eng.get(r.get("engine"))
                if ref is not e:
                    out.append("  %s old has no rect_drawn_dp, using the new engine's" % where)
                hud_quad(r, e, ref, tol, where, out, flag)
        groups = hud_groups(nh)
        mirrored = {r.get("engine") for r in nh.get("elements", [])}
        for e in new.get("engine", []):
            if (e.get("type") not in LEAF_TYPES or not e.get("vis") or not e.get("alpha") or
                    e["path"] in mirrored or "/".join(e["path"].split("/")[:2]) not in groups):
                continue
            stats["kept"] += 1
            if held:
                continue
            o = old_eng.get(e["path"])
            if o is None:
                continue
            for key in ("alpha", "rgba"):
                if o.get(key) != e.get(key):
                    flag("engine-kept %s %s %s -> %s" % (e["path"], key, o.get(key), e.get(key)))
            for key in ("rect_dp", "rect_drawn_dp"):
                if o.get(key) and e.get(key) and worst(edge_deltas(o[key], e[key])) > tol:
                    flag("engine-kept %s %s %s -> %s" % (e["path"], key, fmt_rect(o[key]), fmt_rect(e[key])))
    out.append("  hud totals: quads %d, texts %d, shadows %d, icons %d, engine-kept %d, models checked %d, "
               "models without mesh %d, text width (font) %d, unmatched %d" % (
                   stats["quad"], stats["text"], stats["shadow"], stats["icon"], stats["kept"], stats["models"],
                   stats["mesh_missing"], stats["font"], stats["unmatched"]))


def hud_key_list(h):
    seen = {}
    keys = []
    for r in h.get("elements", []):
        k = (r.get("engine"), r.get("part"), bool(r.get("shadow")), r.get("line"))
        seen[k] = seen.get(k, 0) + 1
        keys.append((k + (seen[k],), r))
    return keys


def hud_rml_to_rml(oh, nh, tol, out, flag, stats):
    olds = dict(hud_key_list(oh))
    for k, r in hud_key_list(nh):
        part = r.get("part")
        stats[part] = stats.get(part, 0) + 1
        if r.get("shadow"):
            stats["shadow"] += 1
        where = "hud %s %s%s%s" % (part, k[0], " shadow" if k[2] else "", " line %d" % k[3] if k[3] is not None else "")
        o = olds.pop(k, None)
        if o is None:
            stats["unmatched"] += 1
            flag("%s only in new" % where)
            continue
        if (o.get("rect_dp") is None) != (r.get("rect_dp") is None):
            flag("%s rect present %s -> %s" % (where, o.get("rect_dp") is not None, r.get("rect_dp") is not None))
        elif r.get("rect_dp") is not None:
            d = edge_deltas(o["rect_dp"], r["rect_dp"])
            if worst(d) > tol:
                flag("%s box off by %s" % (where, " ".join("%+.3f" % v for v in d)))
        for key in ("anchor_dp", "baseline_dp"):
            if o.get(key) is not None and r.get(key) is not None and abs(r[key] - o[key]) > tol:
                flag("%s %s %.3f -> %.3f" % (where, key, o[key], r[key]))
        for key in ("rgba", "vertex_rgba", "texture", "text", "font_px"):
            if o.get(key) != r.get(key):
                flag("%s %s %s -> %s" % (where, key, o.get(key), r.get(key)))
    for k in olds:
        stats["unmatched"] += 1
        flag("hud %s %s line %s only in old" % (k[1], k[0], k[3]))


def side_by_side(old, new, out):
    def flat(prefix, v, acc):
        if isinstance(v, dict):
            for k in sorted(v):
                flat(prefix + "." + k if prefix else k, v[k], acc)
        else:
            acc[prefix] = v
        return acc
    keys = ["status", "current", "resolution", "engine_frame", "rml_frame", "rml_error", "screen_info", "hudscale",
            "hudwidth", "anim", "truncated"]
    a = flat("", {k: old.get(k) for k in keys}, {})
    b = flat("", {k: new.get(k) for k in keys}, {})
    for k in sorted(set(a) | set(b)):
        va, vb = json.dumps(a.get(k)), json.dumps(b.get(k))
        out.append("  %s %s: %s | %s" % ("*" if va != vb else " ", k, va, vb))


def compare_dumps(old, new, tol=0.5, otol=1e-4, held=False, only=None):
    out = []
    flags = []
    oi, ni = old["index"], new["index"]
    out.append("uidiff tol %.3f dp, otol %g%s" % (tol, otol, ", held mode" if held else ""))
    for k in ("platform", "build", "resolution", "state", "mission", "uistate", "window", "base", "truncated"):
        out.append("  %s: %s | %s" % (k, json.dumps(oi.get(k)), json.dumps(ni.get(k))))
    for side, idx in (("old", oi), ("new", ni)):
        for item in idx.get("screens", []):
            if item.get("status") != "ok":
                out.append("  %s status %s: %s%s" % (side, item.get("screen"), item.get("status"),
                                                     " (%s)" % item["reason"] if item.get("reason") else ""))
    names = sorted(set(old["screens"]) | set(new["screens"]))
    if only:
        names = [n for n in names if n == only or n.split(".")[0].split("@")[0] == only]
    for name in names:
        if name not in old["screens"] or name not in new["screens"]:
            out.append("")
            out.append("screen %s missing in %s" % (name, "old" if name not in old["screens"] else "new"))
            continue
        o, n = old["screens"][name], new["screens"][name]
        out.append("")
        out.append("screen %s" % name)
        side_by_side(o, n, out)
        local = []

        def flag(msg, local=local):
            local.append(msg)
            flags.append((name, msg))
            out.append("  FLAG " + msg)
        frame_check(o, "old", out, flag)
        if not held:
            frame_check(n, "new", out, flag)
        stats = {"unmatched": 0, "ambiguous": 0, "font": 0, "index": 0, "opacity_within": 0, "opacity_max": 0.0}
        if held:
            new2old = {e["path"]: e for e in n.get("engine", [])}
            rml_to_engine(n, n, new2old, tol, out, flag, stats)
            eng = "engine: same dump"
        else:
            pairs, uo, un = match_engine(o, n)
            new2old = {b["path"]: a for a, b, _ in pairs}
            boxes = 0
            vis = 0
            for a, b, via in pairs:
                if a.get("vis") != b.get("vis"):
                    vis += 1
                if "rect_dp" in a and "rect_dp" in b:
                    boxes += 1
                    d = edge_deltas(a["rect_dp"], b["rect_dp"])
                    if worst(d) > tol:
                        flag("engine %s via %s box %s -> %s" % (label(b), via, fmt_rect(a["rect_dp"]), fmt_rect(b["rect_dp"])))
            for e in uo:
                out.append("  unmatched engine old %s" % label(e))
            for e in un:
                out.append("  unmatched engine new %s" % label(e))
            eng = "engine: %d pairs, %d boxes, %d visibility changes, %d unmatched old, %d unmatched new" % (
                len(pairs), boxes, vis, len(uo), len(un))
            if o.get("rml") and n.get("rml"):
                rml_to_rml(o, n, tol, otol, out, flag, stats)
            else:
                rml_to_engine(n, o, new2old, tol, out, flag, stats)
        hud_compare(o, n, held, tol, out, flag)
        methods = ", ".join("%s %d" % (k, v) for k, v in sorted(stats.items())
                            if v and k not in ("unmatched", "ambiguous", "font", "opacity_max", "opacity_within"))
        out.append("totals %s: %d flagged; %s; rml %s, unmatched %d, ambiguous %d, text width (font) %d, opacity within --otol %d (max %.6f), null rects %s | %s" % (
            name, len(local), eng, methods or "none", stats["unmatched"], stats["ambiguous"], stats["font"],
            stats["opacity_within"], stats["opacity_max"], o.get("null_rects", 0), n.get("null_rects", 0)))
    out.append("")
    out.append("flagged %d" % len(flags))
    return out, flags


def fixture():
    def eng(path, rect, lua=None, text=None, align=None, alpha=255, kind="bitmap", texture=None, dp=None,
            drawn=None):
        e = {"path": path, "lua": lua or [], "type": kind, "vis": True, "alpha": alpha,
             "rect_px": list(rect), "rect_dp": list(dp or rect)}
        if drawn is not None:
            e["rect_drawn_px"] = list(drawn)
            e["rect_drawn_dp"] = list(drawn)
        if text is not None:
            e.update(type="flashy_text", text=text, align=align or [0, 0])
        if texture is not None:
            e["texture"] = texture
        return e

    def rml(index, rect, mirror=None, tag="div", text=None, ox=0.0, oy=0.0, ratio=1.0, width=60, image=None,
            xf=None, transform=None, opacity=1.0):
        el = {"index": index, "tag": tag, "id": None, "class": [], "visible": True, "opacity": opacity,
              "rect_dp": list(rect),
              "rect_px": [rect[0] * ratio + ox, rect[1] * ratio + oy, rect[2] * ratio + ox, rect[3] * ratio + oy]}
        if mirror:
            el["mirror"] = {"via": "id", "engine": mirror, "lua": "x"}
        if text is not None:
            el.update(text=text, lines=[{"text": text, "pos": [0.0, 0.0], "width": width}])
        if image is not None:
            el["image"] = {"decorator": "image(x)", "sources": [{"token": "x", "lvl": "x", "hash": image, "uv": None}]}
        if xf is not None:
            el["rect_dp_xf"] = list(xf)
            el["rect_px_xf"] = [xf[0] * ratio + ox, xf[1] * ratio + oy, xf[2] * ratio + ox, xf[3] * ratio + oy]
        if transform is not None:
            el["transform"] = list(transform)
        return el

    def screen(engine, docs, frame=None, dpp=1.0, held=None):
        return {"status": "ok", "engine_frame": {"dp_per_px": dpp}, "engine": engine,
                "rml_frame": frame or {"available": bool(docs), "rect": [0, 0, 1920, 1080], "dp_ratio": 1.0},
                "rml": [{"model": "m", "table": "t", "popup": False, "held": held or [], "elements": docs}] if docs else []}

    scale2x = [2, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1]
    two_back = [eng("full/1/0", (100, 10, 150, 30), ["t.f1"], "Back"), eng("full/1/1", (100, 200, 150, 220), ["t.f2"], "Back")]
    two_art = [eng("full/1/0", (10, 10, 50, 30), ["t.g1"], texture="#0000abcd"),
               eng("full/1/1", (300, 10, 340, 30), ["t.g2"], texture="#0000abcd")]
    held_eng = [eng("full/2/0", (10, 10, 60, 30), ["t.h1"], "Hi"), eng("full/1/0", (12, 10, 62, 30), ["t.h2"], "Hi")]
    old = {"exact": screen([eng("full/1/0", (10, 10, 50, 30), ["t.a"])], []),
           "offset": screen([eng("full/1/0", (10, 10, 50, 30), ["t.b"])], []),
           "text": screen([eng("full/1/0", (100, 10, 150, 30), ["t.c"], "Hello")], []),
           "unmatched": screen([eng("full/1/0", (10, 10, 50, 30), ["t.d"])], []),
           "letterbox": screen([eng("full/1/0", (400, 199, 414, 213), ["t.e"])], []),
           "repeat": screen(two_back, []),
           "texture": screen(two_art, []),
           "held": screen(held_eng, []),
           "frame": screen([eng("full/1/0", (10, 10, 50, 30), ["t.i"], dp=(10, 10, 50, 31))], []),
           "xfbox": screen([eng("full/1/0", (10, 10, 50, 30), ["t.j"])], []),
           "xftext": screen([eng("full/1/0", (100, 10, 160, 30), ["t.k"], "Scaled", [2, 0])], [])}
    lb = {"available": True, "rect": [560, 0, 1440, 1080], "dp_ratio": 1.8}
    new = {"exact": screen([eng("full/1/0", (10, 10, 50, 30), ["t.a"])], [rml(0, (10, 10, 50, 30), "full/1/0")]),
           "offset": screen([eng("full/1/0", (10, 10, 50, 30), ["t.b"])], [rml(0, (11, 10, 51, 30), "full/1/0")]),
           "text": screen([eng("full/1/0", (100, 10, 150, 30), ["t.c"], "Hello")],
                          [rml(0, (100, 26, 100, 26), tag="#text", text="Hello")]),
           "unmatched": screen([eng("full/1/0", (10, 10, 50, 30), ["t.d"])], [rml(0, (500, 500, 520, 520))]),
           "letterbox": screen([eng("full/1/0", (400, 199, 414, 213), ["t.e"])],
                               [rml(0, (400, 199, 414, 213), "full/1/0", ox=560, ratio=1.8)], lb),
           "repeat": screen(two_back, [rml(0, (100, 26, 100, 26), tag="#text", text="Back", width=50),
                                       rml(1, (100, 60, 100, 60), tag="#text", text="Back", width=50)]),
           "texture": screen(two_art, [rml(0, (300, 10, 340, 30), image="#0000abcd")]),
           "held": screen(held_eng, [rml(0, (10, 26, 10, 26), tag="#text", text="Hi", width=50)], held=["full/2/0"]),
           "frame": screen([eng("full/1/0", (10, 10, 50, 30), ["t.i"], dp=(10, 10, 50, 31))], []),
           "xfbox": screen([eng("full/1/0", (10, 10, 50, 30), ["t.j"])],
                           [rml(0, (0, 0, 20, 10), "full/1/0", xf=(10, 10, 50, 30))]),
           "xftext": screen([eng("full/1/0", (100, 10, 160, 30), ["t.k"], "Scaled", [2, 0])],
                            [rml(0, (50, 26, 50, 26), tag="#text", text="Scaled", width=30, transform=scale2x)])}

    def dump(screens):
        return {"index": {"screens": [{"screen": k, "file": k + ".json", "status": "ok"} for k in screens]},
                "screens": screens}

    rr_old = {"rr": screen([], [rml(0, (10, 10, 50, 30), opacity=0.70001), rml(1, (60, 10, 90, 30)),
                                rml(2, (0, 0, 10, 10), xf=(5, 5, 25, 25))])}
    rr_new = {"rr": screen([], [rml(0, (10, 10, 50, 30), opacity=0.7), rml(1, (61, 10, 91, 30)),
                                rml(2, (0, 0, 10, 10), xf=(5, 5, 27, 25))])}
    drawn = (11.125, 11.125, 51.125, 31.125)
    img_eng = [eng("full/1/0", (10, 10, 50, 30), ["t.m"], texture="#0000abce", drawn=drawn)]
    img = {"img_drawn": screen(img_eng, [rml(0, drawn, image="#0000abce")], held=["full/1/0"]),
           "img_getrect": screen(img_eng, [rml(0, (10, 10, 50, 30), image="#0000abce")], held=["full/1/0"])}
    return dump(old), dump(new), dump(rr_old), dump(rr_new), dump(img)


def hud_fixture():
    def bitmap(path, rect, drawn, shadow=None, k=1.0, rgba=(200, 100, 50, 255)):
        e = {"path": path, "lua": [], "type": "bitmap", "vis": True, "alpha": rgba[3], "rgba": list(rgba),
             "rect_px": [v / k for v in rect], "rect_dp": list(rect), "rect_drawn_px": [v / k for v in drawn],
             "rect_drawn_dp": list(drawn), "texture": "#00000001", "uv": [0.0, 0.0, 1.0, 1.0], "mirrored": True}
        if shadow:
            e["rect_shadow_px"] = [v / k for v in shadow]
            e["rect_shadow_dp"] = list(shadow)
        return e

    def quad(path, rect, rgba=(200, 100, 50, 255), shadow=False, k=1.0):
        return {"engine": path, "context": "hud", "kind": "bitmap", "part": "quad", "shadow": shadow,
                "rgba": list(rgba), "vertex_rgba": premultiply(list(rgba), False),
                "rect_px": [v / k for v in rect], "rect_dp": list(rect), "additive": False, "texture": "#00000001",
                "uv": [0.0, 0.0, 1.0, 1.0]}

    def text(path, box, anchor, base, text_="150"):
        return {"path": path, "lua": [], "type": "text", "vis": True, "alpha": 255, "rgba": [255, 255, 255, 255],
                "rect_px": list(box), "rect_dp": list(box), "text": text_, "lines": text_, "align": [0, 0],
                "anchor_dp": [anchor], "baseline_dp": [base], "mirrored": True}

    def line(path, x0, x1, base, text_="150"):
        return {"engine": path, "context": "hudfull", "kind": "text", "part": "text", "shadow": False,
                "rgba": [255, 255, 255, 255], "line": 0, "font": "hf-large", "font_px": 25.0, "text": text_,
                "rect_px": [x0, base - 20.0, x1, base + 5.0], "rect_dp": [x0, base - 20.0, x1, base + 5.0],
                "x_dp": [x0, x1], "anchor_dp": x0, "baseline_dp": base, "baseline_drawn_dp": base}

    def model(path, drawn, mesh):
        return {"path": path, "lua": [], "type": "model", "vis": True, "alpha": 255, "rgba": [255, 255, 255, 255],
                "rect_px": None, "rect_drawn_px": list(drawn), "rect_drawn_dp": list(drawn),
                "mesh_px": list(mesh), "mesh_dp": list(mesh), "mesh_points": 8, "mesh_boned": 0, "mesh_unread": 0,
                "mirrored": False}

    def screen(engine, records, k=1.0, w=1920, h=1080):
        for e in engine:
            if e.get("rect_px") is None:
                del e["rect_px"]
        return {"status": "ok", "engine_frame": {"dp_per_px": k}, "engine": engine,
                "rml_frame": {"available": False}, "rml": [],
                "rml_hud": {"available": True, "rect": [0, 0, w, h], "dp_per_px": k, "elements": records}}

    getrect = (10.0, 10.0, 50.0, 30.0)
    drawn = (11.125, 11.125, 51.125, 31.125)
    shadow = (14.5, 13.0, 54.5, 33.0)
    tbox = (100.0, 89.0, 160.0, 128.6)
    held = {
        "q_getrect": screen([bitmap("view0/20/1", getrect, drawn)], [quad("view0/20/1", drawn)]),
        "q_off": screen([bitmap("view0/20/1", getrect, drawn)],
                        [quad("view0/20/1", (12.125, 11.125, 52.125, 31.125))]),
        "sh_ok": screen([bitmap("view0/20/1", getrect, drawn, shadow)],
                        [quad("view0/20/1", shadow, (0, 0, 0, 127), True), quad("view0/20/1", drawn)]),
        "sh_ceil": screen([bitmap("view0/20/1", getrect, drawn, shadow)],
                          [quad("view0/20/1", shadow, (0, 0, 0, 128), True), quad("view0/20/1", drawn)]),
        "t_wide": screen([text("full/10/0", tbox, 100.0, 119.6)], [line("full/10/0", 100.0, 172.0, 119.6)]),
        "t_base1": screen([text("full/10/0", tbox, 100.0, 119.6)], [line("full/10/0", 100.0, 160.0, 120.6)]),
        "t_base03": screen([text("full/10/0", tbox, 100.0, 119.6)], [line("full/10/0", 100.0, 160.0, 119.9)]),
        "m_miss": screen([model("view0/20/5", (10.0, 10.0, 50.0, 50.0), (5.0, 12.0, 40.0, 45.0))], []),
        "d3840": screen([bitmap("view0/20/1", getrect, drawn, k=0.5)], [quad("view0/20/1", drawn, k=0.5)],
                        k=0.5, w=3840, h=2160),
    }
    pair_old = {"rr": screen([text("full/10/0", tbox, 100.0, 119.6)], [line("full/10/0", 100.0, 160.0, 119.6)])}
    pair_new = {"rr": screen([text("full/10/0", tbox, 100.0, 119.6)], [line("full/10/0", 100.0, 160.0, 120.6)])}

    def dump(screens):
        return {"index": {"screens": [{"screen": k, "file": k + ".json", "status": "ok"} for k in screens]},
                "screens": screens}
    return dump(held), dump(pair_old), dump(pair_new)


def selftest():
    problems = []

    def check(ok, what):
        if not ok:
            problems.append(what)
    old, new, rr_old, rr_new, img = fixture()
    check(abs(new["screens"]["letterbox"]["rml"][0]["elements"][0]["rect_px"][0] - 1280.0) < 1e-6, "letterbox px")
    out, flags = compare_dumps(old, new)
    text = "\n".join(out)
    names = sorted(set(n for n, _ in flags))
    check(names == ["frame", "offset"], "flagged screens %s, want frame and offset" % names)
    check(any("frame old engine full/1/0" in m for n, m in flags if n == "frame"), "frame check flag")
    check("text width (font) +10.000" in text, "text width line")
    check("unmatched rml m#0 div" in text, "unmatched line")
    check("ambiguous rml m#1 #text" in text, "repeated text left ambiguous instead of matching the other copy")
    check("m#0 via text text 'Back' -> full/1/0 (t.f1)" in text, "repeated text first copy")
    check("m#0 div id=None via texture -> full/1/1 (t.g2)" in text, "texture match to the nearer copy")
    check("m#0 via held:text text 'Hi' -> full/2/0 (t.h1)" in text, "held stage match")
    check("m#0 div id=None via mirror -> full/1/0 (t.j): +0.000 +0.000 +0.000 +0.000" in text, "transformed box")
    check("m#0 via text text 'Scaled' -> full/1/0 (t.k): centre +0.000" in text, "transformed text anchor")
    out2, flags2 = compare_dumps(rr_old, rr_new)
    text2 = "\n".join(out2)
    msgs = [m for _, m in flags2]
    check(len(flags2) == 2, "rml to rml flag count %d, want 2" % len(flags2))
    check(any("m#1 rml box off by +1.000" in m for m in msgs), "rml to rml box flag")
    check(any("m#2 rml transformed box off by" in m for m in msgs), "rml to rml transformed box flag")
    check("m#0 opacity 0.700010 -> 0.700000 (within --otol)" in text2, "opacity within otol")
    out5, flags5 = compare_dumps(img, img, held=True)
    text5 = "\n".join(out5)
    check(sorted(set(n for n, _ in flags5)) == ["img_getrect"], "held image flags %s, want img_getrect" % flags5)
    check("m#0 div id=None via held:texture -> full/1/0 (t.m) drawn: +0.000 +0.000 +0.000 +0.000" in text5,
          "held image on its engine rect_drawn_dp")
    hud, pair_old, pair_new = hud_fixture()
    out3, flags3 = compare_dumps(hud, hud, held=True)
    text3 = "\n".join(out3)
    names3 = sorted(set(n for n, _ in flags3))
    check(names3 == ["m_miss", "q_off", "sh_ceil", "t_base1"],
          "hud flagged screens %s, want m_miss, q_off, sh_ceil and t_base1" % names3)
    msgs3 = [m for _, m in flags3]
    check(any("box off the engine rect_drawn_dp by +1.000" in m for m in msgs3), "hud quad 1 dp off")
    check(any("rgba [0, 0, 0, 128], engine [0, 0, 0, 127]" in m for m in msgs3), "hud shadow a / 2 rounded up")
    check(any("baseline off the engine baseline by +1.000" in m for m in msgs3), "hud text baseline 1 dp low")
    check(any("model view0/20/5 mesh" in m for m in msgs3), "hud model mesh outside rect_drawn")
    check("hud#0 text full/10/0 line 0 '150' hf-large: anchor +0.000, baseline +0.000, drawn baseline +0.000, "
          "text width (font) +12.000" in text3, "hud text width listed")
    check("baseline +0.300" in text3, "hud text 0.3 dp listed")
    out4, flags4 = compare_dumps(pair_old, pair_new)
    check(sorted(m for _, m in flags4) == ["hud text full/10/0 line 0 baseline_dp 119.600 -> 120.600",
                                           "hud text full/10/0 line 0 box off by +0.000 +1.000 +0.000 +1.000"],
          "hud rml to rml flags %s" % [m for _, m in flags4])
    if problems:
        for p in problems:
            print("selftest FAILED: " + p)
        raise SystemExit(1)
    print("selftest ok")


def main():
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")
    ap = argparse.ArgumentParser(description=DESCRIPTION, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dirs", nargs="*", metavar="DIR")
    ap.add_argument("--tol", type=float, default=0.5, help="box tolerance in dp (default 0.5)")
    ap.add_argument("--otol", type=float, default=1e-4, help="RmlUi opacity tolerance between two dumps (default 0.0001)")
    ap.add_argument("--screen", help="compare only this screen (and its popups and repeats)")
    ap.add_argument("--held", action="store_true", help="compare held engine elements with RmlUi inside one dump")
    ap.add_argument("--selftest", action="store_true", help="run the embedded fixture")
    args = ap.parse_args()
    if args.selftest:
        selftest()
        return 0
    if (args.held and len(args.dirs) != 1) or (not args.held and len(args.dirs) != 2):
        ap.print_usage()
        return 0
    try:
        dumps = [load_dir(d) for d in args.dirs]
    except (OSError, ValueError) as ex:
        print("uidiff: cannot read dump: %s" % ex)
        return 0
    old, new = (dumps[0], dumps[0]) if args.held else dumps
    out, _ = compare_dumps(old, new, args.tol, args.otol, args.held, args.screen)
    sys.stdout.write("\n".join(out) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
