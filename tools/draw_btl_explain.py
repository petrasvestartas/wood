"""Draws the explanatory BTLx 2.2 diagrams for docs/fabrication.md: the part frame, the six reference
sides, and the parameters of JackRafterCut, Drilling, Lap, Slot, Outline, Aperture, DualContour,
MillContour, FreeSurface and Rawpart.

Every convention follows the design2machine BTLx manual, version 2.2
(https://www.design2machine.com/btlx/BTLx_2_2_0.pdf): page 5 for the part frame and reference sides,
page 10 for JackRafterCut, page 20 for Slot, page 31 for Lap, page 48 for Drilling, pages 104 to 105 for
contours and page 107 for FreeSurface. The formulas for the cut plane and the drill axis are the ones in
src/joinery_solver/wood_btl.cpp (jack_rafter_cut_plane, btl_to_drill), so the pictures show what wood writes.

    python3 tools/draw_btl_explain.py
"""

import math
import pathlib

from PIL import Image, ImageDraw, ImageFont

WOOD = pathlib.Path(__file__).resolve().parents[1]
OUT = WOOD / "docs/images/btl"

SS = 2  # supersampling factor; images are drawn at SS x and reduced
FONT_SCALE = 1.25  # the pages show the 1400 px figures at about 1120 px
FONT_DIR = pathlib.Path("/usr/share/fonts/truetype/dejavu")

# colours (sRGB), the same roles as the stored previews: red X, green Y, blue Z, brown wood and cuts
BG = (244, 245, 245)
FRAME = (220, 222, 224)
CAPTION_BG = (255, 255, 255)
INK = (40, 42, 46)
SOFT = (120, 124, 130)
HIDDEN = (170, 174, 180)
RED = (200, 45, 40)
GREEN = (30, 140, 70)
BLUE = (40, 95, 200)
BROWN = (150, 100, 55)
WOOD_FILL = (222, 200, 170)
CUT_FILL = (190, 120, 70)
PURPLE = (130, 60, 165)


def font(size, mono=True, bold=False):
    name = "DejaVuSansMono" if mono else "DejaVuSans"
    if bold:
        name += "-Bold"
    path = FONT_DIR / f"{name}.ttf"
    try:
        return ImageFont.truetype(str(path), round(size * FONT_SCALE * SS))
    except OSError:
        return ImageFont.load_default()


# ---------------------------------------------------------------- vectors


def add(a, b):
    return tuple(x + y for x, y in zip(a, b))


def sub(a, b):
    return tuple(x - y for x, y in zip(a, b))


def mul(a, s):
    return tuple(x * s for x in a)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def norm(a):
    n = math.sqrt(max(dot(a, a), 1e-12))
    return mul(a, 1.0 / n)


def rs_frame(L, H, W, side):
    """Origin, +X_rs, +Y_rs, +Z_rs (out of the wood) of reference side 1..6 in the part frame (manual p. 5)."""
    table = {
        1: ((0, 0, 0), (1, 0, 0), (0, 0, 1)),
        2: ((0, H, 0), (1, 0, 0), (0, -1, 0)),
        3: ((0, H, W), (1, 0, 0), (0, 0, -1)),
        4: ((0, 0, W), (1, 0, 0), (0, 1, 0)),
        5: ((0, 0, 0), (0, 0, 1), (0, 1, 0)),
        6: ((L, H, 0), (0, 0, 1), (0, -1, 0)),
    }
    o, x, y = table[side]
    return o, x, y, cross(x, y)


def rs_point(frame, p):
    o, x, y, z = frame
    return add(add(add(o, mul(x, p[0])), mul(y, p[1])), mul(z, p[2]))


def rs_vec(frame, v):
    _, x, y, z = frame
    return add(add(mul(x, v[0]), mul(y, v[1])), mul(z, v[2]))


# ---------------------------------------------------------------- canvas


class Panel:
    """One framed picture with a caption strip, an oblique view of the part frame (X right, Y up, Z to the viewer)."""

    def __init__(self, fig, x0, y0, w, h, caption):
        self.fig = fig
        self.d = fig.draw
        self.x0, self.y0, self.w, self.h = x0, y0, w, h
        self.cap_h = 44
        self.caption = caption
        self.scale = 1.0
        self.off = (0.0, 0.0)
        self.d.rectangle(self.px_box(0, 0, w, h), fill=BG, outline=FRAME, width=2 * SS)
        self.d.rectangle(self.px_box(0, h - self.cap_h, w, h), fill=CAPTION_BG, outline=FRAME, width=2 * SS)
        self.text_center((w / 2, h - self.cap_h / 2), caption, font(15, mono=False), INK)

    def px_box(self, a, b, c, d):
        return [(self.x0 + a) * SS, (self.y0 + b) * SS, (self.x0 + c) * SS, (self.y0 + d) * SS]

    # oblique projection: X to the right and a little down, Z to the lower left, Y up (manual p. 5 view)
    @staticmethod
    def raw(p):
        x, y, z = p
        return (x * 0.94 - z * 0.62, -y + x * 0.26 + z * 0.40)

    def fit(self, pts, margin=60, top=40):
        us = [self.raw(p) for p in pts]
        umin = min(u for u, _ in us)
        umax = max(u for u, _ in us)
        vmin = min(v for _, v in us)
        vmax = max(v for _, v in us)
        aw = self.w - 2 * margin
        ah = self.h - self.cap_h - margin - top
        self.scale = min(aw / max(umax - umin, 1e-6), ah / max(vmax - vmin, 1e-6))
        cu = (umin + umax) / 2
        cv = (vmin + vmax) / 2
        self.off = (self.w / 2 - cu * self.scale, top + ah / 2 + margin / 2 - cv * self.scale)

    def P(self, p):
        u, v = self.raw(p)
        return ((self.x0 + self.off[0] + u * self.scale) * SS, (self.y0 + self.off[1] + v * self.scale) * SS)

    def S(self, q):
        """Panel-local 2D point (pixels) to image coordinates."""
        return ((self.x0 + q[0]) * SS, (self.y0 + q[1]) * SS)

    # ---- primitives in 3D
    def line(self, a, b, col=INK, w=1.6, dash=None):
        pa, pb = self.P(a), self.P(b)
        self.line2(pa, pb, col, w, dash)

    def line2(self, pa, pb, col, w, dash=None):
        if not dash:
            self.d.line([pa, pb], fill=col, width=max(1, round(w * SS)))
            return
        L = math.dist(pa, pb)
        if L < 1e-6:
            return
        on, off = dash[0] * SS, dash[1] * SS
        t = 0.0
        while t < L:
            t1 = min(t + on, L)
            q0 = (pa[0] + (pb[0] - pa[0]) * t / L, pa[1] + (pb[1] - pa[1]) * t / L)
            q1 = (pa[0] + (pb[0] - pa[0]) * t1 / L, pa[1] + (pb[1] - pa[1]) * t1 / L)
            self.d.line([q0, q1], fill=col, width=max(1, round(w * SS)))
            t = t1 + off

    def poly(self, pts, fill=None, alpha=90, outline=None, w=1.4):
        q = [self.P(p) for p in pts]
        if fill is not None:
            layer = Image.new("RGBA", self.fig.img.size, (0, 0, 0, 0))
            ImageDraw.Draw(layer).polygon(q, fill=fill + (alpha,))
            self.fig.img.alpha_composite(layer)
        if outline is not None:
            self.d.line(q + [q[0]], fill=outline, width=max(1, round(w * SS)), joint="curve")

    def polyline(self, pts, col=INK, w=1.6, dash=None):
        for a, b in zip(pts, pts[1:]):
            self.line(a, b, col, w, dash)

    def arrow(self, a, b, col=INK, w=2.2, head=11):
        pa, pb = self.P(a), self.P(b)
        self.arrow2(pa, pb, col, w, head)

    def arrow2(self, pa, pb, col, w=2.2, head=11):
        dx, dy = pb[0] - pa[0], pb[1] - pa[1]
        L = math.hypot(dx, dy)
        if L < 1e-6:
            return
        ux, uy = dx / L, dy / L
        hs = head * SS
        base = (pb[0] - ux * hs, pb[1] - uy * hs)
        self.d.line([pa, base], fill=col, width=max(1, round(w * SS)))
        left = (base[0] - uy * hs * 0.42, base[1] + ux * hs * 0.42)
        right = (base[0] + uy * hs * 0.42, base[1] - ux * hs * 0.42)
        self.d.polygon([pb, left, right], fill=col)

    def dot(self, p, col=INK, r=4.0):
        q = self.P(p)
        rr = r * SS
        self.d.ellipse([q[0] - rr, q[1] - rr, q[0] + rr, q[1] + rr], fill=col)

    def label(self, p, text, col=INK, size=13, dx=6, dy=-8, mono=True, anchor="ls", bold=False):
        q = self.P(p)
        self.d.text((q[0] + dx * SS, q[1] + dy * SS), text, fill=col, font=font(size, mono, bold), anchor=anchor)

    def callout(self, p, q2d, text, col=INK, size=12):
        """Leader line from 3D point p to a panel-local 2D text position."""
        """The text always starts at q2d; the leader meets its nearer end."""
        a = self.P(p)
        b = self.S(q2d)
        fnt = font(size)
        width = fnt.getlength(text)
        end = b if b[0] >= a[0] else (b[0] + width + 6 * SS, b[1])
        self.d.line([a, (end[0], end[1] - 4 * SS)], fill=col, width=SS)
        self.d.ellipse([a[0] - 2.5 * SS, a[1] - 2.5 * SS, a[0] + 2.5 * SS, a[1] + 2.5 * SS], fill=col)
        start_x = b[0] + (4 * SS if b[0] >= a[0] else 0)
        self.d.text((start_x, b[1]), text, fill=col, font=fnt, anchor="ls")

    def text_center(self, q2d, text, fnt, col):
        self.d.text(self.S(q2d), text, fill=col, font=fnt, anchor="mm")

    def text2(self, q2d, text, col=INK, size=12, mono=True, anchor="la"):
        self.d.text(self.S(q2d), text, fill=col, font=font(size, mono), anchor=anchor)

    def arc(self, center, e0, e1, radius, col, w=2.0, arrow=True, steps=40):
        """Arc in 3D from direction e0 to direction e1 (both unit, the angle between them < 180)."""
        e0 = norm(e0)
        e1 = norm(e1)
        ang = math.acos(max(-1.0, min(1.0, dot(e0, e1))))
        perp = norm(sub(e1, mul(e0, dot(e0, e1)))) if ang > 1e-6 else e0
        pts = []
        for k in range(steps + 1):
            t = ang * k / steps
            d = add(mul(e0, math.cos(t)), mul(perp, math.sin(t)))
            pts.append(add(center, mul(d, radius)))
        for a, b in zip(pts[:-2], pts[1:-1]):
            self.line(a, b, col, w)
        if arrow:
            self.arrow(pts[-3], pts[-1], col, w, head=10)
        else:
            self.line(pts[-2], pts[-1], col, w)
        return pts[len(pts) // 2]

    def dim(self, a, b, text, offset_dir, off=18, col=SOFT, size=12, text_side=1.0):
        """Dimension line between 3D points a and b, offset by off model units along offset_dir."""
        o = mul(norm(offset_dir), off)
        a2, b2 = add(a, o), add(b, o)
        self.line(a, a2, col, 1.0)
        self.line(b, b2, col, 1.0)
        self.arrow(mul(add(a2, b2), 0.5), a2, col, 1.4, head=8)
        self.arrow(mul(add(a2, b2), 0.5), b2, col, 1.4, head=8)
        m = mul(add(a2, b2), 0.5)
        mq = add(m, mul(norm(offset_dir), off * 0.6 * text_side))
        q = self.P(mq)
        self.d.text(q, text, fill=col, font=font(size), anchor="mm")

    # ---- composite
    def box(self, L, H, W, hidden=True, col=INK, w=1.6):
        c = [(x, y, z) for x in (0, L) for y in (0, H) for z in (0, W)]
        edges = []
        for i, a in enumerate(c):
            for b in c[i + 1:]:
                if sum(1 for k in range(3) if a[k] != b[k]) == 1:
                    edges.append((a, b))
        for a, b in edges:
            back = (a[0] == 0 and b[0] == 0) and False
            is_hidden = (0, 0, 0) in (a, b) or False
            # the three edges at the far corner (0, 0, 0) are hidden in this view
            if is_hidden:
                if hidden:
                    self.line(a, b, HIDDEN, 1.2, dash=(5, 4))
            else:
                self.line(a, b, col, w)
            del back

    def face_quad(self, L, H, W, side):
        o, x, y, _ = rs_frame(L, H, W, side)
        ext = {1: (L, W), 2: (L, H), 3: (L, W), 4: (L, H), 5: (W, H), 6: (W, H)}[side]
        return [o, add(o, mul(x, ext[0])), add(add(o, mul(x, ext[0])), mul(y, ext[1])), add(o, mul(y, ext[1]))]

    def triad(self, origin, ex, ey, ez, length, labels=("X", "Y", "Z"), size=13, w=2.6):
        for e, col, lab in ((ex, RED, labels[0]), (ey, GREEN, labels[1]), (ez, BLUE, labels[2])):
            tip = add(origin, mul(norm(e), length))
            self.arrow(origin, tip, col, w)
            if lab:
                q0, q1 = self.P(origin), self.P(tip)
                dx, dy = q1[0] - q0[0], q1[1] - q0[1]
                n = math.hypot(dx, dy) or 1.0
                self.d.text((q1[0] + dx / n * 12 * SS, q1[1] + dy / n * 12 * SS), lab, fill=col, font=font(size, bold=True), anchor="mm")


class Figure:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.img = Image.new("RGBA", (w * SS, h * SS), (255, 255, 255, 255))
        self.draw = ImageDraw.Draw(self.img)

    def panel(self, x0, y0, w, h, caption):
        p = Panel(self, x0, y0, w, h, caption)
        self.draw = ImageDraw.Draw(self.img)
        p.d = self.draw
        return p

    def save(self, name):
        OUT.mkdir(parents=True, exist_ok=True)
        out = self.img.convert("RGB").resize((self.w, self.h), Image.LANCZOS)
        path = OUT / name
        out.save(path, optimize=True)
        print(f"  wrote {path.relative_to(WOOD)}")
        return path


# all drawing calls go through Panel.d; refresh it after alpha compositing replaced pixels in place
def _refresh(p):
    p.d = ImageDraw.Draw(p.fig.img)


# ---------------------------------------------------------------- figures

L0, H0, W0 = 600.0, 200.0, 160.0  # a beam: Length, Height, Width in mm


def figure_part():
    fig = Figure(1400, 560)

    # 1. project to part
    p = fig.panel(20, 20, 670, 520, "1. <Part> box placed in the project by <Position>")
    world_o = (-330.0, 300.0, 0.0)
    pts = [world_o] + [(x, y, z) for x in (-40, L0 + 90) for y in (-60, H0) for z in (0, W0 + 60)]
    p.fit(pts, margin=90, top=40)
    p.poly(p.face_quad(L0, H0, W0, 3), WOOD_FILL, 110)
    p.poly(p.face_quad(L0, H0, W0, 4), WOOD_FILL, 150)
    p.poly(p.face_quad(L0, H0, W0, 6), WOOD_FILL, 190)
    _refresh(p)
    p.box(L0, H0, W0)
    # project frame and the transformation arrow
    p.triad(world_o, (1, 0, 0), (0, 1, 0), (0, 0, 1), 70, labels=("X", "Y", "Z"), size=11, w=1.8)
    p.label(world_o, "project (0, 0, 0)", SOFT, 12, dx=-60, dy=40)
    mid = (-180.0, 330.0, 0.0)
    pts_c = []
    for k in range(25):
        t = k / 24
        a = add(mul(world_o, (1 - t) ** 2), add(mul(mid, 2 * (1 - t) * t), mul((0.0, 0.0, 0.0), t * t)))
        pts_c.append(a)
    p.polyline(pts_c[:-2], SOFT, 1.6, dash=(6, 4))
    p.arrow(pts_c[-3], pts_c[-1], SOFT, 1.6)
    p.callout(pts_c[12], (300, 70), "<Transformation><Position>", SOFT)
    # part frame
    p.triad((0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1), 130, labels=("X", "Y", "Z"))
    p.dot((0, 0, 0), INK, 4)
    p.callout((0, 0, 0), (300, 150), "<ReferencePoint>: corner (0, 0, 0)")
    p.callout((110, 0, 0), (380, 205), "<XVector>: along Length")
    p.callout((0, 110, 0), (20, 185), "<YVector>: along Height")
    p.callout((0, 0, 110), (20, 440), "Z = X × Y along Width")
    p.dim((0, 0, W0), (L0, 0, W0), "Length", (0, -1, 0.3), off=40)
    p.dim((L0, 0, W0), (L0, H0, W0), "Height", (1, 0, 0.4), off=50, text_side=3.6)
    p.dim((L0, H0, 0), (L0, H0, W0), "Width", (1, 0.6, 0), off=50, text_side=2.4)

    # 2. reference sides and reference edges
    p = fig.panel(710, 20, 670, 520, "2. six reference sides RS 1..6 and the reference edges RE")
    pts = [(x, y, z) for x in (-120, L0 + 120) for y in (-60, H0 + 60) for z in (-40, W0 + 60)]
    p.fit(pts, margin=60, top=30)
    p.poly(p.face_quad(L0, H0, W0, 3), WOOD_FILL, 110)
    p.poly(p.face_quad(L0, H0, W0, 4), WOOD_FILL, 150)
    p.poly(p.face_quad(L0, H0, W0, 6), WOOD_FILL, 190)
    _refresh(p)
    p.box(L0, H0, W0)
    re_cols = {1: (190, 160, 20), 2: GREEN, 3: (20, 160, 190), 4: RED}
    for side in (1, 2, 3, 4):
        o, x, _, _ = rs_frame(L0, H0, W0, side)
        p.line(o, add(o, mul(x, L0)), re_cols[side], 3.2, dash=None if side in (3, 4) else (8, 5))
        p.label(add(o, mul(x, L0 * 0.62)), f"RE {side}", re_cols[side], 13, dx=4, dy=-6 if side != 4 else 18, bold=True)
    # face labels at face centres
    centres = {
        1: ((L0 * 0.35, 0, W0 * 0.5), "RS 1  bottom (hidden)", HIDDEN),
        2: ((L0 * 0.35, H0 * 0.5, 0), "RS 2  back (hidden)", HIDDEN),
        3: ((L0 * 0.45, H0, W0 * 0.5), "RS 3  top", INK),
        4: ((L0 * 0.45, H0 * 0.45, W0), "RS 4  front", INK),
        5: ((0, H0 * 0.5, W0 * 0.5), "RS 5  start (hidden)", HIDDEN),
        6: ((L0, H0 * 0.5, W0 * 0.5), "RS 6  end", INK),
    }
    callpos = {1: (90, 450), 2: (420, 80), 3: (260, 70), 4: (300, 440), 5: (40, 160), 6: (560, 200)}
    for side, (c, txt, col) in centres.items():
        p.callout(c, callpos[side], txt, col, 13)
    # origin markers of RS 5 and RS 6 (the brown corner triangles of the manual)
    for side in (5, 6):
        o, x, y, _ = rs_frame(L0, H0, W0, side)
        p.poly([o, add(o, mul(x, 28)), add(o, mul(y, 28))], BROWN, 230)
        _refresh(p)
    fig.save("btl_explain_part.png")


def figure_sides():
    fig = Figure(1400, 980)
    names = {1: "bottom, y = 0", 2: "back, z = 0", 3: "top, y = H", 4: "front, z = W", 5: "start, x = 0", 6: "end, x = L"}
    origins = {1: "(0, 0, 0)", 2: "(0, H, 0)", 3: "(0, H, W)", 4: "(0, 0, W)", 5: "(0, 0, 0)", 6: "(L, H, 0)"}
    hidden = {1, 2, 5}
    pw, ph = 446, 470
    for i, side in enumerate((1, 2, 3, 4, 5, 6)):
        r, c = divmod(i, 3)
        p = fig.panel(20 + c * (pw + 11), 20 + r * (ph + 10), pw, ph, f"RS {side} · {names[side]} · origin {origins[side]}")
        pts = [(x, y, z) for x in (-90, L0 + 90) for y in (-90, H0 + 90) for z in (-90, W0 + 90)]
        p.fit(pts, margin=20, top=0)
        p.off = (p.off[0] - 10, p.off[1] - 30)
        quad = p.face_quad(L0, H0, W0, side)
        p.poly(quad, CUT_FILL if side not in hidden else BROWN, 120 if side not in hidden else 70, outline=BROWN, w=2.0)
        _refresh(p)
        p.box(L0, H0, W0)
        o, x, y, z = rs_frame(L0, H0, W0, side)
        # reference edge: from the origin along +X_rs
        ext = L0 if side <= 4 else W0
        p.line(o, add(o, mul(x, ext)), BROWN, 3.4)
        tl = 150
        p.triad(o, x, y, z, tl, labels=("+X", "+Y", "+Z out"), size=13, w=3.0)
        p.dot(o, INK, 5)
        # Depth: from a point on the face, into the wood along -Z_rs
        fc = add(add(o, mul(x, ext * 0.6)), mul(y, (W0 if side in (1, 3) else H0) * 0.5))
        p.arrow(add(fc, mul(z, 10)), add(fc, mul(z, -90)), BROWN, 2.4)
        p.label(add(fc, mul(z, -60)), "Depth", BROWN, 12, dx=8, dy=4)
        if side in hidden:
            p.text2((16, ph - p.cap_h - 16), "face seen through the part", HIDDEN, 12)
        # inset: the face as you see it from outside, the way every StartX / StartY is measured
        ext_y = {1: W0, 2: H0, 3: W0, 4: H0, 5: H0, 6: H0}[side]
        names_xy = {1: ("L", "W"), 2: ("L", "H"), 3: ("L", "W"), 4: ("L", "H"), 5: ("W", "H"), 6: ("W", "H")}[side]
        bw = 150.0 if side <= 4 else 62.0
        bh = max(34.0, bw * ext_y / ext) if side <= 4 else bw * ext_y / ext
        ix0, iy1 = pw - bw - 34, ph - p.cap_h - 26
        p.d.rectangle([*p.S((ix0, iy1 - bh)), *p.S((ix0 + bw, iy1))], fill=WOOD_FILL, outline=BROWN, width=2 * SS)
        p.arrow2(p.S((ix0, iy1)), p.S((ix0 + bw + 20, iy1)), RED, 2.4, 9)
        p.arrow2(p.S((ix0, iy1)), p.S((ix0, iy1 - bh - 20)), GREEN, 2.4, 9)
        p.d.ellipse([*p.S((ix0 - 5, iy1 - 5)), *p.S((ix0 + 5, iy1 + 5))], fill=INK)
        cz = p.S((ix0 + bw / 2, iy1 - bh / 2))
        p.d.ellipse([cz[0] - 8 * SS, cz[1] - 8 * SS, cz[0] + 8 * SS, cz[1] + 8 * SS], outline=BLUE, width=2 * SS)
        p.d.ellipse([cz[0] - 2.5 * SS, cz[1] - 2.5 * SS, cz[0] + 2.5 * SS, cz[1] + 2.5 * SS], fill=BLUE)
        p.text2((ix0 + bw - 46, iy1 + 6), f"X 0..{names_xy[0]}", RED, 11)
        p.text2((ix0 - 6, iy1 - bh - 34), f"Y 0..{names_xy[1]}", GREEN, 11)
        p.text2((pw - 14, iy1 - bh - 52), "seen from outside", SOFT, 11, anchor="ra")
    fig.save("btl_explain_sides.png")


def jack_plane(frame, sx, sy, sd, angle, incl, start):
    """Point and kept-side normal of a JackRafterCut, as jack_rafter_cut_plane in wood_btl.cpp."""
    a = math.radians(angle)
    i = math.radians(incl)
    hx = math.sin(a) if start else -math.sin(a)
    hy = -math.cos(a)
    n_rs = (math.sin(i) * hx, math.sin(i) * hy, math.cos(i))
    return rs_point(frame, (sx, sy, -sd)), norm(rs_vec(frame, n_rs))


def clip_plane_box(L, H, W, p0, n):
    """Polygon of the plane (p0, n) inside the box, ordered around its centre."""
    c = [(x, y, z) for x in (0, L) for y in (0, H) for z in (0, W)]
    pts = []
    for i, a in enumerate(c):
        for b in c[i + 1:]:
            if sum(1 for k in range(3) if a[k] != b[k]) != 1:
                continue
            da = dot(sub(a, p0), n)
            db = dot(sub(b, p0), n)
            if (da < 0) != (db < 0):
                t = da / (da - db)
                pts.append(add(a, mul(sub(b, a), t)))
    if len(pts) < 3:
        return pts
    cen = mul(tuple(map(sum, zip(*pts))), 1.0 / len(pts))
    u = norm(sub(pts[0], cen))
    v = cross(n, u)
    pts.sort(key=lambda p: math.atan2(dot(sub(p, cen), v), dot(sub(p, cen), u)))
    return pts


def clip_poly(poly, p0, n, keep_positive):
    """Sutherland-Hodgman: the part of a planar polygon on one side of the plane (p0, n)."""
    out = []
    sgn = 1.0 if keep_positive else -1.0
    for k in range(len(poly)):
        a, b = poly[k], poly[(k + 1) % len(poly)]
        da, db = sgn * dot(sub(a, p0), n), sgn * dot(sub(b, p0), n)
        if da >= 0:
            out.append(a)
        if (da >= 0) != (db >= 0):
            t = da / (da - db)
            out.append(add(a, mul(sub(b, a), t)))
    return out


def figure_cut_drill():
    fig = Figure(1400, 620)
    L, H, W = 600.0, 200.0, 200.0
    rs3 = rs_frame(L, H, W, 3)
    o, xr, yr, zr = rs3
    pts = [(x, y, z) for x in (-40, L + 40) for y in (-30, H + 60) for z in (-30, W + 60)]

    # 1. JackRafterCut, Orientation = end: both angles are angles of the wood that stays
    p = fig.panel(20, 20, 670, 580, "1. <JackRafterCut> on RS 3, Orientation = end")
    p.fit(pts, margin=56, top=50)
    sx, ang, inc = 400.0, 60.0, 105.0
    p0, n = jack_plane(rs3, sx, 0.0, 0.0, ang, inc, start=False)
    faces = {s_: p.face_quad(L, H, W, s_) for s_ in (3, 4, 6)}
    for s_, alpha in ((3, 120), (4, 150), (6, 120)):
        kept = clip_poly(faces[s_], p0, n, True)
        gone = clip_poly(faces[s_], p0, n, False)
        if len(kept) >= 3:
            p.poly(kept, WOOD_FILL, alpha)
        if len(gone) >= 3:
            p.poly(gone, HIDDEN, 70)
    poly = clip_plane_box(L, H, W, p0, n)
    p.poly(poly, CUT_FILL, 170, outline=BROWN, w=2.4)
    _refresh(p)
    p.box(L, H, W)
    p.line(o, add(o, mul(xr, L)), BROWN, 3.0)
    p.triad(o, xr, yr, zr, 90, labels=("+X", "+Y", "+Z"), size=12, w=2.4)
    P0 = rs_point(rs3, (sx, 0, 0))
    p.dot(P0, INK, 5)
    p.dim(o, P0, "StartX", rs_vec(rs3, (0, -1, 0)), off=40)
    a = math.radians(ang)
    i = math.radians(inc)
    line_dir = rs_vec(rs3, (-math.cos(a), math.sin(a), 0))      # into the face, Orientation = end
    keep_dir = rs_vec(rs3, (-math.sin(a), -math.cos(a), 0))     # on the face, towards the wood that stays
    keep_dir = norm(sub(keep_dir, mul(line_dir, dot(keep_dir, line_dir))))
    e_inc = add(mul(keep_dir, math.cos(i)), mul(zr, -math.sin(i)))
    m = p.arc(P0, mul(xr, -1), line_dir, 85, RED, 2.4)
    p.label(m, f"Angle = {ang:g}", RED, 14, dx=-120, dy=-40, bold=True)
    p.line(P0, add(P0, mul(keep_dir, 140)), SOFT, 1.4, dash=(4, 4))
    m = p.arc(P0, keep_dir, e_inc, 110, PURPLE, 2.4)
    p.label(m, f"Inclination = {inc:g}", PURPLE, 14, dx=-205, dy=26, bold=True)
    p.callout(add(P0, mul(line_dir, 170)), (420, 95), "cut line on RS 3")
    p.callout(rs_point(rs3, (560, 100, -100)), (430, 520 - 44 - 20), "end side is cut away")
    p.callout(P0, (430, 140), "start point on RE 3")
    p.text2((22, 18), "angles measured in the wood that stays; 90 / 90 = square", SOFT, 12)

    # 2. Drilling
    p = fig.panel(710, 20, 670, 580, "2. <Drilling> on RS 3")
    p.fit(pts, margin=56, top=50)
    sx, sy, ang, inc, depth, dia = 340.0, 110.0, 40.0, 58.0, 170.0, 40.0
    p.poly(p.face_quad(L, H, W, 3), WOOD_FILL, 120)
    p.poly(p.face_quad(L, H, W, 4), WOOD_FILL, 150)
    p.poly(p.face_quad(L, H, W, 6), WOOD_FILL, 120)
    _refresh(p)
    p.box(L, H, W)
    p.line(o, add(o, mul(xr, L)), BROWN, 3.0)
    p.triad(o, xr, yr, zr, 90, labels=("+X", "+Y", "+Z"), size=12, w=2.4)
    P0 = rs_point(rs3, (sx, sy, 0))
    Px = rs_point(rs3, (sx, 0, 0))
    p.dim(o, Px, "StartX", rs_vec(rs3, (0, -1, 0)), off=40)
    p.line(Px, P0, INK, 1.6, dash=(5, 3))
    p.callout(mul(add(Px, P0), 0.5), (440, 480), "StartY, along +Y")
    a = math.radians(ang)
    i = math.radians(inc)
    h_rs = (-math.cos(a), math.sin(a), 0.0)
    d_rs = norm((h_rs[0] * math.cos(i), h_rs[1] * math.cos(i), -math.sin(i)))
    h = rs_vec(rs3, h_rs)
    d = rs_vec(rs3, d_rs)
    slant = depth / math.sin(i)
    P1 = add(P0, mul(d, slant))
    u1 = norm(cross(d, (0, 1, 0)) if abs(d[1]) < 0.9 else cross(d, (1, 0, 0)))
    u2 = cross(d, u1)
    rings = []
    for c0 in (P0, P1):
        ring = [add(c0, add(mul(u1, dia / 2 * math.cos(2 * math.pi * k / 36)), mul(u2, dia / 2 * math.sin(2 * math.pi * k / 36)))) for k in range(37)]
        rings.append(ring)
    p.poly(rings[0][:-1], CUT_FILL, 160)
    _refresh(p)
    for ring in rings:
        p.polyline(ring, BROWN, 1.8)
    for k in (0, 9, 18, 27):
        p.line(rings[0][k], rings[1][k], BROWN, 1.4)
    p.line(P0, P1, BROWN, 2.0, dash=(6, 4))
    p.dot(P0, INK, 5)
    back = mul(xr, -1)
    p.line(P0, add(P0, mul(back, 150)), SOFT, 1.4, dash=(4, 4))
    p.line(P0, add(P0, mul(h, 170)), SOFT, 1.4, dash=(4, 4))
    m = p.arc(P0, back, h, 100, RED, 2.4)
    p.label(m, f"Angle = {ang:g}", RED, 14, dx=-140, dy=-14, bold=True)
    m = p.arc(P0, h, d, 140, PURPLE, 2.4)
    p.label(m, f"Inclination = {inc:g}", PURPLE, 14, dx=30, dy=60, bold=True)
    Pd = add(P0, mul(zr, -depth))
    p.line(Pd, P1, SOFT, 1.2, dash=(3, 3))
    p.arrow(add(P0, mul(zr, -4)), Pd, INK, 1.8, head=10)
    p.callout(add(P0, mul(zr, -depth * 0.7)), (440, 420), "Depth, square to face")
    p.callout(rings[0][4], (440, 95), f"Diameter = {dia:g}")
    p.text2((22, 18), "Angle from -X towards +Y; Inclination from the face", SOFT, 12)
    fig.save("btl_explain_cut_drill.png")


def figure_lap_slot():
    fig = Figure(1400, 560)
    L, H, W = 600.0, 200.0, 160.0
    pts = [(x, y, z) for x in (-60, L + 60) for y in (-40, H + 80) for z in (-40, W + 80)]

    # 1. Lap on RS 3 (Angle 90, Inclination 90)
    p = fig.panel(20, 20, 670, 520, "1. <Lap> on RS 3: a rectangular step")
    p.fit(pts, margin=60, top=40)
    rs3 = rs_frame(L, H, W, 3)
    o, xr, yr, zr = rs3
    sx, sy, ln, wd, dp = 220.0, 0.0, 180.0, W, 80.0
    corners = lambda zz: [rs_point(rs3, q) for q in ((sx, sy, zz), (sx + ln, sy, zz), (sx + ln, sy + wd, zz), (sx, sy + wd, zz))]
    top, bot = corners(0), corners(-dp)
    p.poly(p.face_quad(L, H, W, 3), WOOD_FILL, 110)
    p.poly(p.face_quad(L, H, W, 4), WOOD_FILL, 150)
    p.poly(p.face_quad(L, H, W, 6), WOOD_FILL, 120)
    for a, b in zip(range(4), [1, 2, 3, 0]):
        p.poly([top[a], top[b], bot[b], bot[a]], CUT_FILL, 70)
    p.poly(bot, CUT_FILL, 140, outline=BROWN, w=2.0)
    _refresh(p)
    p.box(L, H, W)
    p.polyline(top + [top[0]], BROWN, 2.2)
    for a, b in zip(top, bot):
        p.line(a, b, BROWN, 1.6)
    p.line(o, add(o, mul(xr, L)), BROWN, 3.0)
    p.triad(o, xr, yr, zr, 90, labels=("+X", "+Y", "+Z"), size=12, w=2.4)
    p.dim(o, top[0], "StartX", rs_vec(rs3, (0, -1, 0)), off=36)
    p.dim(top[0], top[1], "Length", rs_vec(rs3, (0, -1, 0)), off=36)
    p.dim(top[1], top[2], "Width", xr, off=40)
    p.dim(top[1], rs_point(rs3, (sx + ln, 0, -dp)), "Depth", add(xr, rs_vec(rs3, (0, -0.6, 0))), off=36)
    p.callout(mul(add(bot[0], bot[2]), 0.5), (410, 90), "FaceLimitedBottom = yes")
    p.text2((22, 18), "MachiningLimits says which of the 6 sides of the step are wood", SOFT, 12)

    # 2. Slot on RS 2 (back face): a thin kerf for a gusset
    p = fig.panel(710, 20, 670, 520, "2. <Slot>: a kerf of Length x Depth x Thickness")
    p.fit(pts, margin=60, top=40)
    rs6 = rs_frame(L, H, W, 6)
    p.poly(p.face_quad(L, H, W, 3), WOOD_FILL, 110)
    p.poly(p.face_quad(L, H, W, 4), WOOD_FILL, 150)
    p.poly(p.face_quad(L, H, W, 6), WOOD_FILL, 120)
    # an end slot: from the end face RS 6 into the beam, centred in the width
    t, ln, dp = 14.0, 260.0, H
    zc = W / 2
    s = [(L - ln, 0, zc - t / 2), (L, 0, zc - t / 2), (L, H, zc - t / 2), (L - ln, H, zc - t / 2)]
    s2 = [(q[0], q[1], zc + t / 2) for q in s]
    p.poly(s, CUT_FILL, 120, outline=BROWN, w=1.6)
    p.poly(s2, CUT_FILL, 160, outline=BROWN, w=2.0)
    _refresh(p)
    p.box(L, H, W)
    p.dim((L - ln, H, zc + t / 2), (L, H, zc + t / 2), "Length", (0, 1, 0), off=40)
    p.dim((L, 0, W), (L, H, W), "Depth", (1, 0, 0.3), off=44)
    p.callout((L, H, zc), (500, 80), f"Thickness = {t:g}")
    p.callout((L - ln, H * 0.4, zc + t / 2), (120, 420), "kerf through the full height")
    p.text2((22, 18), "Slots hold steel or timber gusset plates; dowels go through both", SOFT, 12)
    fig.save("btl_explain_lap_slot.png")


def figure_contours():
    fig = Figure(1400, 520)
    L, H, W = 400.0, 40.0, 300.0  # a plate: Height is the thickness
    pts = [(x, y, z) for x in (-40, L + 40) for y in (-20, H + 60) for z in (-40, W + 40)]
    rs3 = rs_frame(L, H, W, 3)
    o, xr, yr, zr = rs3

    def on3(q, zz=0.0):
        return rs_point(rs3, (q[0], q[1], zz))

    # 1. Outline + Aperture
    p = fig.panel(20, 20, 446, 480, "1. <Outline> + <Aperture>")
    p.fit(pts, margin=36, top=36)
    outline = [(0, 0), (260, 0), (260, 60), (320, 60), (320, 0), (400, 0), (400, 300), (0, 300)]
    ap = [(80, 120), (200, 120), (200, 220), (80, 220)]
    p.box(L, H, W, col=HIDDEN, w=1.0)
    p.poly([on3(q, -H) for q in outline], WOOD_FILL, 120)
    for a, b in zip(outline, outline[1:] + outline[:1]):
        p.poly([on3(a), on3(b), on3(b, -H), on3(a, -H)], WOOD_FILL, 90)
    p.poly([on3(q) for q in outline], WOOD_FILL, 170, outline=BROWN, w=2.4)
    p.poly([on3(q) for q in ap], BG, 255, outline=BROWN, w=2.4)
    _refresh(p)
    p.dot(on3(outline[0]), INK, 4)
    p.callout(on3(outline[0]), (40, 420), "<StartPoint>")
    p.callout(on3((290, 60)), (200, 400), "notch in the outline")
    p.callout(on3((140, 220)), (40, 70), "<Aperture>: window")
    p.triad(o, xr, yr, zr, 70, labels=("+X", "+Y", "+Z"), size=11, w=2.0)
    p.text2((16, 16), "Process=yes: cut through the part", SOFT, 12)

    # 2. DualContour
    p = fig.panel(477, 20, 446, 480, "2. <DualContour>: a bevelled edge")
    p.fit(pts, margin=36, top=36)
    top_c = [(40, 0), (360, 0), (360, 300), (40, 300)]
    bot_c = [(0, 0), (400, 0), (400, 300), (0, 300)]
    p.box(L, H, W, col=HIDDEN, w=1.0)
    p.poly([on3(q, -H) for q in bot_c], WOOD_FILL, 120, outline=PURPLE, w=2.2)
    p.poly([on3(q) for q in top_c], WOOD_FILL, 170, outline=BROWN, w=2.4)
    _refresh(p)
    for a, b in zip(top_c, bot_c):
        p.line(on3(a), on3(b, -H), SOFT, 1.4, dash=(4, 3))
    p.callout(on3((200, 0)), (200, 400), "<PrincipalContour>  Z = 0", BROWN)
    p.callout(on3((0, 150), -H), (20, 80), "<AssociatedContour>  Z = -H", PURPLE)
    p.callout(on3((40, 300)), (250, 140), "ruled faces = bevels")

    # 3. MillContour pocket with tool relief arcs
    p = fig.panel(934, 20, 446, 480, "3. <MillContour>: a blind pocket")
    p.fit(pts, margin=36, top=36)
    p.box(L, H, W, col=INK, w=1.2)
    p.poly(p.face_quad(L, H, W, 3), WOOD_FILL, 150)
    _refresh(p)
    r = 22.0
    x0, x1, y0, y1, dpt = 90.0, 320.0, 70.0, 240.0, 30.0
    loop = []
    for cx, cy, a0 in ((x0, y0, 180), (x1, y0, 270), (x1, y1, 0), (x0, y1, 90)):
        loop.append((cx, cy))
        # a dog-bone relief at every inside corner: a small circle past the corner on the bisector
    for zz, col, w in ((0.0, BROWN, 2.4), (-dpt, PURPLE, 1.8)):
        p.polyline([on3(q, zz) for q in loop + loop[:1]], col, w)
    for q in loop:
        p.line(on3(q), on3(q, -dpt), SOFT, 1.2)
        cx = q[0] + (r * 0.7 if q[0] == x0 else -r * 0.7)
        cy = q[1] + (r * 0.7 if q[1] == y0 else -r * 0.7)
        ring = [on3((cx + r * math.cos(t) - (r * 0.7 if q[0] == x0 else -r * 0.7) * 0.0, cy + r * math.sin(t))) for t in [2 * math.pi * k / 24 for k in range(25)]]
        p.polyline(ring, BROWN, 1.6)
    p.arrow(on3((x1, y1), 2), on3((x1, y1), -dpt), SOFT, 1.6, head=8)
    p.callout(on3((x1, y1), -dpt / 2), (200, 415), "Depth, DepthBounded=yes")
    p.callout(on3((x0, y0)), (20, 370), "<Arc> relief: R = tool/2 + margin")
    p.text2((16, 16), "<Arc>: start, PointOnArc, EndPoint", SOFT, 12)
    fig.save("btl_explain_contours.png")


def figure_surface_raw():
    fig = Figure(1400, 520)
    L, H, W = 600.0, 200.0, 160.0
    pts = [(x, y, z) for x in (-40, L + 40) for y in (-40, H + 80) for z in (-40, W + 40)]
    rs3 = rs_frame(L, H, W, 3)
    o, xr, yr, zr = rs3

    # 1. FreeSurface: a control net on RS 3, z <= 0 inside the wood
    p = fig.panel(20, 20, 670, 480, "1. <FreeSurface> on RS 3: NURBS (u, v) control net")
    p.fit(pts, margin=50, top=36)
    p.poly(p.face_quad(L, H, W, 4), WOOD_FILL, 120)
    p.poly(p.face_quad(L, H, W, 6), WOOD_FILL, 120)
    _refresh(p)
    p.box(L, H, W)
    cu, cv = 6, 3
    net = [[rs_point(rs3, (L * i / (cu - 1), W * j / (cv - 1), -110 * math.sin(math.pi * i / (cu - 1)) ** 2 * 0.9)) for i in range(cu)] for j in range(cv)]
    for row in net:
        p.polyline(row, BLUE, 1.6, dash=(5, 3))
    for i in range(cu):
        p.polyline([net[j][i] for j in range(cv)], BLUE, 1.6, dash=(5, 3))
    for row in net:
        for q in row:
            p.dot(q, BLUE, 3.5)
    p.triad(o, xr, yr, zr, 80, labels=("+X", "+Y", "+Z"), size=11, w=2.2)
    p.callout(net[0][0], (240, 80), "first ControlPoint: u = 0, v = 0")
    p.callout(net[0][3], (330, 420), "Z < 0: inside the wood")
    p.text2((16, 16), "points are listed v outer, u inner: CountU per row, CountV rows", SOFT, 12)

    # 2. Rawpart -> Part
    p = fig.panel(710, 20, 670, 480, "2. <Rawpart> mesh holds the <Part> cut from it")
    p.fit(pts, margin=50, top=36)
    # an irregular log around the box
    rings = []
    for i in range(9):
        x = -30 + (L + 60) * i / 8
        rr = 150 + 25 * math.sin(i * 1.3)
        ring = [(x, H / 2 + rr * 0.8 * math.sin(t) + 8 * math.sin(3 * t + i), W / 2 + rr * 0.75 * math.cos(t)) for t in [2 * math.pi * k / 20 for k in range(21)]]
        rings.append(ring)
    for ring in rings:
        p.polyline(ring, HIDDEN, 1.0)
    for k in range(0, 20, 2):
        p.polyline([ring[k] for ring in rings], HIDDEN, 1.0)
    p.poly(p.face_quad(L, H, W, 3), WOOD_FILL, 140)
    p.poly(p.face_quad(L, H, W, 4), WOOD_FILL, 170)
    p.poly(p.face_quad(L, H, W, 6), WOOD_FILL, 140)
    _refresh(p)
    p.box(L, H, W)
    p.callout(rings[2][5], (40, 80), "<Rawpart><Shape>: scanned blank")
    p.callout((L * 0.6, H, W * 0.5), (380, 420), "<Part> linked by <PartRef>")
    fig.save("btl_explain_surface_raw.png")


def main():
    figure_part()
    figure_sides()
    figure_cut_drill()
    figure_lap_slot()
    figure_contours()
    figure_surface_raw()


if __name__ == "__main__":
    main()
