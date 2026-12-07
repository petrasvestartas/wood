"""Generates downloadable BTLx 2.2 (.btlx) and BTL 10.6 (.btl) files under docs/btl/ and renders paired
stored-geometry (<stem>_stored.png: uncut stock blanks + brown BTL cutting volumes) and machined-solid
(<stem>.png: Stock - Processings) exact-BRep pictures under docs/images/btl/ and docs/images/elements/
in the standard wood Arctic two-tone look.

    python3 tools/render_btl_docs.py [stem ...]
"""

import json
import os
import pathlib
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops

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
import json, sys
from laika_py.session import Session
from laika_py.xform import Xform
from laika_py.color import Color
from laika_py.line import Line
from laika_py.point import Point

machined_path, stored_path, plan_path, out = sys.argv[1:5]
plan = json.load(open(plan_path))
parts_set = set(plan.get("parts", []))
has_stored = bool(stored_path)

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
s_stor = flatten_session(stored_path) if has_stored else None

low, high = [1e18] * 3, [-1e18] * 3
for sess in ([s_mach, s_stor] if s_stor is not None else [s_mach]):
    for el in list(sess.objects.elements):
        for c in el.aabb.get_corners():
            for k in range(3):
                low[k] = min(low[k], c[k])
                high[k] = max(high[k], c[k])

shift = [-(a + b) / 2.0 for a, b in zip(low, high)]
low = [a + d for a, d in zip(low, shift)]
high = [b + d for b, d in zip(high, shift)]
shift_xf = Xform.translation(*shift)

def add_bounds_marks(sess):
    for a, b in ((low, [low[0] + 0.5, low[1], low[2]]), (high, [high[0] - 0.5, high[1], high[2]])):
        mark = Line.from_points(Point(*a), Point(*b))
        mark.linecolor = Color(0.969, 0.969, 0.969, 1.0)
        sess.add_line(mark, None)

BROWN = Color(0.4196, 0.2667, 0.1373, 1.0)
GREY = Color(0.55, 0.55, 0.55, 1.0)

# Machined passes (pure Arctic grey + warm brown connector parts)
m_xray = Session.pb_loads(s_mach.pb_dumps())
for el in list(m_xray.objects.elements):
    m_xray.set_xform(el.guid, shift_xf)
    m_xray.set_node_color(m_xray.get_node(el.guid), None)
add_bounds_marks(m_xray)
p_m_xray = f"{out}/mach_xray.pb"
m_xray.pb_dump(p_m_xray)

m_solid = Session.pb_loads(s_mach.pb_dumps())
has_brown = False
for el in list(m_solid.objects.elements):
    m_solid.set_xform(el.guid, shift_xf)
    is_conn = el.name in parts_set
    has_brown = has_brown or is_conn
    m_solid.set_node_color(m_solid.get_node(el.guid), BROWN if is_conn else GREY)
add_bounds_marks(m_solid)
p_m_solid = f"{out}/mach_solid.pb"
m_solid.pb_dump(p_m_solid)

res = {
    "mach_xray": p_m_xray,
    "mach_solid": p_m_solid,
    "has_brown": has_brown,
    "target": [0.0, 0.0, 0.0],
}

# Stored passes (translucent Arctic stock blanks + warm brown BTL cutting volumes, rendered free of coplanar z-fighting)
if s_stor is not None:
    st_stock_xray = Session.pb_loads(s_stor.pb_dumps())
    for el in list(st_stock_xray.objects.elements):
        if el.name.startswith("btl_cut_"):
            st_stock_xray.remove_object(el.guid)
        else:
            st_stock_xray.set_xform(el.guid, shift_xf)
            st_stock_xray.set_node_color(st_stock_xray.get_node(el.guid), None)
    add_bounds_marks(st_stock_xray)
    p_st_stock_xray = f"{out}/stor_stock_xray.pb"
    st_stock_xray.pb_dump(p_st_stock_xray)

    st_stock_solid = Session.pb_loads(s_stor.pb_dumps())
    for el in list(st_stock_solid.objects.elements):
        if el.name.startswith("btl_cut_"):
            st_stock_solid.remove_object(el.guid)
        else:
            st_stock_solid.set_xform(el.guid, shift_xf)
            st_stock_solid.set_node_color(st_stock_solid.get_node(el.guid), GREY)
    add_bounds_marks(st_stock_solid)
    p_st_stock_solid = f"{out}/stor_stock_solid.pb"
    st_stock_solid.pb_dump(p_st_stock_solid)

    st_cuts_solid = Session.pb_loads(s_stor.pb_dumps())
    has_cuts = False
    for el in list(st_cuts_solid.objects.elements):
        if not el.name.startswith("btl_cut_"):
            st_cuts_solid.remove_object(el.guid)
        else:
            has_cuts = True
            st_cuts_solid.set_xform(el.guid, shift_xf)
            st_cuts_solid.set_node_color(st_cuts_solid.get_node(el.guid), BROWN)
    add_bounds_marks(st_cuts_solid)
    p_st_cuts_solid = f"{out}/stor_cuts_solid.pb"
    st_cuts_solid.pb_dump(p_st_cuts_solid)

    st_cuts_xray = Session.pb_loads(s_stor.pb_dumps())
    for el in list(st_cuts_xray.objects.elements):
        if not el.name.startswith("btl_cut_"):
            st_cuts_xray.remove_object(el.guid)
        else:
            st_cuts_xray.set_xform(el.guid, shift_xf)
            st_cuts_xray.set_node_color(st_cuts_xray.get_node(el.guid), None)
    add_bounds_marks(st_cuts_xray)
    p_st_cuts_xray = f"{out}/stor_cuts_xray.pb"
    st_cuts_xray.pb_dump(p_st_cuts_xray)

    res.update({
        "stor_stock_xray": p_st_stock_xray,
        "stor_stock_solid": p_st_stock_solid,
        "stor_cuts_solid": p_st_cuts_solid,
        "stor_cuts_xray": p_st_cuts_xray,
        "has_cuts": has_cuts,
    })

print(json.dumps(res))
"""


def _arctic_render(pb: str, target: list, opacity: str, outlines: str = "0") -> Image.Image:
    """Renders in DisplayStyle::Arctic (VIEWER_OUTLINES=0 when opacity=1.0 -> GTAO + ground contact shadow +
    crisp Arctic silhouettes) and neutralizes any default tint on the X-ray hidden-line pass."""
    is_solid = float(opacity) >= 0.99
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
        VIEWER_AO="1",
        VIEWER_OUTLINES=outlines,
        VIEWER_TARGET=",".join(f"{value:.3f}" for value in target),
    )
    with tempfile.TemporaryDirectory() as tmp:
        ppm = pathlib.Path(tmp) / "frame.ppm"
        subprocess.run([str(library.RENDERER), "render-pb", str(ppm), pb], env=env, check=True, capture_output=True)
        img = Image.open(ppm).convert("RGB")
        return img if is_solid else img.convert("L").convert("RGB")


def _crop_and_save(images: list, paths: list) -> None:
    """Crops one or more paired images with an identical 3:2 frame and saves each at library.SIZE."""
    clear = images[0].getpixel((2, 2))
    box = None
    for img in images:
        drawn = (
            ImageChops.difference(img, Image.new("RGB", img.size, clear))
            .convert("L")
            .point(lambda v: 255 if v > 12 else 0)
            .getbbox()
        )
        if drawn:
            box = (
                drawn
                if box is None
                else (
                    min(box[0], drawn[0]),
                    min(box[1], drawn[1]),
                    max(box[2], drawn[2]),
                    max(box[3], drawn[3]),
                )
            )
    for img, out_path in zip(images, paths):
        if box:
            crop = (
                max(0, box[0] - 60),
                max(0, box[1] - 60),
                min(img.width, box[2] + 60),
                min(img.height, box[3] + 60),
            )
            w = max(crop[2] - crop[0], int((crop[3] - crop[1]) * 1.5))
            h = max(crop[3] - crop[1], int(w / 1.5))
            cx = (crop[0] + crop[2]) // 2
            cy = (crop[1] + crop[3]) // 2
            framed = Image.new("RGB", (w, h), clear)
            framed.paste(img, (w // 2 - cx, h // 2 - cy))
            img = framed
        img.resize(library.SIZE, Image.Resampling.LANCZOS).save(out_path)


def draw_btl_pair(
    machined_pb: pathlib.Path,
    stored_pb: pathlib.Path | None,
    out_dir: pathlib.Path,
    stem: str,
    parts: list,
) -> list[pathlib.Path]:
    """Renders the clean Arctic machined solid (<stem>.png) and, when stored_pb is given, the paired stored BTL
    geometry (<stem>_stored.png: translucent Arctic stock blanks + warm brown BTL cutting volumes) with locked camera."""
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
                str(plan_path),
                tmp,
            ],
            check=True,
            capture_output=True,
            text=True,
        ).stdout
        meta = json.loads(out_txt.strip().splitlines()[-1])
        target = meta["target"]

        # 1. Machined solid (Stock - Processings) in pure wood Arctic two-tone style
        m_strong = _arctic_render(meta["mach_solid"], target, "1.0", outlines="0")
        m_xray = _arctic_render(meta["mach_xray"], target, "0.45", outlines="0")
        img_mach = Image.blend(m_strong, ImageChops.darker(m_xray, m_strong), 0.30)

        if meta["has_brown"]:
            m_shaded = _arctic_render(meta["mach_solid"], target, "1.0", outlines="1")
            r_s, _, b_s = m_shaded.split()
            brown_mask = ImageChops.subtract(r_s, b_s).point(lambda v: 255 if v > 16 else 0)
            img_mach.paste(m_shaded, (0, 0), brown_mask)

        if stored_pb is None:
            out_mach = out_dir / f"{stem}.png"
            _crop_and_save([img_mach], [out_mach])
            return [out_mach]

        # 2. Stored BTL geometry (Stock + Processings): ghostly Arctic stock blank + warm brown cutting volumes
        st_solid = _arctic_render(meta["stor_stock_solid"], target, "1.0", outlines="0")
        st_xray = _arctic_render(meta["stor_stock_xray"], target, "0.42", outlines="0")
        clear = st_solid.getpixel((2, 2))
        clear_bg = Image.new("RGB", st_solid.size, clear)

        # Light translucent Arctic stock blank (preserving soft ground contact shadow and crisp stock wireframe)
        stock_ghost = Image.blend(clear_bg, Image.blend(st_solid, ImageChops.darker(st_xray, st_solid), 0.45), 0.62)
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
            blended_cuts = Image.blend(img_stor, c_full, 0.80)
            img_stor.paste(blended_cuts, (0, 0), cuts_mask)

            # Keep the uncut stock box's dark wireframe edges visible over flush cutting faces
            stock_edge_mask = st_solid.convert("L").point(lambda v: 255 if v < 135 else 0)
            darkened_edges = ImageChops.darker(img_stor, Image.blend(img_stor, st_solid, 0.65))
            img_stor.paste(darkened_edges, (0, 0), stock_edge_mask)

        out_stor = out_dir / f"{stem}_stored.png"
        out_mach = out_dir / f"{stem}.png"
        _crop_and_save([img_stor, img_mach], [out_stor, out_mach])
        return [out_stor, out_mach]


BTL_DIR = WOOD / "docs/btl"
BTL_IMAGES = WOOD / "docs/images/btl"
ELEMENT_IMAGES = WOOD / "docs/images/elements"

SHOWCASE_PAIRS = [
    ("btl_beam_cut_drill", "btl_beam_cut_drill_stored"),
    ("btl_column_support", "btl_column_support_stored"),
    ("btl_beveled_plate", "btl_beveled_plate_stored"),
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

    connector_parts = [
        "connector_gusset",
        "side_side_inplane_butterfly_keys_key_0",
        "side_side_inplane_butterfly_keys_key_1",
    ]

    if not only or any(stem in only for stem in SHOWCASE_STEMS):
        with tempfile.TemporaryDirectory() as tmp:
            pb_dir = pathlib.Path(tmp)
            out_btl_dir = pathlib.Path(tmp) / "btl" if only else BTL_DIR
            out_btl_dir.mkdir(parents=True, exist_ok=True)
            subprocess.run(
                [str(WOOD / "build/joint_btl"), "--export-docs", str(out_btl_dir), str(pb_dir)],
                cwd=WOOD,
                env=dict(os.environ),
                check=True,
            )
            for stem in SHOWCASE_STEMS:
                if only and stem not in only:
                    continue
                mach_pb = pb_dir / f"{stem}.pb"
                stor_pb = pb_dir / f"{stem}_stored.pb"
                for p in draw_btl_pair(mach_pb, stor_pb, BTL_IMAGES, stem, connector_parts):
                    print(p.relative_to(WOOD), flush=True)

    for example in ELEMENT_EXAMPLES:
        if only and example not in only:
            continue
        subprocess.run([str(WOOD / "build" / example)], cwd=WOOD, env=dict(os.environ), check=True)
        with tempfile.TemporaryDirectory() as tmp:
            scene_pb = pathlib.Path(tmp) / "live.pb"
            scene_pb.write_bytes((WOOD / "data/output/pb/live.pb").read_bytes())
            for p in draw_btl_pair(scene_pb, None, ELEMENT_IMAGES, example, []):
                print(p.relative_to(WOOD), flush=True)


if __name__ == "__main__":
    main()
