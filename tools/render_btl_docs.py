"""Generates downloadable BTLx 2.2 (.btlx) files under docs/btl/, renders the BTLx coordinate-system &
reference-sides diagram (docs/images/btl/btl_reference_sides.png), and renders paired stored-geometry
(<stem>_stored.png: parsed directly from the .btlx XML file — <Part> stock boxes, PartRef RGB coordinate
triads, <Outline>/<Aperture> contours, <FreeSurface> NURBS grids, <JackRafterCut> cut planes, and brown
<Processings>) and machined-solid (<stem>.png: Stock ∩ Outlines − Processings) exact-BRep pictures under
docs/images/btl/ and docs/images/elements/.

    python3 tools/render_btl_docs.py [stem ...]
"""

import json
import os
import pathlib
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops, ImageDraw, ImageFont

WOOD = pathlib.Path(__file__).resolve().parents[1]

if "LAIKA_VIEWER_CLI" not in os.environ:
    for candidate in (
        WOOD.parent / "laika/laika_viewer/target/x86_64-unknown-linux-gnu/release/laika-viewer-cli",
        WOOD.parent / "laika/laika_viewer/target/release/laika-viewer-cli",
        pathlib.Path.home() / ".cache/wood-split/viewer_target/x86_64-unknown-linux-gnu/release/laika-viewer-cli",
        pathlib.Path.home() / "code/code_rust/laika/laika_viewer/target/x86_64-unknown-linux-gnu/release/laika-viewer-cli",
    ):
        if candidate.exists():
            os.environ["LAIKA_VIEWER_CLI"] = str(candidate)
            break

sys.path.insert(0, str(WOOD / "tools"))
import render_joint_library_gifs as library  # noqa: E402

if not library.PYTHON.exists():
    for py_cand in (
        pathlib.Path.home() / "code/code_cpp/wood_research/laika/laika_py/.venv/bin/python",
        pathlib.Path.home() / "code/code_rust/laika/laika_py/.venv/bin/python",
        pathlib.Path.home() / ".cache/wood-split/laika/laika_py/.venv/bin/python",
    ):
        if py_cand.exists():
            library.PYTHON = py_cand
            break


BTL_PREPARE = r"""
import json, math, sys, xml.etree.ElementTree as ET
from laika_py.session import Session
from laika_py.xform import Xform
from laika_py.color import Color
from laika_py.line import Line
from laika_py.polyline import Polyline
from laika_py.point import Point
from laika_py.brep import BRep
from laika_py.mesh import Mesh
from laika_py.element import Element

machined_path, stored_path, btlx_path, plan_path, out = sys.argv[1:6]
plan = json.load(open(plan_path))
parts_set = set(plan.get("parts", []))
has_stored = bool(btlx_path)

BROWN = Color(0.4196, 0.2667, 0.1373, 1.0)
DARK_BROWN = Color(0.36, 0.20, 0.07, 1.0)
GREY = Color(0.55, 0.55, 0.55, 1.0)
BOX_WIRE = Color(0.32, 0.34, 0.37, 1.0)
RED_X = Color(0.83, 0.16, 0.15, 1.0)
GREEN_Y = Color(0.12, 0.58, 0.23, 1.0)
BLUE_Z = Color(0.13, 0.39, 0.83, 1.0)
NURBS_BLUE = Color(0.17, 0.43, 0.78, 1.0)
TEXT_COL = Color(0.28, 0.26, 0.24, 1.0)
URP_COL = Color(0.52, 0.22, 0.65, 1.0)

# Minimal 3D vector stroke glyphs (normalized [0..0.75] x [0..1.0])
GLYPHS = {
    "X": [[(0, 0), (0.7, 1)], [(0, 1), (0.7, 0)]],
    "Y": [[(0, 1), (0.35, 0.5), (0.35, 0)], [(0.7, 1), (0.35, 0.5)]],
    "Z": [[(0, 1), (0.7, 1), (0, 0), (0.7, 0)]],
    "R": [[(0, 0), (0, 1), (0.55, 1), (0.7, 0.82), (0.55, 0.55), (0, 0.55)], [(0.38, 0.55), (0.7, 0)]],
    "S": [[(0.68, 0.88), (0.5, 1), (0.15, 1), (0, 0.82), (0.15, 0.55), (0.55, 0.45), (0.7, 0.22), (0.52, 0), (0.15, 0), (0, 0.15)]],
    "D": [[(0, 0), (0, 1), (0.45, 1), (0.7, 0.75), (0.7, 0.25), (0.45, 0), (0, 0)]],
    "E": [[(0.68, 1), (0, 1), (0, 0), (0.68, 0)], [(0, 0.5), (0.52, 0.5)]],
    "P": [[(0, 0), (0, 1), (0.55, 1), (0.7, 0.8), (0.55, 0.52), (0, 0.52)]],
    "T": [[(0, 1), (0.72, 1)], [(0.36, 1), (0.36, 0)]],
    "H": [[(0, 0), (0, 1)], [(0.7, 0), (0.7, 1)], [(0, 0.5), (0.7, 0.5)]],
    "L": [[(0, 1), (0, 0), (0.68, 0)]],
    "W": [[(0, 1), (0.18, 0), (0.38, 0.65), (0.58, 0), (0.76, 1)]],
    "#": [[(0.18, 0), (0.26, 1)], [(0.48, 0), (0.56, 1)], [(0.05, 0.33), (0.7, 0.33)], [(0.05, 0.67), (0.7, 0.67)]],
    "0": [[(0.15, 0), (0.55, 0), (0.7, 0.2), (0.7, 0.8), (0.55, 1), (0.15, 1), (0, 0.8), (0, 0.2), (0.15, 0)]],
    "1": [[(0.15, 0.8), (0.38, 1), (0.38, 0)], [(0.15, 0), (0.6, 0)]],
    "2": [[(0.05, 0.8), (0.2, 1), (0.55, 1), (0.7, 0.8), (0.7, 0.6), (0, 0), (0.7, 0)]],
    "3": [[(0.05, 0.85), (0.2, 1), (0.55, 1), (0.68, 0.8), (0.5, 0.52), (0.25, 0.52)], [(0.5, 0.52), (0.7, 0.25), (0.55, 0), (0.18, 0), (0.03, 0.15)]],
    "4": [[(0.52, 0), (0.52, 1), (0, 0.32), (0.72, 0.32)]],
    "5": [[(0.68, 1), (0.08, 1), (0.05, 0.55), (0.52, 0.55), (0.7, 0.35), (0.55, 0), (0.15, 0), (0.02, 0.15)]],
    "6": [[(0.62, 0.88), (0.45, 1), (0.15, 1), (0, 0.7), (0, 0.2), (0.15, 0), (0.55, 0), (0.7, 0.22), (0.55, 0.5), (0.15, 0.5), (0, 0.35)]],
    "-": [[(0.1, 0.5), (0.6, 0.5)]],
    "_": [[(0, 0), (0.72, 0)]],
    "(": [[(0.5, 1), (0.22, 0.7), (0.22, 0.3), (0.5, 0)]],
    ")": [[(0.2, 1), (0.48, 0.7), (0.48, 0.3), (0.2, 0)]],
    ",": [[(0.35, 0.15), (0.22, -0.15)]],
}

def v_add(a, b): return (a[0]+b[0], a[1]+b[1], a[2]+b[2])
def v_sub(a, b): return (a[0]-b[0], a[1]-b[1], a[2]-b[2])
def v_mul(a, s): return (a[0]*s, a[1]*s, a[2]*s)
def v_dot(a, b): return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]
def v_cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def v_len(a): return math.sqrt(max(0.0, v_dot(a, a)))
def v_norm(a):
    l = v_len(a)
    return (a[0]/l, a[1]/l, a[2]/l) if l > 1e-12 else (1.0, 0.0, 0.0)

def make_frame(origin, x_vec, y_vec):
    ex = v_norm(x_vec)
    yv = v_sub(y_vec, v_mul(ex, v_dot(y_vec, ex)))
    if v_len(yv) <= 1e-9:
        yv = (0.0, 1.0, 0.0) if abs(ex[1]) < 0.9 else (0.0, 0.0, 1.0)
        yv = v_sub(yv, v_mul(ex, v_dot(yv, ex)))
    ey = v_norm(yv)
    ez = v_norm(v_cross(ex, ey))
    return (origin, ex, ey, ez)

def from_local(frame, pt):
    o, ex, ey, ez = frame
    return v_add(o, v_add(v_mul(ex, pt[0]), v_add(v_mul(ey, pt[1]), v_mul(ez, pt[2]))))

def from_local_vec(frame, vec):
    _, ex, ey, ez = frame
    return v_add(v_mul(ex, vec[0]), v_add(v_mul(ey, vec[1]), v_mul(ez, vec[2])))

def rs_frame_in_part(L, H, W, side):
    if side == 1: return make_frame((0.0, 0.0, 0.0), (1.0, 0.0, 0.0), (0.0, 0.0, 1.0))
    if side == 2: return make_frame((0.0, H, 0.0),   (1.0, 0.0, 0.0), (0.0, -1.0, 0.0))
    if side == 3: return make_frame((0.0, H, W),     (1.0, 0.0, 0.0), (0.0, 0.0, -1.0))
    if side == 4: return make_frame((0.0, 0.0, W),   (1.0, 0.0, 0.0), (0.0, 1.0, 0.0))
    if side == 5: return make_frame((0.0, 0.0, 0.0), (0.0, 0.0, 1.0), (0.0, 1.0, 0.0))
    if side == 6: return make_frame((L, H, 0.0),     (0.0, 0.0, 1.0), (0.0, -1.0, 0.0))
    return make_frame((0.0, H, W), (1.0, 0.0, 0.0), (0.0, 0.0, -1.0))

def draw_stroke_text(sess, text, origin, u_dir, v_dir, height, color, width=2.4):
    cursor = 0.0
    for ch in text.upper():
        if ch == " ":
            cursor += 0.55 * height
            continue
        strokes = GLYPHS.get(ch)
        if strokes:
            for st in strokes:
                pts = [Point(*v_add(origin, v_add(v_mul(u_dir, cursor + gx * height), v_mul(v_dir, gy * height)))) for gx, gy in st]
                if len(pts) == 2:
                    ln = Line.from_points(pts[0], pts[1])
                    ln.linecolor = color
                    ln.width = width
                    sess.add_line(ln, None)
                elif len(pts) > 2:
                    pl = Polyline(pts)
                    pl.linecolor = color
                    pl.width = width
                    sess.add_polyline(pl, None)
        cursor += 0.95 * height

def add_triad(sess, origin, ex, ey, ez, axis_len, width=4.0, label_prefix=""):
    # Billboard labels toward the isometric camera (-X, -Y, +Z) with Z-world up so X, Y, Z are always horizontal & upright!
    u_lbl = v_norm((1.0, -1.0, 0.0))
    v_lbl = v_norm((0.40, 0.40, 1.0))
    for vec, col, axis_ch in ((ex, RED_X, "X"), (ey, GREEN_Y, "Y"), (ez, BLUE_Z, "Z")):
        tip = v_add(origin, v_mul(vec, axis_len))
        ln = Line.from_points(Point(*origin), Point(*tip))
        ln.linecolor = col
        ln.width = width
        ln.arrowhead = 2
        sess.add_line(ln, None)
        ch_h = max(10.0, 0.21 * axis_len)
        lbl_o = v_add(tip, v_add(v_mul(vec, 0.12 * axis_len), v_add(v_mul(u_lbl, -0.35 * ch_h), v_mul(v_lbl, -0.35 * ch_h))))
        draw_stroke_text(sess, label_prefix + axis_ch, lbl_o, u_lbl, v_lbl, ch_h, col, max(2.3, width * 0.65))

def sample_arc_3pt(p0, pm, p1, steps=20):
    u = v_sub(pm, p0)
    v = v_sub(p1, p0)
    w = v_cross(u, v)
    w2 = v_dot(w, w)
    if w2 < 1e-10:
        return [p0, p1]
    u2 = v_dot(u, u)
    v2 = v_dot(v, v)
    c_rel = v_mul(v_cross(w, v_sub(v_mul(u, v2), v_mul(v, u2))), 1.0 / (2.0 * w2))
    center = v_add(p0, c_rel)
    r0 = v_sub(p0, center)
    rad = v_len(r0)
    if rad < 1e-8:
        return [p0, p1]
    e1 = v_norm(r0)
    n_hat = v_norm(w)
    e2 = v_cross(n_hat, e1)
    def ang_of(pt):
        d = v_sub(pt, center)
        a = math.atan2(v_dot(d, e2), v_dot(d, e1))
        return a + 2.0 * math.pi if a < 0.0 else a
    am = ang_of(pm)
    a1 = ang_of(p1)
    if a1 < 1e-9:
        a1 = 2.0 * math.pi
    if am > a1:
        a1 -= 2.0 * math.pi
    out = []
    for k in range(steps + 1):
        th = a1 * (k / steps)
        out.append(v_add(center, v_add(v_mul(e1, rad * math.cos(th)), v_mul(e2, rad * math.sin(th)))))
    return out

def parse_simple_contour(elem, ns):
    sp = elem.find("b:StartPoint", ns)
    if sp is None:
        return [], []
    cur = (float(sp.attrib.get("X", 0)), float(sp.attrib.get("Y", 0)), float(sp.attrib.get("Z", 0)))
    pts = [cur]
    verts = [cur]
    for child in elem:
        tag = child.tag.split("}")[-1]
        if tag == "Line":
            ep = child.find("b:EndPoint", ns)
            nxt = (float(ep.attrib.get("X", 0)), float(ep.attrib.get("Y", 0)), float(ep.attrib.get("Z", 0)))
            pts.append(nxt)
            verts.append(nxt)
            cur = nxt
        elif tag == "Arc":
            ep = child.find("b:EndPoint", ns)
            pa = child.find("b:PointOnArc", ns)
            nxt = (float(ep.attrib.get("X", 0)), float(ep.attrib.get("Y", 0)), float(ep.attrib.get("Z", 0)))
            mid = (float(pa.attrib.get("X", 0)), float(pa.attrib.get("Y", 0)), float(pa.attrib.get("Z", 0)))
            for q in sample_arc_3pt(cur, mid, nxt, 18)[1:]:
                pts.append(q)
            verts.append(nxt)
            cur = nxt
    if len(pts) >= 3 and v_len(v_sub(pts[0], pts[-1])) > 1e-4:
        pts.append(pts[0])
    return pts, verts

def bspline_basis(i, p, u, knots):
    if p == 0:
        if (knots[i] <= u < knots[i + 1]) or (abs(u - knots[-1]) < 1e-12 and abs(u - knots[i + 1]) < 1e-12 and knots[i] < knots[i + 1]):
            return 1.0
        return 0.0
    d1 = knots[i + p] - knots[i]
    d2 = knots[i + p + 1] - knots[i + 1]
    t1 = ((u - knots[i]) / d1) * bspline_basis(i, p - 1, u, knots) if d1 > 1e-12 else 0.0
    t2 = ((knots[i + p + 1] - u) / d2) * bspline_basis(i + 1, p - 1, u, knots) if d2 > 1e-12 else 0.0
    return t1 + t2

def eval_nurbs_surface(deg_u, deg_v, cnt_u, cnt_v, knots_u, knots_v, cps, u, v):
    bu = [bspline_basis(i, deg_u, u, knots_u) for i in range(cnt_u)]
    bv = [bspline_basis(j, deg_v, v, knots_v) for j in range(cnt_v)]
    wx = wy = wz = wsum = 0.0
    for i in range(cnt_u):
        if bu[i] == 0.0: continue
        for j in range(cnt_v):
            if bv[j] == 0.0: continue
            x, y, z, w = cps[j * cnt_u + i]
            nij = bu[i] * bv[j] * w
            wx += nij * x; wy += nij * y; wz += nij * z; wsum += nij
    if abs(wsum) <= 1e-12:
        return (0.0, 0.0, 0.0)
    return (wx / wsum, wy / wsum, wz / wsum)

def clip_plane_to_box(L, H, W, p0, n_vec):
    # Intersect plane (p - p0).n = 0 with the 12 edges of [0,L]x[0,H]x[0,W]
    corners = [
        (0.0,0.0,0.0),(L,0.0,0.0),(L,H,0.0),(0.0,H,0.0),
        (0.0,0.0,W),(L,0.0,W),(L,H,W),(0.0,H,W),
    ]
    edges = [(0,1),(1,2),(2,3),(3,0),(4,5),(5,6),(6,7),(7,4),(0,4),(1,5),(2,6),(3,7)]
    hits = []
    for ia, ib in edges:
        a, b = corners[ia], corners[ib]
        da = v_dot(v_sub(a, p0), n_vec)
        db = v_dot(v_sub(b, p0), n_vec)
        if abs(da) <= 1e-5:
            hits.append(a)
        if abs(db) <= 1e-5:
            hits.append(b)
        if (da < -1e-5 and db > 1e-5) or (da > 1e-5 and db < -1e-5):
            t = da / (da - db)
            hits.append(v_add(a, v_mul(v_sub(b, a), t)))
    uniq = []
    for h in hits:
        if not any(v_len(v_sub(h, u)) < 1e-2 for u in uniq):
            uniq.append(h)
    if len(uniq) < 3:
        return []
    cx = sum(p[0] for p in uniq) / len(uniq)
    cy = sum(p[1] for p in uniq) / len(uniq)
    cz = sum(p[2] for p in uniq) / len(uniq)
    cen = (cx, cy, cz)
    n_u = v_norm(n_vec)
    ref = (1.0, 0.0, 0.0) if abs(n_u[0]) < 0.9 else (0.0, 1.0, 0.0)
    ux = v_norm(v_cross(ref, n_u))
    uy = v_cross(n_u, ux)
    uniq.sort(key=lambda p: math.atan2(v_dot(v_sub(p, cen), uy), v_dot(v_sub(p, cen), ux)))
    return uniq

def add_geom_element(sess, geom, name):
    el = Element()
    el.name = name
    el.set_geometry(geom)
    sess.add_element(el, None)
    return el

def make_prism_geom(loop_bot_w, loop_top_w):
    if len(loop_bot_w) < 4 or len(loop_bot_w) != len(loop_top_w):
        return None
    rb = list(loop_bot_w[:-1]) if v_len(v_sub(loop_bot_w[0], loop_bot_w[-1])) < 1e-4 else list(loop_bot_w)
    rt = list(loop_top_w[:-1]) if v_len(v_sub(loop_top_w[0], loop_top_w[-1])) < 1e-4 else list(loop_top_w)
    n = len(rb)
    if n < 3 or len(rt) != n:
        return None
    try:
        polys = [
            [Point(*p) for p in reversed(rb)],
            [Point(*p) for p in rt],
        ]
        for i in range(n):
            j = (i + 1) % n
            polys.append([Point(*rb[i]), Point(*rb[j]), Point(*rt[j]), Point(*rt[i])])
        m = Mesh.from_polylines(polys)
        m.orient_outward()
        return m if m.number_of_faces() > 0 else None
    except Exception:
        return None

def flatten_session(path):
    s = Session.pb_load(path)
    for edge in list(s.interactions):
        s.interactions[edge] = []
    for obj in list(s.objects.lines) + list(s.objects.planes) + list(s.objects.polylines) + list(s.objects.pointclouds):
        s.remove_object(obj.guid)
    worlds = {el.guid: s.world_xform(el.guid) for el in list(s.objects.elements)}
    for el in list(s.objects.elements):
        el.set_features([])
        w = worlds.get(el.guid)
        if w is not None:
            el.place(w)
            s.remove_xform(el.guid)
    return s

s_mach = flatten_session(machined_path)
s_cpp_stor = flatten_session(stored_path) if stored_path else None

def session_bounds(sess_list):
    low, high = [1e18] * 3, [-1e18] * 3
    for sess in sess_list:
        for el in list(sess.objects.elements):
            for c in el.aabb.get_corners():
                for k in range(3):
                    low[k] = min(low[k], c[k])
                    high[k] = max(high[k], c[k])
        for ln in list(sess.objects.lines):
            for pt in (ln.start(), ln.end()):
                for k in range(3):
                    low[k] = min(low[k], pt[k])
                    high[k] = max(high[k], pt[k])
        for pl in list(sess.objects.polylines):
            for pt in pl.get_points():
                for k in range(3):
                    low[k] = min(low[k], pt[k])
                    high[k] = max(high[k], pt[k])
    return low, high

def add_bounds_marks(sess, low, high):
    for a, b in ((low, [low[0] + 0.5, low[1], low[2]]), (high, [high[0] - 0.5, high[1], high[2]])):
        mark = Line.from_points(Point(*a), Point(*b))
        mark.linecolor = Color(0.969, 0.969, 0.969, 1.0)
        sess.add_line(mark, None)

# 1. Machined passes
m_low, m_high = session_bounds([s_mach])
m_shift = [-(a + b) / 2.0 for a, b in zip(m_low, m_high)]
m_low_s = [a + d for a, d in zip(m_low, m_shift)]
m_high_s = [b + d for b, d in zip(m_high, m_shift)]
m_shift_xf = Xform.translation(*m_shift)

m_xray = Session.pb_loads(s_mach.pb_dumps())
for el in list(m_xray.objects.elements):
    m_xray.set_xform(el.guid, m_shift_xf)
    m_xray.set_node_color(m_xray.get_node(el.guid), None)
add_bounds_marks(m_xray, m_low_s, m_high_s)
p_m_xray = f"{out}/mach_xray.pb"
m_xray.pb_dump(p_m_xray)

m_solid = Session.pb_loads(s_mach.pb_dumps())
has_brown = False
for el in list(m_solid.objects.elements):
    m_solid.set_xform(el.guid, m_shift_xf)
    is_conn = el.name in parts_set
    has_brown = has_brown or is_conn
    m_solid.set_node_color(m_solid.get_node(el.guid), BROWN if is_conn else GREY)
add_bounds_marks(m_solid, m_low_s, m_high_s)
p_m_solid = f"{out}/mach_solid.pb"
m_solid.pb_dump(p_m_solid)

res = {
    "mach_xray": p_m_xray,
    "mach_solid": p_m_solid,
    "has_brown": has_brown,
    "target": [0.0, 0.0, 0.0],
}

# 2. Literal BTLx XML Stored passes (<Part> boxes + PartRef RGB triads + <Outlines> + <FreeSurface> + <Processings>)
if has_stored:
    ns = {"b": "https://www.design2machine.com"}
    root = ET.parse(btlx_path).getroot()
    raw_part_guids = set()
    for rp in root.findall(".//b:Rawpart", ns):
        for pref in rp.findall(".//b:PartRef", ns):
            if "GUID" in pref.attrib:
                raw_part_guids.add(pref.attrib["GUID"])

    st_stock = Session()
    st_cuts = Session()
    st_lines = Session()
    has_cuts = False

    # Map C++ stored elements by name for exact Rawpart / complex curved BRep reuse when appropriate
    cpp_stocks = {}
    if s_cpp_stor is not None:
        for el in list(s_cpp_stor.objects.elements):
            if not el.name.startswith("btl_cut_"):
                cpp_stocks[el.name] = el

    for pt_el in root.findall(".//b:Part", ns):
        des = pt_el.attrib.get("Designation", "part")
        L = float(pt_el.attrib.get("Length", 100.0))
        H = float(pt_el.attrib.get("Height", 100.0))
        W = float(pt_el.attrib.get("Width", 100.0))
        trs = pt_el.findall("b:Transformations/b:Transformation", ns)
        if not trs:
            continue

        user_planes = {}
        for urp in pt_el.findall("b:UserReferencePlanes/b:UserReferencePlane", ns):
            uid = int(urp.attrib["ID"])
            pos = urp.find("b:Position", ns)
            rp_pt = pos.find("b:ReferencePoint", ns)
            xv_pt = pos.find("b:XVector", ns)
            yv_pt = pos.find("b:YVector", ns)
            user_planes[uid] = make_frame(
                (float(rp_pt.attrib["X"]), float(rp_pt.attrib["Y"]), float(rp_pt.attrib["Z"])),
                (float(xv_pt.attrib["X"]), float(xv_pt.attrib["Y"]), float(xv_pt.attrib["Z"])),
                (float(yv_pt.attrib["X"]), float(yv_pt.attrib["Y"]), float(yv_pt.attrib["Z"])),
            )

        def resolve_plane(pid):
            if pid in user_planes:
                return user_planes[pid]
            return rs_frame_in_part(L, H, W, pid)

        for tr in trs:
            tr_guid = tr.attrib.get("GUID", "")
            pos = tr.find("b:Position", ns)
            rp_pt = pos.find("b:ReferencePoint", ns)
            xv_pt = pos.find("b:XVector", ns)
            yv_pt = pos.find("b:YVector", ns)
            part_frame = make_frame(
                (float(rp_pt.attrib["X"]), float(rp_pt.attrib["Y"]), float(rp_pt.attrib["Z"])),
                (float(xv_pt.attrib["X"]), float(xv_pt.attrib["Y"]), float(xv_pt.attrib["Z"])),
                (float(yv_pt.attrib["X"]), float(yv_pt.attrib["Y"]), float(yv_pt.attrib["Z"])),
            )
            p2w = lambda p, pf=part_frame: from_local(pf, p)
            p2w_v = lambda v, pf=part_frame: from_local_vec(pf, v)

            # A. Stock Blank: Rawpart mesh if linked to <Rawpart>, otherwise the literal [0,L]x[0,H]x[0,W] <Part> box!
            box_bot = [p2w((0,0,0)), p2w((L,0,0)), p2w((L,0,W)), p2w((0,0,W)), p2w((0,0,0))]
            box_top = [p2w((0,H,0)), p2w((L,H,0)), p2w((L,H,W)), p2w((0,H,W)), p2w((0,H,0))]
            if tr_guid in raw_part_guids and des in cpp_stocks:
                dup = cpp_stocks[des].duplicate()
                st_stock.add_element(dup, None)
            else:
                br_box = make_prism_geom(box_bot, box_top)
                if br_box is not None:
                    add_geom_element(st_stock, br_box, des)

            # Always draw crisp [0,L]x[0,H]x[0,W] <Part> stock-box edges
            bc = [
                p2w((0,0,0)), p2w((L,0,0)), p2w((L,H,0)), p2w((0,H,0)),
                p2w((0,0,W)), p2w((L,0,W)), p2w((L,H,W)), p2w((0,H,W)),
            ]
            for ia, ib in ((0,1),(1,2),(2,3),(3,0),(4,5),(5,6),(6,7),(7,4),(0,4),(1,5),(2,6),(3,7)):
                ln = Line.from_points(Point(*bc[ia]), Point(*bc[ib]))
                ln.linecolor = BOX_WIRE
                ln.width = 1.4
                if tr_guid in raw_part_guids:
                    ln.dash = [10.0, 7.0]
                st_lines.add_line(ln, None)

            # B. PartRef Coordinate Triad (+X=Length Red, +Y=Height Green, +Z=Width Blue) at <ReferencePoint>
            triad_len = max(36.0, min(115.0, 0.24 * max(L, H, W)))
            add_triad(st_lines, part_frame[0], part_frame[1], part_frame[2], part_frame[3], triad_len, width=3.8)

            # Helper to draw Contour / DualContour curves (and optional prism)
            def emit_contour_entity(holder_el, rp_id, default_depth, fill_volume):
                global has_cuts
                rp_f = resolve_plane(rp_id)
                rp2w = lambda p: p2w(from_local(rp_f, p))
                dc = holder_el.find("b:DualContour", ns)
                sc = holder_el.find("b:Contour", ns)
                if dc is not None:
                    pc_pts, pc_verts = parse_simple_contour(dc.find("b:PrincipalContour", ns), ns)
                    ac_pts, ac_verts = parse_simple_contour(dc.find("b:AssociatedContour", ns), ns)
                elif sc is not None:
                    d_val = float(sc.attrib.get("Depth", default_depth))
                    pc_pts, pc_verts = parse_simple_contour(sc, ns)
                    ac_pts = [(p[0], p[1], p[2] - d_val) for p in pc_pts]
                    ac_verts = [(p[0], p[1], p[2] - d_val) for p in pc_verts]
                else:
                    return

                if len(pc_pts) >= 3:
                    pl_t = Polyline([Point(*rp2w(p)) for p in pc_pts])
                    pl_t.linecolor = DARK_BROWN
                    pl_t.width = 3.5
                    st_lines.add_polyline(pl_t, None)
                if len(ac_pts) >= 3:
                    pl_b = Polyline([Point(*rp2w(p)) for p in ac_pts])
                    pl_b.linecolor = DARK_BROWN
                    pl_b.width = 2.6
                    st_lines.add_polyline(pl_b, None)
                if len(pc_verts) == len(ac_verts):
                    for vt, vb in zip(pc_verts, ac_verts):
                        if v_len(v_sub(vt, vb)) > 1e-3:
                            rl = Line.from_points(Point(*rp2w(vt)), Point(*rp2w(vb)))
                            rl.linecolor = DARK_BROWN
                            rl.width = 1.5
                            st_lines.add_line(rl, None)

                if fill_volume and len(pc_pts) >= 4 and len(pc_pts) == len(ac_pts):
                    br_p = make_prism_geom([rp2w(p) for p in ac_pts], [rp2w(p) for p in pc_pts])
                    if br_p is not None:
                        add_geom_element(st_cuts, br_p, f"btl_cut_{des}")
                        has_cuts = True

            # C. <Outlines><Outline> and <Apertures><Aperture>
            for outl in pt_el.findall("b:Outlines/b:Outline", ns):
                rp_id = int(outl.attrib.get("ReferencePlaneID", 3))
                def_d = L if rp_id in (5, 6) else (H if rp_id in (1, 3) else W)
                emit_contour_entity(outl, rp_id, def_d, fill_volume=False)
                for ap in outl.findall("b:Apertures/b:Aperture", ns):
                    emit_contour_entity(ap, rp_id, def_d, fill_volume=True)

            # D. <Processings>
            for pr in pt_el.findall("b:Processings/*", ns):
                if pr.attrib.get("Process", "yes") == "no":
                    continue
                tag = pr.tag.split("}")[-1]
                rp_id = int(pr.attrib.get("ReferencePlaneID", 3))
                rp_f = resolve_plane(rp_id)
                rp2w = lambda p, rf=rp_f: p2w(from_local(rf, p))

                if tag == "JackRafterCut":
                    ori_start = (pr.findtext("b:Orientation", "end", ns).strip() == "start")
                    sx = float(pr.findtext("b:StartX", "0", ns))
                    sy = float(pr.findtext("b:StartY", "0", ns))
                    sd = float(pr.findtext("b:StartDepth", "0", ns))
                    ang = math.radians(float(pr.findtext("b:Angle", "90", ns)))
                    inc = math.radians(float(pr.findtext("b:Inclination", "90", ns)))
                    p0_part = from_local(rp_f, (sx, sy, -sd))
                    e_edge = (math.cos(ang), math.sin(ang), 0.0)
                    t_perp = (-math.sin(ang), math.cos(ang), 0.0) if ori_start else (math.sin(ang), -math.cos(ang), 0.0)
                    e_inc = (t_perp[0] * math.cos(inc), t_perp[1] * math.cos(inc), -math.sin(inc))
                    n_rs = v_norm(v_cross(e_edge, e_inc))
                    if v_dot(n_rs, t_perp) < 0.0:
                        n_rs = v_mul(n_rs, -1.0)
                    n_part = v_norm(from_local_vec(rp_f, n_rs))
                    poly_p = clip_plane_to_box(L, H, W, p0_part, n_part)
                    if len(poly_p) >= 3:
                        # Outline of exact intersection with [0,L]x[0,H]x[0,W]
                        closed_w = [p2w(p) for p in (poly_p + [poly_p[0]])]
                        pl_cut = Polyline([Point(*p) for p in closed_w])
                        pl_cut.linecolor = DARK_BROWN
                        pl_cut.width = 3.2
                        st_lines.add_polyline(pl_cut, None)
                        # Expanded thin planar cut sheet so it visibly reads as a BTLx cutting plane!
                        cx = sum(p[0] for p in poly_p) / len(poly_p)
                        cy = sum(p[1] for p in poly_p) / len(poly_p)
                        cz = sum(p[2] for p in poly_p) / len(poly_p)
                        cen = (cx, cy, cz)
                        exp_p = [v_add(cen, v_mul(v_sub(p, cen), 1.10)) for p in poly_p]
                        exp_p.append(exp_p[0])
                        nw = p2w_v(n_part)
                        sheet_b = [v_sub(p2w(p), v_mul(nw, 0.5)) for p in exp_p]
                        sheet_t = [v_add(p2w(p), v_mul(nw, 0.5)) for p in exp_p]
                        br_s = make_prism_geom(sheet_b, sheet_t)
                        if br_s is not None:
                            add_geom_element(st_cuts, br_s, f"btl_cut_{des}")
                            has_cuts = True

                elif tag == "Drilling":
                    sx = float(pr.findtext("b:StartX", "0", ns))
                    sy = float(pr.findtext("b:StartY", "0", ns))
                    ang = math.radians(float(pr.findtext("b:Angle", "0", ns)))
                    inc = math.radians(float(pr.findtext("b:Inclination", "90", ns)))
                    d_lim = (pr.findtext("b:DepthLimited", "yes", ns).strip() == "yes")
                    dep = float(pr.findtext("b:Depth", "50", ns))
                    diam = float(pr.findtext("b:Diameter", "12", ns))
                    rad = 0.5 * diam
                    h_rs = (-math.cos(ang), math.sin(ang), 0.0)
                    d_rs = v_norm((h_rs[0]*math.cos(inc), h_rs[1]*math.cos(inc), -math.sin(inc)))
                    p0_p = from_local(rp_f, (sx, sy, 0.0))
                    d_p = v_norm(from_local_vec(rp_f, d_rs))
                    t_near, t_far = 0.0, math.sqrt(L*L + H*H + W*W)
                    hit = True
                    for k, bmax in enumerate((L, H, W)):
                        if abs(d_p[k]) <= 1e-8:
                            if p0_p[k] < -1.0 or p0_p[k] > bmax + 1.0:
                                hit = False; break
                        else:
                            t1 = (0.0 - p0_p[k]) / d_p[k]
                            t2 = (bmax - p0_p[k]) / d_p[k]
                            if t1 > t2: t1, t2 = t2, t1
                            t_near = max(t_near, t1); t_far = min(t_far, t2)
                    t_end = min(t_far, dep / max(1e-3, math.sin(inc))) if d_lim else t_far
                    if hit and t_end > t_near + 0.2 and rad > 0.0:
                        a_w = p2w(v_add(p0_p, v_mul(d_p, t_near)))
                        b_w = p2w(v_add(p0_p, v_mul(d_p, t_end)))
                        dw = v_norm(v_sub(b_w, a_w))
                        ref = (1.0, 0.0, 0.0) if abs(dw[0]) < 0.9 else (0.0, 1.0, 0.0)
                        u1 = v_norm(v_cross(ref, dw))
                        u2 = v_cross(dw, u1)
                        c_bot, c_top = [], []
                        for s_i in range(25):
                            th = 2.0 * math.pi * (s_i / 24.0)
                            off = v_add(v_mul(u1, rad * math.cos(th)), v_mul(u2, rad * math.sin(th)))
                            c_bot.append(v_add(a_w, off))
                            c_top.append(v_add(b_w, off))
                        br_c = make_prism_geom(c_bot, c_top)
                        if br_c is not None:
                            add_geom_element(st_cuts, br_c, f"btl_cut_{des}")
                            has_cuts = True
                        pl_ring = Polyline([Point(*p) for p in c_bot])
                        pl_ring.linecolor = DARK_BROWN
                        pl_ring.width = 2.4
                        st_lines.add_polyline(pl_ring, None)

                elif tag in ("Lap", "Slot"):
                    sx = float(pr.findtext("b:StartX", "0", ns))
                    sy = float(pr.findtext("b:StartY", "0", ns))
                    ln_v = float(pr.findtext("b:Length", "50", ns))
                    dep = float(pr.findtext("b:Depth", "50", ns))
                    if tag == "Lap":
                        wd = float(pr.findtext("b:Width", "50", ns))
                        y0, y1 = sy, sy + wd
                    else:
                        thk = float(pr.findtext("b:Thickness", "12", ns))
                        y0, y1 = sy - 0.5 * thk, sy + 0.5 * thk
                    x0, x1 = sx, sx + ln_v
                    top_r = [rp2w((x0,y0,0)), rp2w((x1,y0,0)), rp2w((x1,y1,0)), rp2w((x0,y1,0)), rp2w((x0,y0,0))]
                    bot_r = [rp2w((x0,y0,-dep)), rp2w((x1,y0,-dep)), rp2w((x1,y1,-dep)), rp2w((x0,y1,-dep)), rp2w((x0,y0,-dep))]
                    br_l = make_prism_geom(bot_r, top_r)
                    if br_l is not None:
                        add_geom_element(st_cuts, br_l, f"btl_cut_{des}")
                        has_cuts = True
                    pl_l = Polyline([Point(*p) for p in top_r])
                    pl_l.linecolor = DARK_BROWN
                    pl_l.width = 2.8
                    st_lines.add_polyline(pl_l, None)

                elif tag in ("MillContour", "FreeContour", "SawContour"):
                    emit_contour_entity(pr, rp_id, H, fill_volume=True)

                elif tag == "FreeSurface":
                    srf = pr.find("b:Surface", ns)
                    if srf is not None:
                        du = int(srf.attrib["DegreeU"]); dv = int(srf.attrib["DegreeV"])
                        cu = int(srf.attrib["CountU"]);  cv = int(srf.attrib["CountV"])
                        ku = [float(x) for x in srf.findtext("b:KnotsU", "", ns).split()]
                        kv = [float(x) for x in srf.findtext("b:KnotsV", "", ns).split()]
                        cps = [
                            (float(cp.attrib["X"]), float(cp.attrib["Y"]), float(cp.attrib["Z"]), float(cp.attrib.get("W", 1.0)))
                            for cp in srf.findall("b:ControlPoints/b:ControlPoint", ns)
                        ]
                        if len(cps) == cu * cv and len(ku) == cu + du + 1 and len(kv) == cv + dv + 1:
                            u0, u1 = ku[du], ku[-du - 1]
                            v0, v1 = kv[dv], kv[-dv - 1]
                            nu_lines, nv_lines = 11, 7
                            for ui in range(nu_lines):
                                u_val = u0 + (u1 - u0) * (ui / (nu_lines - 1))
                                pts = [Point(*rp2w(eval_nurbs_surface(du, dv, cu, cv, ku, kv, cps, u_val, v0 + (v1 - v0) * (ks / 24)))) for ks in range(25)]
                                pl_u = Polyline(pts)
                                pl_u.linecolor = NURBS_BLUE
                                pl_u.width = 2.8 if ui in (0, nu_lines - 1) else 1.4
                                st_lines.add_polyline(pl_u, None)
                            for vi in range(nv_lines):
                                v_val = v0 + (v1 - v0) * (vi / (nv_lines - 1))
                                pts = [Point(*rp2w(eval_nurbs_surface(du, dv, cu, cv, ku, kv, cps, u0 + (u1 - u0) * (ks / 32), v_val))) for ks in range(33)]
                                pl_v = Polyline(pts)
                                pl_v.linecolor = NURBS_BLUE
                                pl_v.width = 2.8 if vi in (0, nv_lines - 1) else 1.4
                                st_lines.add_polyline(pl_v, None)

                elif tag == "Text":
                    txt = (pr.findtext("b:Text", "", ns) or "").strip()
                    short_lbl = txt.split()[0] if txt.startswith("#") else ""
                    if short_lbl:
                        sx = float(pr.findtext("b:StartX", "15", ns))
                        sy = float(pr.findtext("b:StartY", "15", ns))
                        ang = math.radians(float(pr.findtext("b:Angle", "0", ns)))
                        th = max(12.0, float(pr.findtext("b:TextHeight", "12", ns)) * 1.35)
                        u_rs = (math.cos(ang), math.sin(ang), 0.0)
                        v_rs = (-math.sin(ang), math.cos(ang), 0.0)
                        o_w = rp2w((sx, sy, 0.25))
                        u_w = v_norm(p2w_v(from_local_vec(rp_f, u_rs)))
                        v_w = v_norm(p2w_v(from_local_vec(rp_f, v_rs)))
                        n_w = v_cross(u_w, v_w)
                        # Keep text readable from isometric camera (-1, -1, +1) even when RS 3 faces away
                        if v_dot(n_w, (-1.0, -1.0, 1.0)) < 0.0:
                            o_w = v_add(o_w, v_mul(u_w, len(short_lbl) * 0.9 * th))
                            u_w = v_mul(u_w, -1.0)
                        draw_stroke_text(st_lines, short_lbl, o_w, u_w, v_w, th, TEXT_COL, 2.2)

    s_low, s_high = session_bounds([st_stock, st_cuts, st_lines])
    s_shift = [-(a + b) / 2.0 for a, b in zip(s_low, s_high)]
    s_low_s = [a + d for a, d in zip(s_low, s_shift)]
    s_high_s = [b + d for b, d in zip(s_high, s_shift)]
    s_shift_xf = Xform.translation(*s_shift)

    st_stock_xray = Session.pb_loads(st_stock.pb_dumps())
    for el in list(st_stock_xray.objects.elements):
        st_stock_xray.set_xform(el.guid, s_shift_xf)
        st_stock_xray.set_node_color(st_stock_xray.get_node(el.guid), None)
    add_bounds_marks(st_stock_xray, s_low_s, s_high_s)
    p_st_stock_xray = f"{out}/stor_stock_xray.pb"
    st_stock_xray.pb_dump(p_st_stock_xray)

    st_stock_solid = Session.pb_loads(st_stock.pb_dumps())
    for el in list(st_stock_solid.objects.elements):
        st_stock_solid.set_xform(el.guid, s_shift_xf)
        st_stock_solid.set_node_color(st_stock_solid.get_node(el.guid), GREY)
    add_bounds_marks(st_stock_solid, s_low_s, s_high_s)
    p_st_stock_solid = f"{out}/stor_stock_solid.pb"
    st_stock_solid.pb_dump(p_st_stock_solid)

    st_cuts_solid = Session.pb_loads(st_cuts.pb_dumps())
    for el in list(st_cuts_solid.objects.elements):
        st_cuts_solid.set_xform(el.guid, s_shift_xf)
        st_cuts_solid.set_node_color(st_cuts_solid.get_node(el.guid), BROWN)
    add_bounds_marks(st_cuts_solid, s_low_s, s_high_s)
    p_st_cuts_solid = f"{out}/stor_cuts_solid.pb"
    st_cuts_solid.pb_dump(p_st_cuts_solid)

    st_cuts_xray = Session.pb_loads(st_cuts.pb_dumps())
    for el in list(st_cuts_xray.objects.elements):
        st_cuts_xray.set_xform(el.guid, s_shift_xf)
        st_cuts_xray.set_node_color(st_cuts_xray.get_node(el.guid), None)
    add_bounds_marks(st_cuts_xray, s_low_s, s_high_s)
    p_st_cuts_xray = f"{out}/stor_cuts_xray.pb"
    st_cuts_xray.pb_dump(p_st_cuts_xray)

    for ln in list(st_lines.objects.lines):
        ln.transform(s_shift_xf)
    for pl in list(st_lines.objects.polylines):
        pl.transform(s_shift_xf)
    add_bounds_marks(st_lines, s_low_s, s_high_s)
    p_st_lines = f"{out}/stor_lines.pb"
    st_lines.pb_dump(p_st_lines)

    res.update({
        "stor_stock_xray": p_st_stock_xray,
        "stor_stock_solid": p_st_stock_solid,
        "stor_cuts_solid": p_st_cuts_solid,
        "stor_cuts_xray": p_st_cuts_xray,
        "stor_lines": p_st_lines,
        "has_cuts": has_cuts,
    })

print(json.dumps(res))
"""


REF_SIDES_BUILDER = r"""
import json, math, sys
from laika_py.session import Session
from laika_py.xform import Xform
from laika_py.color import Color
from laika_py.line import Line
from laika_py.polyline import Polyline
from laika_py.point import Point
from laika_py.brep import BRep
from laika_py.mesh import Mesh
from laika_py.element import Element

out = sys.argv[1]
GREY = Color(0.56, 0.56, 0.56, 1.0)
SHEET_COL = Color(0.72, 0.68, 0.62, 1.0)
BROWN = Color(0.42, 0.27, 0.14, 1.0)
BOX_WIRE = Color(0.30, 0.32, 0.35, 1.0)
RED_X = Color(0.83, 0.16, 0.15, 1.0)
GREEN_Y = Color(0.12, 0.58, 0.23, 1.0)
BLUE_Z = Color(0.13, 0.39, 0.83, 1.0)
DARK_TXT = Color(0.18, 0.20, 0.23, 1.0)

GLYPHS = {
    "X": [[(0, 0), (0.7, 1)], [(0, 1), (0.7, 0)]],
    "Y": [[(0, 1), (0.35, 0.5), (0.35, 0)], [(0.7, 1), (0.35, 0.5)]],
    "Z": [[(0, 1), (0.7, 1), (0, 0), (0.7, 0)]],
    "R": [[(0, 0), (0, 1), (0.55, 1), (0.7, 0.82), (0.55, 0.55), (0, 0.55)], [(0.38, 0.55), (0.7, 0)]],
    "S": [[(0.68, 0.88), (0.5, 1), (0.15, 1), (0, 0.82), (0.15, 0.55), (0.55, 0.45), (0.7, 0.22), (0.52, 0), (0.15, 0), (0, 0.15)]],
    "L": [[(0, 1), (0, 0), (0.68, 0)]],
    "H": [[(0, 0), (0, 1)], [(0.7, 0), (0.7, 1)], [(0, 0.5), (0.7, 0.5)]],
    "W": [[(0, 1), (0.18, 0), (0.38, 0.65), (0.58, 0), (0.76, 1)]],
    "D": [[(0, 0), (0, 1), (0.45, 1), (0.7, 0.75), (0.7, 0.25), (0.45, 0), (0, 0)]],
    "0": [[(0.15, 0), (0.55, 0), (0.7, 0.2), (0.7, 0.8), (0.55, 1), (0.15, 1), (0, 0.8), (0, 0.2), (0.15, 0)]],
    "1": [[(0.15, 0.8), (0.38, 1), (0.38, 0)], [(0.15, 0), (0.6, 0)]],
    "2": [[(0.05, 0.8), (0.2, 1), (0.55, 1), (0.7, 0.8), (0.7, 0.6), (0, 0), (0.7, 0)]],
    "3": [[(0.05, 0.85), (0.2, 1), (0.55, 1), (0.68, 0.8), (0.5, 0.52), (0.25, 0.52)], [(0.5, 0.52), (0.7, 0.25), (0.55, 0), (0.18, 0), (0.03, 0.15)]],
    "4": [[(0.52, 0), (0.52, 1), (0, 0.32), (0.72, 0.32)]],
    "5": [[(0.68, 1), (0.08, 1), (0.05, 0.55), (0.52, 0.55), (0.7, 0.35), (0.55, 0), (0.15, 0), (0.02, 0.15)]],
    "6": [[(0.62, 0.88), (0.45, 1), (0.15, 1), (0, 0.7), (0, 0.2), (0.15, 0), (0.55, 0), (0.7, 0.22), (0.55, 0.5), (0.15, 0.5), (0, 0.35)]],
    "-": [[(0.1, 0.5), (0.6, 0.5)]],
    "(": [[(0.5, 1), (0.22, 0.7), (0.22, 0.3), (0.5, 0)]],
    ")": [[(0.2, 1), (0.48, 0.7), (0.48, 0.3), (0.2, 0)]],
    ",": [[(0.35, 0.15), (0.22, -0.15)]],
}

def v_add(a, b): return (a[0]+b[0], a[1]+b[1], a[2]+b[2])
def v_sub(a, b): return (a[0]-b[0], a[1]-b[1], a[2]-b[2])
def v_mul(a, s): return (a[0]*s, a[1]*s, a[2]*s)
def v_cross(a, b): return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])
def v_len(a): return math.sqrt(max(0.0, a[0]*a[0]+a[1]*a[1]+a[2]*a[2]))
def v_norm(a):
    l = v_len(a)
    return (a[0]/l, a[1]/l, a[2]/l) if l > 1e-12 else (1.0, 0.0, 0.0)

def draw_text3d(sess, text, origin, u_dir, v_dir, h, col, w=3.0):
    cur = 0.0
    for ch in text.upper():
        if ch == " ":
            cur += 0.5 * h
            continue
        for st in GLYPHS.get(ch, []):
            pts = [Point(*v_add(origin, v_add(v_mul(u_dir, cur + gx * h), v_mul(v_dir, gy * h)))) for gx, gy in st]
            if len(pts) == 2:
                ln = Line.from_points(pts[0], pts[1]); ln.linecolor = col; ln.width = w; sess.add_line(ln, None)
            else:
                pl = Polyline(pts); pl.linecolor = col; pl.width = w; sess.add_polyline(pl, None)
        cur += 0.94 * h

# Map BTLx PartRef (X=Length, Y=Height up, Z=Width toward viewer) into world Z-up for intuitive isometric camera:
# p_world = (X_part, -Z_part, Y_part) -> X goes back-right, Z (Width) goes front-left, Y (Height) goes straight UP!
p2w = lambda p: (p[0], -p[2], p[1])
v2w = lambda v: (v[0], -v[2], v[1])

L, H, W = 340.0, 150.0, 210.0

def make_box_el(sess, x0, x1, y0, y1, z0, z1, name):
    bot = Polyline([Point(*p2w((x0,y0,z0))), Point(*p2w((x1,y0,z0))), Point(*p2w((x1,y0,z1))), Point(*p2w((x0,y0,z1))), Point(*p2w((x0,y0,z0)))])
    top = Polyline([Point(*p2w((x0,y1,z0))), Point(*p2w((x1,y1,z0))), Point(*p2w((x1,y1,z1))), Point(*p2w((x0,y1,z1))), Point(*p2w((x0,y1,z0)))])
    el = Element(); el.name = name; el.set_geometry(BRep.from_polylines([bot, top]))
    sess.add_element(el, None)

def save_panel(stock_sess, cut_sess, line_sess, tag):
    low, high = [1e18]*3, [-1e18]*3
    for s in (stock_sess, cut_sess, line_sess):
        for el in list(s.objects.elements):
            for c in el.aabb.get_corners():
                for k in range(3): low[k] = min(low[k], c[k]); high[k] = max(high[k], c[k])
        for ln in list(s.objects.lines):
            for pt in (ln.start(), ln.end()):
                for k in range(3): low[k] = min(low[k], pt[k]); high[k] = max(high[k], pt[k])
        for pl in list(s.objects.polylines):
            for pt in pl.get_points():
                for k in range(3): low[k] = min(low[k], pt[k]); high[k] = max(high[k], pt[k])
    sh = [-(a+b)/2.0 for a, b in zip(low, high)]
    low_s = [a+d for a, d in zip(low, sh)]; high_s = [b+d for b, d in zip(high, sh)]
    xf = Xform.translation(*sh)
    def mark(s):
        for a, b in ((low_s, [low_s[0]+0.5, low_s[1], low_s[2]]), (high_s, [high_s[0]-0.5, high_s[1], high_s[2]])):
            m = Line.from_points(Point(*a), Point(*b)); m.linecolor = Color(0.969,0.969,0.969,1.0); s.add_line(m, None)

    sx = Session.pb_loads(stock_sess.pb_dumps())
    for el in list(sx.objects.elements): sx.set_xform(el.guid, xf); sx.set_node_color(sx.get_node(el.guid), None)
    mark(sx); sx.pb_dump(f"{out}/{tag}_stock_xray.pb")

    ss = Session.pb_loads(stock_sess.pb_dumps())
    for el in list(ss.objects.elements): ss.set_xform(el.guid, xf); ss.set_node_color(ss.get_node(el.guid), GREY)
    mark(ss); ss.pb_dump(f"{out}/{tag}_stock_solid.pb")

    cs = Session.pb_loads(cut_sess.pb_dumps())
    for el in list(cs.objects.elements): cs.set_xform(el.guid, xf); cs.set_node_color(cs.get_node(el.guid), BROWN)
    mark(cs); cs.pb_dump(f"{out}/{tag}_cuts_solid.pb")

    for ln in list(line_sess.objects.lines): ln.transform(xf)
    for pl in list(line_sess.objects.polylines): pl.transform(xf)
    mark(line_sess); line_sess.pb_dump(f"{out}/{tag}_lines.pb")

# Panel 1: <Part> Stock Box [0,L]x[0,H]x[0,W] and PartRef Triad
p1_stock, p1_cuts, p1_lines = Session(), Session(), Session()
make_box_el(p1_stock, 0, L, 0, H, 0, W, "part_box")
for a, b in (((0,0,0),(L,0,0)),((L,0,0),(L,H,0)),((L,H,0),(0,H,0)),((0,H,0),(0,0,0)),
             ((0,0,W),(L,0,W)),((L,0,W),(L,H,W)),((L,H,W),(0,H,W)),((0,H,W),(0,0,W)),
             ((0,0,0),(0,0,W)),((L,0,0),(L,0,W)),((L,H,0),(L,H,W)),((0,H,0),(0,H,W))):
    ln = Line.from_points(Point(*p2w(a)), Point(*p2w(b))); ln.linecolor = BOX_WIRE; ln.width = 1.8; p1_lines.add_line(ln, None)

for end_p, col, lbl, u_p, v_p in (
    ((L + 85, 0, 0), RED_X,   "X(L)", (1,0,0), (0,1,0)),
    ((0, H + 85, 0), GREEN_Y, "Y(H)", (1,0,0), (0,1,0)),
    ((0, 0, W + 85), BLUE_Z,  "Z(W)", (0,0,1), (0,1,0)),
):
    ln = Line.from_points(Point(*p2w((0,0,0))), Point(*p2w(end_p)))
    ln.linecolor = col; ln.width = 5.0; ln.arrowhead = 2; p1_lines.add_line(ln, None)
    off = v_add(end_p, (10 if end_p[0] else 0, 12 if end_p[1] else 6, 12 if end_p[2] else 0))
    draw_text3d(p1_lines, lbl, p2w(off), v_norm(v2w(u_p)), v_norm(v2w(v_p)), 24.0, col, 3.2)

draw_text3d(p1_lines, "(0,0,0)", p2w((-95, -28, 0)), v_norm(v2w((1,0,0))), v_norm(v2w((0,1,0))), 20.0, DARK_TXT, 2.6)
save_panel(p1_stock, p1_cuts, p1_lines, "p1")

# Panel 2: Exploded RS 1..6 Reference Sides + Origins + (+X_rs, +Y_rs, outward +Z_rs) + Depth along -Z_rs
p2_stock, p2_cuts, p2_lines = Session(), Session(), Session()
make_box_el(p2_stock, 0, L, 0, H, 0, W, "part_core")

GAP = 95.0
rs_defs = [
    (1, (0, 0, 0), (1, 0, 0), (0, 0, 1),  (0, -1, 0), L, W),
    (2, (0, H, 0), (1, 0, 0), (0, -1, 0), (0, 0, -1), L, H),
    (3, (0, H, W), (1, 0, 0), (0, 0, -1), (0, 1, 0),  L, W),
    (4, (0, 0, W), (1, 0, 0), (0, 1, 0),  (0, 0, 1),  L, H),
    (5, (0, 0, 0), (0, 0, 1), (0, 1, 0),  (-1, 0, 0), W, H),
    (6, (L, H, 0), (0, 0, 1), (0, -1, 0), (1, 0, 0),  W, H),
]
for sid, orig, ex, ey, ez, sx_len, sy_len in rs_defs:
    sh_o = v_add(orig, v_mul(ez, GAP))
    c0 = sh_o
    c1 = v_add(sh_o, v_mul(ex, sx_len))
    c2 = v_add(c1, v_mul(ey, sy_len))
    c3 = v_add(sh_o, v_mul(ey, sy_len))
    ring = [p2w(c0), p2w(c1), p2w(c2), p2w(c3), p2w(c0)]
    pl = Polyline([Point(*p) for p in ring]); pl.linecolor = BOX_WIRE; pl.width = 2.0; p2_lines.add_polyline(pl, None)

    # Dashed leader from stock corner to exploded RS origin
    ld = Line.from_points(Point(*p2w(orig)), Point(*p2w(sh_o)))
    ld.linecolor = BOX_WIRE; ld.width = 1.3; ld.dash = [8.0, 6.0]; p2_lines.add_line(ld, None)

    # Local (+X_rs, +Y_rs, outward +Z_rs) triad at exact RS origin
    ax_l = 62.0
    for vec, col in ((ex, RED_X), (ey, GREEN_Y), (ez, BLUE_Z)):
        al = Line.from_points(Point(*p2w(sh_o)), Point(*p2w(v_add(sh_o, v_mul(vec, ax_l)))))
        al.linecolor = col; al.width = 4.2; al.arrowhead = 2; p2_lines.add_line(al, None)

    # Readable 3D label "RS<id>" centered on each sheet (oriented right-side-up toward isometric viewer)
    if sid == 1:
        lbl_pos = v_add(sh_o, v_add(v_mul(ex, 0.34 * sx_len), v_mul(ey, 0.65 * sy_len)))
        u_txt, v_txt = ex, v_mul(ey, -1.0)
    elif sid == 2:
        lbl_pos = v_add(sh_o, v_add(v_mul(ex, 0.16 * sx_len), v_mul(ey, 0.44 * sy_len)))
        u_txt, v_txt = ex, v_mul(ey, -1.0)
    elif sid == 3:
        lbl_pos = v_add(sh_o, v_add(v_mul(ex, 0.54 * sx_len), v_mul(ey, 0.38 * sy_len)))
        u_txt, v_txt = ex, ey
    elif sid in (5, 6):
        lbl_pos = v_add(sh_o, v_add(v_mul(ex, 0.25 * sx_len), v_mul(ey, 0.42 * sy_len)))
        u_txt = ex
        v_txt = ey if sid == 5 else v_mul(ey, -1.0)
    else:
        lbl_pos = v_add(sh_o, v_add(v_mul(ex, 0.36 * sx_len), v_mul(ey, 0.38 * sy_len)))
        u_txt, v_txt = ex, ey
    draw_text3d(p2_lines, f"RS{sid}", p2w(lbl_pos), v_norm(v2w(u_txt)), v_norm(v2w(v_txt)), 28.0, DARK_TXT, 3.4)

# Sample Drilling on RS 3 showing StartX, StartY and Depth (-Z_rs) into timber!
rs3_o = (0.0, H + GAP, W)
hole_rs3 = (195.0, H + GAP, W - 95.0)
lx = Line.from_points(Point(*p2w(rs3_o)), Point(*p2w((195.0, H + GAP, W))))
ly = Line.from_points(Point(*p2w((195.0, H + GAP, W))), Point(*p2w(hole_rs3)))
for dl in (lx, ly):
    dl.linecolor = BROWN; dl.width = 2.2; dl.dash = [7.0, 5.0]; p2_lines.add_line(dl, None)

dep_arrow = Line.from_points(Point(*p2w(hole_rs3)), Point(*p2w((195.0, H - 95.0, W - 95.0))))
dep_arrow.linecolor = BROWN; dep_arrow.width = 4.6; dep_arrow.arrowhead = 2; p2_lines.add_line(dep_arrow, None)

# Cylinder bore inside core timber block
c_bot, c_top = [], []
for k in range(25):
    th = 2.0 * math.pi * (k / 24.0)
    dx, dz = 18.0 * math.cos(th), 18.0 * math.sin(th)
    c_top.append(p2w((195.0 + dx, H, W - 95.0 + dz)))
    c_bot.append(p2w((195.0 + dx, H - 95.0, W - 95.0 + dz)))
el_b = Element(); el_b.name = "sample_bore"; el_b.set_geometry(BRep.from_polylines([Polyline([Point(*p) for p in c_bot]), Polyline([Point(*p) for p in c_top])]))
p2_cuts.add_element(el_b, None)

save_panel(p2_stock, p2_cuts, p2_lines, "p2")
print(json.dumps({"ok": True}))
"""


def _arctic_render(
    pb: str,
    target: list,
    opacity: str,
    outlines: str = "0",
    ao: str = "1",
    keep_color: bool = False,
) -> Image.Image:
    """Renders a .pb scene in DisplayStyle::Arctic."""
    is_solid = float(opacity) >= 0.99 or keep_color
    env = dict(
        os.environ,
        VIEWER_SHEETS="0",
        VIEWER_OPACITY=opacity,
        VIEWER_W=os.environ.get("VIEWER_W", "3600"),
        VIEWER_H=os.environ.get("VIEWER_H", "2400"),
        VIEWER_DPR=os.environ.get("VIEWER_DPR", "2"),
        VIEWER_THICKNESS="1",
        VIEWER_VIEW="iso",
        VIEWER_PLANE_SIZE="0",
        VIEWER_NO_GRID="1",
        VIEWER_AO=ao,
        VIEWER_OUTLINES=outlines,
        VIEWER_TARGET=",".join(f"{value:.3f}" for value in target),
    )
    with tempfile.TemporaryDirectory() as tmp:
        ppm = pathlib.Path(tmp) / "frame.ppm"
        subprocess.run([str(library.RENDERER), "render-pb", str(ppm), pb], env=env, check=True, capture_output=True)
        img = Image.open(ppm).convert("RGB")
        return img if is_solid else img.convert("L").convert("RGB")


def _crop_to_3_2(img: Image.Image) -> Image.Image:
    """Crops a single image tightly to a 3:2 frame and resizes to library.SIZE."""
    clear = img.getpixel((2, 2))
    box = (
        ImageChops.difference(img, Image.new("RGB", img.size, clear))
        .convert("L")
        .point(lambda v: 255 if v > 10 else 0)
        .getbbox()
    )
    if box:
        crop = (
            max(0, box[0] - 70),
            max(0, box[1] - 70),
            min(img.width, box[2] + 70),
            min(img.height, box[3] + 70),
        )
        w = max(crop[2] - crop[0], int((crop[3] - crop[1]) * 1.5))
        h = max(crop[3] - crop[1], int(w / 1.5))
        cx = (crop[0] + crop[2]) // 2
        cy = (crop[1] + crop[3]) // 2
        framed = Image.new("RGB", (w, h), clear)
        framed.paste(img, (w // 2 - cx, h // 2 - cy))
        img = framed
    return img.resize(library.SIZE, Image.Resampling.LANCZOS)


def _overlay_colored_lines(base_img: Image.Image, lines_pb: str, target: list) -> Image.Image:
    """Renders crisp colored 3D lines/arrows/contours without AO tint and composites over base_img."""
    ln_img = _arctic_render(lines_pb, target, "1.0", outlines="1", ao="0", keep_color=True)
    ln_bg = Image.new("RGB", ln_img.size, ln_img.getpixel((2, 2)))
    mask = (
        ImageChops.difference(ln_img, ln_bg)
        .convert("L")
        .point(lambda v: min(255, v * 5) if v > 6 else 0)
    )
    out = base_img.copy()
    out.paste(ln_img, (0, 0), mask)
    return out


def draw_btl_pair(
    machined_pb: pathlib.Path,
    stored_pb: pathlib.Path | None,
    btlx_path: pathlib.Path | None,
    out_dir: pathlib.Path,
    stem: str,
    parts: list,
) -> list[pathlib.Path]:
    """Renders the literal stored BTLx geometry (<stem>_stored.png) from btlx_path and the machined solid (<stem>.png)."""
    with tempfile.TemporaryDirectory() as tmp:
        plan_path = pathlib.Path(tmp) / "plan.json"
        plan_path.write_text(json.dumps({"parts": parts}))
        out_txt = subprocess.run(
            [
                str(library.PYTHON),
                "-c",
                BTL_PREPARE,
                str(machined_pb),
                str(stored_pb) if stored_pb is not None else "",
                str(btlx_path) if btlx_path is not None else "",
                str(plan_path),
                tmp,
            ],
            check=True,
            capture_output=True,
            text=True,
        ).stdout
        meta = json.loads(out_txt.strip().splitlines()[-1])
        target = meta["target"]

        # 1. Machined solid (Stock ∩ Outlines − Processings)
        m_strong = _arctic_render(meta["mach_solid"], target, "1.0", outlines="0")
        m_xray = _arctic_render(meta["mach_xray"], target, "0.45", outlines="0")
        img_mach = Image.blend(m_strong, ImageChops.darker(m_xray, m_strong), 0.30)

        if meta["has_brown"]:
            m_shaded = _arctic_render(meta["mach_solid"], target, "1.0", outlines="1")
            r_s, _, b_s = m_shaded.split()
            brown_mask = ImageChops.subtract(r_s, b_s).point(lambda v: 255 if v > 16 else 0)
            img_mach.paste(m_shaded, (0, 0), brown_mask)

        out_mach = out_dir / f"{stem}.png"
        _crop_to_3_2(img_mach).save(out_mach)
        if btlx_path is None:
            return [out_mach]

        # 2. Literal Stored BTLx geometry (<Part> stock boxes + PartRef RGB triads + contours + processings)
        st_solid = _arctic_render(meta["stor_stock_solid"], target, "1.0", outlines="0")
        st_xray = _arctic_render(meta["stor_stock_xray"], target, "0.40", outlines="0")
        clear = st_solid.getpixel((2, 2))
        clear_bg = Image.new("RGB", st_solid.size, clear)

        stock_ghost = Image.blend(clear_bg, Image.blend(st_solid, ImageChops.darker(st_xray, st_solid), 0.42), 0.50)
        img_stor = stock_ghost.copy()

        if meta.get("has_cuts"):
            c_shaded = _arctic_render(meta["stor_cuts_solid"], target, "1.0", outlines="1")
            c_xray = _arctic_render(meta["stor_cuts_xray"], target, "0.45", outlines="0")
            c_full = Image.blend(c_shaded, ImageChops.darker(c_xray, c_shaded), 0.25)
            cuts_mask = (
                ImageChops.difference(c_shaded, clear_bg)
                .convert("L")
                .point(lambda v: 255 if v > 10 else 0)
            )
            blended_cuts = Image.blend(img_stor, c_full, 0.72)
            img_stor.paste(blended_cuts, (0, 0), cuts_mask)

        img_stor = _overlay_colored_lines(img_stor, meta["stor_lines"], target)

        out_stor = out_dir / f"{stem}_stored.png"
        _crop_to_3_2(img_stor).save(out_stor)
        return [out_stor, out_mach]


def render_reference_sides_diagram(out_path: pathlib.Path) -> pathlib.Path:
    """Renders the 2-panel BTLx Coordinate System & Reference Sides (PartRef + RS 1..6) diagram."""
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run([str(library.PYTHON), "-c", REF_SIDES_BUILDER, tmp], check=True, capture_output=True, text=True)
        target = [0.0, 0.0, 0.0]
        panels = []
        for tag, has_cut in (("p1", False), ("p2", True)):
            st_solid = _arctic_render(f"{tmp}/{tag}_stock_solid.pb", target, "1.0", outlines="0")
            st_xray = _arctic_render(f"{tmp}/{tag}_stock_xray.pb", target, "0.40", outlines="0")
            clear = st_solid.getpixel((2, 2))
            clear_bg = Image.new("RGB", st_solid.size, clear)
            img = Image.blend(clear_bg, Image.blend(st_solid, ImageChops.darker(st_xray, st_solid), 0.42), 0.52)
            if has_cut:
                c_shaded = _arctic_render(f"{tmp}/{tag}_cuts_solid.pb", target, "1.0", outlines="1")
                cuts_mask = ImageChops.difference(c_shaded, clear_bg).convert("L").point(lambda v: 255 if v > 10 else 0)
                img.paste(Image.blend(img, c_shaded, 0.76), (0, 0), cuts_mask)
            img = _overlay_colored_lines(img, f"{tmp}/{tag}_lines.pb", target)
            panels.append(_crop_to_3_2(img))

        pw, ph = panels[0].size
        pad_top, pad_bot, gap = 74, 62, 28
        canvas = Image.new("RGB", (pw * 2 + gap, ph + pad_top + pad_bot), panels[0].getpixel((2, 2)))
        canvas.paste(panels[0], (0, pad_top))
        canvas.paste(panels[1], (pw + gap, pad_top))

        draw = ImageDraw.Draw(canvas)
        font_title = ImageFont.load_default(size=26)
        font_sub = ImageFont.load_default(size=20)
        draw.text((28, 22), "1. <Part> Stock Frame (PartRef: [0, Length] x [0, Height] x [0, Width])", fill=(35, 38, 43), font=font_title)
        draw.text((pw + gap + 28, 22), "2. Reference Sides RS 1..6 (+Z_rs Outward, Depth along -Z_rs)", fill=(35, 38, 43), font=font_title)
        draw.line([(pw + gap // 2, 16), (pw + gap // 2, ph + pad_top - 8)], fill=(210, 208, 204), width=2)

        # Bottom color legend bar
        y_leg = ph + pad_top + 16
        legend_items = [
            ((212, 41, 38), "+X_part (Length) / +X_rs"),
            ((31, 148, 59), "+Y_part (Height) / +Y_rs"),
            ((33, 100, 212), "+Z_part (Width) / Outward +Z_rs"),
            ((107, 68, 35), "StartX, StartY & Depth (-Z_rs into wood)"),
        ]
        lx = 32
        for col, label in legend_items:
            draw.rounded_rectangle([lx, y_leg + 3, lx + 26, y_leg + 19], radius=4, fill=col)
            draw.text((lx + 36, y_leg), label, fill=(55, 58, 64), font=font_sub)
            lx += 36 + int(draw.textlength(label, font=font_sub)) + 54

        canvas.save(out_path)
    return out_path


BTL_DIR = WOOD / "docs/btl"
BTL_IMAGES = WOOD / "docs/images/btl"
ELEMENT_IMAGES = WOOD / "docs/images/elements"

SHOWCASE_PAIRS = [
    ("btl_beam_cut_drill", "btl_beam_cut_drill_stored"),
    ("btl_edge_round", "btl_edge_round_stored"),
    ("btl_edge_profile", "btl_edge_profile_stored"),
    ("btl_edge_variable", "btl_edge_variable_stored"),
    ("btl_edge_curved", "btl_edge_curved_stored"),
    ("btl_edge_raw", "btl_edge_raw_stored"),
    ("btl_beveled_plate", "btl_beveled_plate_stored"),
    ("btl_face_curved", "btl_face_curved_stored"),
    ("btl_node_block", "btl_node_block_stored"),
    ("btl_column_support", "btl_column_support_stored"),
    ("btl_joint_pin", "btl_joint_pin_stored"),
    ("btl_connector_wedge", "btl_connector_wedge_stored"),
    ("btl_plate_top_side_90", "btl_plate_top_side_90_stored"),
    ("btl_plate_top_side_60", "btl_plate_top_side_60_stored"),
    ("btl_plate_inplane_butterfly", "btl_plate_inplane_butterfly_stored"),
    ("btl_plate_outplane_fingers", "btl_plate_outplane_fingers_stored"),
    ("btl_slotted_truss_node", "btl_slotted_truss_node_stored"),
    ("btl_half_lap_splice", "btl_half_lap_splice_stored"),
    ("btl_dovetail_half_lap", "btl_dovetail_half_lap_stored"),
    ("btl_notched_oblique_thrust", "btl_notched_oblique_thrust_stored"),
    ("btl_chidori_puzzle", "btl_chidori_puzzle_stored"),
]

SHOWCASE_STEMS = [mach for mach, _ in SHOWCASE_PAIRS]

ELEMENT_EXAMPLES = [
    "element_joint_plate_btl",
    "element_joint_beam_btl",
]


def main() -> None:
    only = set(sys.argv[1:])
    BTL_DIR.mkdir(parents=True, exist_ok=True)
    BTL_IMAGES.mkdir(parents=True, exist_ok=True)
    ELEMENT_IMAGES.mkdir(parents=True, exist_ok=True)

    if not only or "btl_reference_sides" in only:
        ref_p = render_reference_sides_diagram(BTL_IMAGES / "btl_reference_sides.png")
        print(ref_p.relative_to(WOOD), flush=True)

    connector_parts = [
        "connector_gusset",
        "wedge_part",
        "side_side_inplane_butterfly_keys_key_0",
        "side_side_inplane_butterfly_keys_key_1",
    ]

    if not only or any(stem in only for stem in SHOWCASE_STEMS):
        with tempfile.TemporaryDirectory() as tmp:
            pb_dir = pathlib.Path(tmp)
            BTL_DIR.mkdir(parents=True, exist_ok=True)
            selected = [s for s in SHOWCASE_STEMS if not only or s in only]
            subprocess.run(
                [str(WOOD / "build/joint_btl"), "--export-docs", str(BTL_DIR), str(pb_dir), *selected],
                cwd=WOOD,
                env=dict(os.environ),
                check=True,
            )
            for stem in SHOWCASE_STEMS:
                if only and stem not in only:
                    continue
                mach_pb = pb_dir / f"{stem}.pb"
                stor_pb = pb_dir / f"{stem}_stored.pb"
                btlx_p = BTL_DIR / f"{stem}.btlx"
                for p in draw_btl_pair(mach_pb, stor_pb, btlx_p, BTL_IMAGES, stem, connector_parts):
                    print(p.relative_to(WOOD), flush=True)

    for example in ELEMENT_EXAMPLES:
        if only and example not in only:
            continue
        subprocess.run([str(WOOD / "build" / example)], cwd=WOOD, env=dict(os.environ), check=True)
        with tempfile.TemporaryDirectory() as tmp:
            scene_pb = pathlib.Path(tmp) / "live.pb"
            scene_pb.write_bytes((WOOD / "data/output/pb/live.pb").read_bytes())
            for p in draw_btl_pair(scene_pb, None, None, ELEMENT_IMAGES, example, []):
                print(p.relative_to(WOOD), flush=True)


if __name__ == "__main__":
    main()
