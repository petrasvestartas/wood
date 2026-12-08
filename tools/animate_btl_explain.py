"""Animated GIFs for docs/fabrication.md: how a BTLx part is placed, how a plane cut, a hole and a plate outline
are described, and how wood turns the joints of a beam into BTLx processings.

The drawing primitives, colours and BTLx conventions come from tools/draw_btl_explain.py (design2machine BTLx
manual 2.2, https://www.design2machine.com/btlx/BTLx_2_2_0.pdf). The order of the beam animation follows
WoodBtl::compute_joint_processings in src/joinery_solver/wood_btl.cpp.

    python3 tools/animate_btl_explain.py
"""

import math

from PIL import Image, ImageChops, ImageDraw

import draw_btl_explain as dx
from draw_btl_explain import (
    BG, BLUE, BROWN, CUT_FILL, GREEN, HIDDEN, INK, PURPLE, RED, SOFT, SS, WOOD_FILL,
    Figure, add, clip_plane_box, clip_poly, cross, dot, jack_plane, mul, norm, rs_frame, rs_point, rs_vec, sub,
)

W_IMG, H_IMG = 960, 540
FRAME_MS = 90
HOLE = (120, 84, 50)       # inside of a cut, in shadow
HOLE_LIGHT = (176, 128, 84)
HILITE = (214, 92, 52)     # the piece about to be cut


def ease(t):
    t = max(0.0, min(1.0, t))
    return t * t * (3 - 2 * t)


def lerp(a, b, t):
    return a + (b - a) * t


def save_gif(frames, name, hold_last=14):
    frames = frames + [frames[-1]] * hold_last
    # one palette for every frame, from a strip of frames across the whole animation (no colour flicker)
    picks = [frames[round(k * (len(frames) - 1) / 7)].convert("RGB").resize((W_IMG // 2, H_IMG // 2)) for k in range(8)]
    strip = Image.new("RGB", (W_IMG // 2, H_IMG // 2 * len(picks)))
    for k, f in enumerate(picks):
        strip.paste(f, (0, k * H_IMG // 2))
    pal = strip.quantize(colors=200, method=Image.Quantize.MEDIANCUT)
    out = [f.convert("RGB").quantize(palette=pal, dither=Image.Dither.NONE) for f in frames]
    path = dx.OUT / name
    out[0].save(path, save_all=True, append_images=out[1:], duration=FRAME_MS, loop=0, optimize=True, disposal=1)
    print(f"  wrote {path.relative_to(dx.WOOD)} ({len(out)} frames, {path.stat().st_size // 1024} KB)")


def new_panel(caption, pts, margin=36, top=36):
    fig = Figure(W_IMG, H_IMG)
    p = fig.panel(0, 0, W_IMG, H_IMG, caption)
    p.fit(pts, margin=margin, top=top)
    return fig, p


def solid_box(p, L, H, W, alpha=(120, 150, 120)):
    p.poly(p.face_quad(L, H, W, 3), WOOD_FILL, alpha[0])
    p.poly(p.face_quad(L, H, W, 4), WOOD_FILL, alpha[1])
    p.poly(p.face_quad(L, H, W, 6), WOOD_FILL, alpha[2])
    dx._refresh(p)
    p.box(L, H, W)


# ---------------------------------------------------------------- 1. the part and its six faces


def anim_part():
    L, H, W = 600.0, 200.0, 160.0
    world_o = (-360.0, 320.0, 60.0)
    pts = [world_o] + [(x, y, z) for x in (-120, L + 120) for y in (-80, H + 80) for z in (-80, W + 80)]
    frames = []
    names = {1: "bottom", 2: "back", 3: "top", 4: "front", 5: "start", 6: "end"}
    # stage A: the box flies from the project origin to its place (the <Transformation>)
    for k in range(18):
        t = ease(k / 17)
        fig, p = new_panel("<Transformation> places the box: ReferencePoint = corner (0, 0, 0), XVector, YVector", pts)
        p.triad(world_o, (1, 0, 0), (0, 1, 0), (0, 0, 1), 60, labels=("X", "Y", "Z"), size=11, w=1.8)
        p.label(world_o, "project", SOFT, 13, dx=-95, dy=6)
        off = mul(sub(world_o, (0, 0, 0)), 1 - t)
        s = lerp(0.4, 1.0, t)
        corners = lambda side: [add(off, mul(q, s)) for q in p.face_quad(L, H, W, side)]
        for side, a in ((3, 110), (4, 150), (6, 120)):
            p.poly(corners(side), WOOD_FILL, a, outline=INK, w=1.4)
        dx._refresh(p)
        p.triad(off, (1, 0, 0), (0, 1, 0), (0, 0, 1), 120 * s, labels=("X", "Y", "Z"), size=13)
        frames.append(fig.img.copy())
    # stage B: the part frame with Length / Height / Width
    for k in range(14):
        fig, p = new_panel("part frame: X along Length, Y along Height, Z = X × Y along Width", pts)
        solid_box(p, L, H, W)
        p.triad((0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1), 130, labels=("X", "Y", "Z"))
        p.dot((0, 0, 0), INK, 4)
        a = ease(k / 6)
        if a > 0:
            p.dim((0, 0, W), (L * a, 0, W), "Length", (0, -1, 0.3), off=40)
        if k > 4:
            p.dim((L, 0, W), (L, H, W), "Height", (1, 0, 0.4), off=50, text_side=3.0)
        if k > 8:
            p.dim((L, H, 0), (L, H, W), "Width", (1, 0.6, 0), off=50, text_side=2.4)
        frames.append(fig.img.copy())
    # stage C: the six reference sides, one after the other
    for side in (1, 2, 3, 4, 5, 6):
        o, x, y, z = rs_frame(L, H, W, side)
        ext = L if side <= 4 else W
        ext_y = {1: W, 2: H, 3: W, 4: H, 5: H, 6: H}[side]
        for k in range(12):
            t = ease(k / 7)
            fig, p = new_panel(f"RS {side} · {names[side]}: X, Y on the face, Z out of the wood, Depth goes in", pts)
            solid_box(p, L, H, W, alpha=(70, 90, 70))
            quad = p.face_quad(L, H, W, side)
            p.poly(quad, CUT_FILL, int(40 + 120 * t), outline=BROWN, w=2.2)
            dx._refresh(p)
            p.line(o, add(o, mul(x, ext)), BROWN, 3.6)
            p.triad(o, x, y, z, 150 * t + 1, labels=("+X", "+Y", "+Z out") if t > 0.6 else ("", "", ""), size=13, w=3.0)
            p.dot(o, INK, 5)
            if k > 6:
                fc = add(add(o, mul(x, ext * 0.6)), mul(y, ext_y * 0.5))
                p.arrow(add(fc, mul(z, 10)), add(fc, mul(z, -80)), BROWN, 2.6)
                p.label(add(fc, mul(z, -55)), "Depth", BROWN, 13, dx=8, dy=4)
            frames.append(fig.img.copy())
    save_gif(frames, "btl_anim_part.gif")


# ---------------------------------------------------------------- 2. a plane cut


def anim_jack():
    L, H, W = 600.0, 200.0, 200.0
    rs3 = rs_frame(L, H, W, 3)
    o, xr, yr, zr = rs3
    pts = [(x, y, z) for x in (-20, L + 150) for y in (-10, H + 40) for z in (-10, W + 30)]
    SX, ANG, INC = 400.0, 60.0, 105.0
    frames = []

    def draw(caption, sx, ang, inc, show_plane, gone_shift=0.0, show_angle=False, show_inc=False):
        fig, p = new_panel(caption, pts)
        if show_plane:
            p0, n = jack_plane(rs3, sx, 0.0, 0.0, ang, inc, start=False)
            for s_, a in ((3, 120), (4, 150), (6, 120)):
                kept = clip_poly(p.face_quad(L, H, W, s_), p0, n, True)
                if len(kept) >= 3:
                    p.poly(kept, WOOD_FILL, a)
            poly = clip_plane_box(L, H, W, p0, n)
            shift = mul(xr, gone_shift)
            for s_, a in ((3, 120), (4, 150), (6, 120)):
                gone = clip_poly(p.face_quad(L, H, W, s_), p0, n, False)
                if len(gone) >= 3:
                    p.poly([add(q, shift) for q in gone], HIDDEN if gone_shift == 0 else WOOD_FILL, 90 if gone_shift == 0 else 150, outline=INK if gone_shift else None, w=1.2)
            if gone_shift:
                p.poly([add(q, shift) for q in poly], CUT_FILL, 120, outline=BROWN, w=1.4)
            p.poly(poly, CUT_FILL, 170, outline=BROWN, w=2.4)
            dx._refresh(p)
            # box edges on the kept side only
            for a_, b_ in box_edges(L, H, W):
                ea = dot(sub(a_, p0), n)
                eb = dot(sub(b_, p0), n)
                if ea >= -1e-6 and eb >= -1e-6:
                    hid = (0, 0, 0) in (a_, b_)
                    p.line(a_, b_, HIDDEN if hid else INK, 1.2 if hid else 1.6, dash=(5, 4) if hid else None)
                elif (ea >= 0) != (eb >= 0):
                    t = ea / (ea - eb)
                    m = add(a_, mul(sub(b_, a_), t))
                    keep = a_ if ea >= 0 else b_
                    hid = (0, 0, 0) in (a_, b_)
                    p.line(keep, m, HIDDEN if hid else INK, 1.2 if hid else 1.6, dash=(5, 4) if hid else None)
        else:
            solid_box(p, L, H, W)
        p.line(o, add(o, mul(xr, L)), BROWN, 3.0)
        p.triad(o, xr, yr, zr, 90, labels=("+X", "+Y", "+Z"), size=12, w=2.4)
        P0 = rs_point(rs3, (sx, 0, 0))
        if sx > 1:
            p.dim(o, P0, f"StartX = {sx:.0f}", rs_vec(rs3, (0, -1, 0)), off=40)
        p.dot(P0, INK, 5)
        a = math.radians(ang)
        line_dir = rs_vec(rs3, (-math.cos(a), math.sin(a), 0))
        if show_angle:
            p.line(P0, add(P0, mul(line_dir, 200)), BROWN, 2.4, dash=(7, 4))
            m = p.arc(P0, mul(xr, -1), line_dir, 85, RED, 2.4)
            p.label(m, f"Angle = {ang:.0f}", RED, 15, dx=-140, dy=-40, bold=True)
        if show_inc:
            keep_dir = rs_vec(rs3, (-math.sin(a), -math.cos(a), 0))
            keep_dir = norm(sub(keep_dir, mul(line_dir, dot(keep_dir, line_dir))))
            i = math.radians(inc)
            e_inc = add(mul(keep_dir, math.cos(i)), mul(zr, -math.sin(i)))
            m = p.arc(P0, keep_dir, e_inc, 110, PURPLE, 2.4)
            p.label(m, f"Inclination = {inc:.0f}", PURPLE, 15, dx=-220, dy=30, bold=True)
        return fig.img.copy()

    for k in range(16):
        frames.append(draw("1. StartX: where the cut meets the reference edge of RS 3", SX * ease(k / 15), 90, 90, False))
    for k in range(16):
        frames.append(draw("2. Angle: the cut line on the face, measured in the wood that stays", SX, lerp(90, ANG, ease(k / 15)), 90, True, show_angle=True))
    for k in range(16):
        frames.append(draw("3. Inclination: the tilt of the plane, measured in the wood that stays", SX, ANG, lerp(90, INC, ease(k / 15)), True, show_angle=True, show_inc=True))
    for k in range(16):
        frames.append(draw("4. Orientation = end: the end side is cut away", SX, ANG, INC, True, gone_shift=140 * ease(k / 15), show_angle=True, show_inc=True))
    save_gif(frames, "btl_anim_jack.gif")


def box_edges(L, H, W):
    c = [(x, y, z) for x in (0, L) for y in (0, H) for z in (0, W)]
    out = []
    for i, a in enumerate(c):
        for b in c[i + 1:]:
            if sum(1 for k in range(3) if a[k] != b[k]) == 1:
                out.append((a, b))
    return out


# ---------------------------------------------------------------- 3. a hole


def anim_drill():
    L, H, W = 600.0, 200.0, 200.0
    rs3 = rs_frame(L, H, W, 3)
    o, xr, yr, zr = rs3
    pts = [(x, y, z) for x in (-20, L + 20) for y in (-10, H + 40) for z in (-10, W + 30)]
    SX, SY, ANG, INC, DEPTH, DIA = 340.0, 110.0, 40.0, 58.0, 170.0, 40.0
    frames = []

    def draw(caption, sx, sy, ang, inc, depth, show_angle=False, show_inc=False):
        fig, p = new_panel(caption, pts)
        solid_box(p, L, H, W)
        p.line(o, add(o, mul(xr, L)), BROWN, 3.0)
        p.triad(o, xr, yr, zr, 90, labels=("+X", "+Y", "+Z"), size=12, w=2.4)
        P0 = rs_point(rs3, (sx, sy, 0))
        Px = rs_point(rs3, (sx, 0, 0))
        if sx > 1:
            p.dim(o, Px, f"StartX = {sx:.0f}", rs_vec(rs3, (0, -1, 0)), off=40)
        if sy > 1:
            p.line(Px, P0, INK, 1.8, dash=(5, 3))
            p.label(mul(add(Px, P0), 0.5), f"StartY = {sy:.0f}", INK, 14, dx=14, dy=10)
        a = math.radians(ang)
        i = math.radians(inc)
        h_rs = (-math.cos(a), math.sin(a), 0.0)
        d_rs = norm((h_rs[0] * math.cos(i), h_rs[1] * math.cos(i), -math.sin(i)))
        h = rs_vec(rs3, h_rs)
        d = rs_vec(rs3, d_rs)
        if depth > 1:
            P1 = add(P0, mul(d, depth / max(math.sin(i), 1e-3)))
            u1 = norm(cross(d, (0, 1, 0)) if abs(d[1]) < 0.9 else cross(d, (1, 0, 0)))
            u2 = cross(d, u1)
            rings = []
            for c0 in (P0, P1):
                rings.append([add(c0, add(mul(u1, DIA / 2 * math.cos(2 * math.pi * k / 36)), mul(u2, DIA / 2 * math.sin(2 * math.pi * k / 36)))) for k in range(37)])
            p.poly(rings[0][:-1], HOLE, 220)
            dx._refresh(p)
            for ring in rings:
                p.polyline(ring, BROWN, 1.8)
            for k in (0, 9, 18, 27):
                p.line(rings[0][k], rings[1][k], BROWN, 1.4)
            Pd = add(P0, mul(zr, -depth))
            p.arrow(add(P0, mul(zr, -4)), Pd, INK, 1.8, head=10)
            p.label(mul(add(P0, Pd), 0.5), f"Depth = {depth:.0f}", INK, 14, dx=-150, dy=40)
        p.dot(P0, INK, 5)
        if show_angle:
            back = mul(xr, -1)
            p.line(P0, add(P0, mul(back, 150)), SOFT, 1.4, dash=(4, 4))
            p.line(P0, add(P0, mul(h, 170)), SOFT, 1.4, dash=(4, 4))
            m = p.arc(P0, back, h, 100, RED, 2.4)
            p.label(m, f"Angle = {ang:.0f}", RED, 15, dx=-150, dy=-14, bold=True)
        if show_inc:
            m = p.arc(P0, h, d, 140, PURPLE, 2.4)
            p.label(m, f"Inclination = {inc:.0f}", PURPLE, 15, dx=30, dy=60, bold=True)
        return fig.img.copy()

    for k in range(14):
        frames.append(draw("1. StartX along the reference edge of RS 3", SX * ease(k / 13), 0, 0, 90, 0))
    for k in range(12):
        frames.append(draw("2. StartY across the face", SX, SY * ease(k / 11), 0, 90, 0))
    for k in range(16):
        frames.append(draw("3. Angle: turn of the axis, from -X towards +Y", SX, SY, ANG * ease(k / 15), 90, 0, show_angle=True))
    for k in range(16):
        frames.append(draw("4. Inclination: tilt of the axis from the face", SX, SY, ANG, lerp(90, INC, ease(k / 15)), 0, show_angle=True, show_inc=True))
    for k in range(16):
        frames.append(draw("5. Depth (square to the face) and Diameter", SX, SY, ANG, INC, DEPTH * ease(k / 15), show_angle=True, show_inc=True))
    save_gif(frames, "btl_anim_drill.gif")


# ---------------------------------------------------------------- 4. a plate outline in one pass


def anim_plate():
    L, H, W = 420.0, 40.0, 320.0
    rs3 = rs_frame(L, H, W, 3)
    pts = [(x, y, z) for x in (-20, L + 20) for y in (-60, H + 160) for z in (-20, W + 20)]

    def on3(q, zz=0.0, lift=0.0):
        return add(rs_point(rs3, (q[0], q[1], zz)), (0, lift, 0))

    # outline with three tenons along y = 0 (the reference edge) and one mortise window
    outline = [(0, 0), (60, 0), (60, -0.0)]
    outline = [(0, 0)]
    for k in range(3):
        x0 = 60 + k * 110
        outline += [(x0, 0), (x0, -40), (x0 + 60, -40), (x0 + 60, 0)]
    outline += [(L, 0), (L, W), (0, W), (0, 0)]
    window = [(150, 150), (270, 150), (270, 230), (150, 230), (150, 150)]

    def path_points(poly, n):
        seg = [math.dist(a, b) for a, b in zip(poly, poly[1:])]
        total = sum(seg)
        out = []
        for k in range(n + 1):
            s = total * k / n
            for (a, b), l in zip(zip(poly, poly[1:]), seg):
                if s <= l or (a, b) == (poly[-2], poly[-1]):
                    t = 0 if l == 0 else min(1.0, s / l)
                    out.append((lerp(a[0], b[0], t), lerp(a[1], b[1], t)))
                    break
                s -= l
        return out

    trace_o = path_points(outline, 60)
    trace_w = path_points(window, 24)
    frames = []

    def draw(caption, n_o, n_w, lift):
        fig, p = new_panel(caption, pts)
        sheet = [(-20, -60), (L + 20, -60), (L + 20, W + 20), (-20, W + 20)]
        p.poly([on3(q) for q in sheet], WOOD_FILL, 70, outline=HIDDEN, w=1.0)
        dx._refresh(p)
        if lift > 0:
            # the cut plate rises out of the sheet, with its thickness
            p.poly([on3(q, 0, 0) for q in outline], HOLE, 200)
            dx._refresh(p)
            for a, b in zip(outline, outline[1:]):
                p.poly([on3(a, 0, lift), on3(b, 0, lift), on3(b, -H, lift), on3(a, -H, lift)], WOOD_FILL, 200, outline=BROWN, w=1.0)
            p.poly([on3(q, 0, lift) for q in outline], WOOD_FILL, 240, outline=BROWN, w=2.2)
            p.poly([on3(q, 0, lift) for q in window], HOLE, 230, outline=BROWN, w=2.2)
            dx._refresh(p)
        else:
            if n_o:
                p.polyline([on3(q) for q in trace_o[: n_o + 1]], BROWN, 3.2)
            if n_w:
                p.polyline([on3(q) for q in trace_w[: n_w + 1]], BROWN, 3.2)
            tip = trace_w[n_w] if n_w else trace_o[n_o]
            q = p.P(on3(tip))
            r = 9 * SS
            p.d.ellipse([q[0] - r, q[1] - r, q[0] + r, q[1] + r], fill=(60, 60, 64), outline=INK)
            p.dot(on3(outline[0]), INK, 4)
        p.triad(on3((0, 0)), rs_vec(rs3, (1, 0, 0)), rs_vec(rs3, (0, 1, 0)), rs_vec(rs3, (0, 0, 1)), 70, labels=("+X", "+Y", "+Z"), size=11, w=2.0)
        return fig.img.copy()

    for k in range(0, 61, 2):
        frames.append(draw("<Outline>: the whole perimeter, tenons included, is one contour cut in one pass", k, 0, 0))
    for k in range(0, 25, 2):
        frames.append(draw("<Aperture>: a window inside the outline, also one contour", 60, k, 0))
    for k in range(12):
        frames.append(draw("the finished plate: (box ∩ outline) − aperture", 60, 24, 1 + 150 * ease(k / 11)))
    save_gif(frames, "btl_anim_plate.gif")


# ---------------------------------------------------------------- 5. how wood writes a beam's joints


def anim_library():
    L, H, W = 900.0, 200.0, 160.0
    pts = [(x, y, z) for x in (-20, L + 20) for y in (-20, H + 60) for z in (-20, W + 30)]
    # the end cut: a vertical plane across the width near x = L
    p_cut = (820.0, 0.0, W)
    n_keep = norm((-1.0, 0.0, -0.45))
    feats = [
        ("plane", "plane cut", "<JackRafterCut>", None),
        ("drill", "cylinder", "<Drilling>", dict(c=(720.0, 100.0), r=22.0)),
        ("box", "open step", "<Lap>", dict(b=(90, 250, 120, H, 0, W))),
        ("box", "thin kerf", "<Slot>", dict(b=(500, 650, 0, H, W / 2 - 8, W / 2 + 8))),
        ("box", "closed pocket", "<MillContour>", dict(b=(320, 440, H - 70, H, 40, W - 40))),
    ]
    callout_at = [(560, 100), (640, 455), (40, 100), (470, 70), (230, 60)]

    def cavity(p, b, hl=None):
        """Draws a removed box [x0,x1]x[y0,y1]x[z0,z1] inside the beam: what you see through its openings."""
        x0, x1, y0, y1, z0, z1 = b
        openings = []
        if y1 >= H:
            openings.append([(x0, H, z0), (x1, H, z0), (x1, H, z1), (x0, H, z1)])
        if z1 >= W:
            openings.append([(x0, y0, W), (x1, y0, W), (x1, y1, W), (x0, y1, W)])
        mask = Image.new("L", p.fig.img.size, 0)
        md = ImageDraw.Draw(mask)
        for q in openings:
            md.polygon([p.P(v) for v in q], fill=255)
        layer = Image.new("RGBA", p.fig.img.size, BG + (255,))
        ld = ImageDraw.Draw(layer)
        if y0 > 0:  # floor, lit from above
            ld.polygon([p.P(v) for v in [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)]], fill=HOLE_LIGHT + (255,))
        if z0 > 0:  # back wall
            ld.polygon([p.P(v) for v in [(x0, y0, z0), (x1, y0, z0), (x1, y1, z0), (x0, y1, z0)]], fill=HOLE + (255,))
        if x0 > 0:  # start wall
            ld.polygon([p.P(v) for v in [(x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)]], fill=(140, 98, 60, 255))
        p.fig.img.paste(layer, (0, 0), mask)
        dx._refresh(p)
        for q in openings:
            p.polyline(q + [q[0]], BROWN, 1.8)

    def hilite_box(p, b, alpha):
        x0, x1, y0, y1, z0, z1 = b
        for q in ([(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)],
                  [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],
                  [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)]):
            p.poly(q, HILITE, alpha, outline=HILITE, w=1.6)
        dx._refresh(p)

    def drill_ring(c, r, z):
        return [(c[0] + r * math.cos(t), c[1] + r * math.sin(t), z) for t in [2 * math.pi * k / 36 for k in range(37)]]

    def draw(caption, done, active, alpha):
        fig, p = new_panel(caption, pts)
        cut = done >= 1
        faces = {s_: p.face_quad(L, H, W, s_) for s_ in (3, 4, 6)}
        for s_, a in ((3, 120), (4, 150), (6, 120)):
            poly = clip_poly(faces[s_], p_cut, n_keep, True) if cut else faces[s_]
            if len(poly) >= 3:
                p.poly(poly, WOOD_FILL, a)
        cut_poly = clip_plane_box(L, H, W, p_cut, n_keep)
        if cut:
            p.poly(cut_poly, CUT_FILL, 170, outline=BROWN, w=2.0)
        dx._refresh(p)
        for a_, b_ in box_edges(L, H, W):
            ea, eb = dot(sub(a_, p_cut), n_keep), dot(sub(b_, p_cut), n_keep)
            hid = (0, 0, 0) in (a_, b_)
            style = dict(col=HIDDEN if hid else INK, w=1.2 if hid else 1.6, dash=(5, 4) if hid else None)
            if not cut or (ea >= 0 and eb >= 0):
                p.line(a_, b_, **style)
            elif (ea >= 0) != (eb >= 0):
                t = ea / (ea - eb)
                p.line(a_ if ea >= 0 else b_, add(a_, mul(sub(b_, a_), t)), **style)
        for k, (kind, _, _, g) in enumerate(feats):
            if k == 0:
                if active == 0:
                    for s_ in (3, 4, 6):
                        gone = clip_poly(faces[s_], p_cut, n_keep, False)
                        if len(gone) >= 3:
                            p.poly(gone, HILITE, alpha, outline=HILITE, w=1.4)
                    p.poly(cut_poly, HILITE, alpha, outline=HILITE, w=2.0)
                    dx._refresh(p)
                continue
            if kind == "drill":
                c, r = g["c"], g["r"]
                if k < done:
                    p.poly(drill_ring(c, r, W)[:-1], HOLE, 255)
                    dx._refresh(p)
                    # light through the hole: the back opening, seen inside the front one
                    mask = Image.new("L", p.fig.img.size, 0)
                    ImageDraw.Draw(mask).polygon([p.P(v) for v in drill_ring(c, r, W)[:-1]], fill=255)
                    back = Image.new("L", p.fig.img.size, 0)
                    ImageDraw.Draw(back).polygon([p.P(v) for v in drill_ring(c, r, 0)[:-1]], fill=255)
                    p.fig.img.paste(Image.new("RGBA", p.fig.img.size, BG + (255,)), (0, 0), ImageChops.multiply(mask, back))
                    dx._refresh(p)
                    p.polyline(drill_ring(c, r, W), BROWN, 1.8)
                elif k == active:
                    p.poly(drill_ring(c, r, W)[:-1], HILITE, alpha, outline=HILITE, w=1.6)
                    p.poly([(c[0] - r, c[1], W), (c[0] + r, c[1], W), (c[0] + r, c[1], 0), (c[0] - r, c[1], 0)], HILITE, alpha // 2)
                    dx._refresh(p)
            else:
                if k < done:
                    cavity(p, g["b"])
                elif k == active:
                    hilite_box(p, g["b"], alpha)
        if 0 <= active < len(feats):
            kind, what, tag, g = feats[active]
            if kind == "plane":
                anchor = (860.0, H, W * 0.3)
            elif kind == "drill":
                anchor = (g["c"][0], g["c"][1], W)
            else:
                b = g["b"]
                anchor = ((b[0] + b[1]) / 2, b[3], (b[4] + b[5]) / 2)
            p.callout(anchor, callout_at[active], f"{what}  →  {tag}", INK, 15)
        return fig.img.copy()

    frames = []
    for k in range(12):
        frames.append(draw("0. the element becomes a <Part>: its stock box", 0, -1, 0))
    for i, (_, what, tag, _) in enumerate(feats):
        cap = f"{i + 1}. the joint leaves a {what}: wood writes {tag}"
        for k in range(9):
            frames.append(draw(cap, i, i, int(40 + 140 * ease(k / 8))))
        for k in range(8):
            frames.append(draw(cap, i + 1, -1, 0))
    for k in range(14):
        frames.append(draw("6. check: the solid rebuilt from the file equals the joint geometry", len(feats), -1, 0))
    save_gif(frames, "btl_anim_library.gif", hold_last=10)


def main():
    import sys

    every = {"part": anim_part, "jack": anim_jack, "drill": anim_drill, "plate": anim_plate, "library": anim_library}
    for name in sys.argv[1:] or list(every):
        every[name]()


if __name__ == "__main__":
    main()
