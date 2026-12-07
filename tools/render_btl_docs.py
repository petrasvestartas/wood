"""Generates downloadable BTLx 2.2 (.btlx) and BTL 10.6 (.btl) files under docs/btl/ and renders their post-CNC
exact-BRep pictures (with cylindrical female dogbone reliefs and sharp male tenons) under docs/images/btl/ and
docs/images/elements/ in the standard wood Arctic see-through look.

    python3 tools/render_btl_docs.py
"""

import json
import os
import pathlib
import subprocess
import sys
import tempfile

from PIL import Image, ImageChops

WOOD = pathlib.Path(__file__).resolve().parents[1]

# Locate prebuilt laika-viewer-cli and laika_py venv when not set explicitly in the environment.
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


BTL_FRAMES = r"""
import json, sys
from laika_py.session import Session
from laika_py.xform import Xform
from laika_py.color import Color
from laika_py.line import Line
from laika_py.point import Point

scene_path, plan_path, out = sys.argv[1:4]
plan = json.load(open(plan_path))
parts_set = set(plan.get("parts", []))

base = Session.pb_load(scene_path)
for edge in list(base.interactions):
    base.interactions[edge] = []
for obj in list(base.objects.lines) + list(base.objects.planes) + list(base.objects.pointclouds):
    base.remove_object(obj.guid)

kept = []
for element in list(base.objects.elements):
    element.set_features([])
    world = base.world_xform(element.guid)
    if world is not None:
        element.place(world)
        base.remove_xform(element.guid)
    kept.append((element, element.aabb.get_corners(), element.name in parts_set))

toolpaths = []
for pl in list(base.objects.polylines):
    world = base.world_xform(pl.guid)
    if world is not None:
        pl.transform(world)
        base.remove_xform(pl.guid)
    toolpaths.append(pl)

low, high = [1e18] * 3, [-1e18] * 3
for _, corners, _ in kept:
    for c in corners:
        for k in range(3):
            low[k] = min(low[k], c[k])
            high[k] = max(high[k], c[k])
for pl in toolpaths:
    for pt in pl.get_points():
        for k in range(3):
            low[k] = min(low[k], pt[k])
            high[k] = max(high[k], pt[k])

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

# 1. X-ray timber-only pass (no toolpaths)
s_xray = Session.pb_loads(base.pb_dumps())
for pl in list(s_xray.objects.polylines):
    s_xray.remove_object(pl.guid)
for el in list(s_xray.objects.elements):
    s_xray.set_xform(el.guid, shift_xf)
    s_xray.set_node_color(s_xray.get_node(el.guid), None)
add_bounds_marks(s_xray)
p_xray = f"{out}/frame_xray.pb"
s_xray.pb_dump(p_xray)

# 2. Solid Arctic pass (timber + visible front toolpaths; BROWN on connector parts)
s_solid = Session.pb_loads(base.pb_dumps())
for el in list(s_solid.objects.elements):
    s_solid.set_xform(el.guid, shift_xf)
    col = BROWN if el.name in parts_set else GREY
    s_solid.set_node_color(s_solid.get_node(el.guid), col)
for pl in list(s_solid.objects.polylines):
    pl.transform(shift_xf)
add_bounds_marks(s_solid)
p_solid = f"{out}/frame_solid.pb"
s_solid.pb_dump(p_solid)

# 3. Toolpath-only pass with identical camera bounds marks (for translucent X-ray see-through of interior plunges!)
s_tp = Session.pb_loads(base.pb_dumps())
for el in list(s_tp.objects.elements):
    s_tp.remove_object(el.guid)
for pl in list(s_tp.objects.polylines):
    pl.transform(shift_xf)
add_bounds_marks(s_tp)
p_tp = f"{out}/frame_tp.pb"
s_tp.pb_dump(p_tp)

print(json.dumps({"xray": p_xray, "solid": p_solid, "tp": p_tp, "target": [0.0, 0.0, 0.0], "has_brown": any(p for _, _, p in kept)}))
"""


def _arctic_render(pb: str, target: list, opacity: str, outlines: str = "0") -> Image.Image:
    """Renders in DisplayStyle::Arctic (VIEWER_OUTLINES=0 when opacity=1.0 -> GTAO + ground contact shadow +
    crisp Arctic silhouettes) and neutralizes any default timber tint on the X-ray hidden-line pass."""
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


def _saturated_mask(img: Image.Image, threshold: int = 18) -> Image.Image:
    """Mask of colored pixels (toolpath strokes or brown connectors) where max(R,G,B) - min(R,G,B) > threshold."""
    r, g, b = img.split()
    max_rgb = ImageChops.lighter(ImageChops.lighter(r, g), b)
    min_rgb = ImageChops.darker(ImageChops.darker(r, g), b)
    return ImageChops.subtract(max_rgb, min_rgb).point(lambda v: 255 if v > threshold else 0)


def draw_btl_figure(scene_pb: pathlib.Path, out_dir: pathlib.Path, stem: str, parts: list) -> pathlib.Path:
    """Renders a BTL machined + toolpath scene in wood's Arctic see-through style with translucent interior toolpaths
    and crisp unoccluded exterior toolpaths."""
    with tempfile.TemporaryDirectory() as tmp:
        plan_path = pathlib.Path(tmp) / "plan.json"
        plan_path.write_text(json.dumps({"parts": parts}))
        out_txt = subprocess.run(
            [str(library.PYTHON), "-c", BTL_FRAMES, str(scene_pb), str(plan_path), tmp],
            check=True,
            capture_output=True,
            text=True,
        ).stdout
        meta = json.loads(out_txt.strip().splitlines()[-1])
        target = meta["target"]

        strong = _arctic_render(meta["solid"], target, "1.0", outlines="0")
        xray = _arctic_render(meta["xray"], target, "0.45", outlines="0")
        tp_all = _arctic_render(meta["tp"], target, "1.0", outlines="0")

        # 1. Base neutral-grey Arctic GTAO + ground shadow + subtle hidden lines
        image = Image.blend(strong, ImageChops.darker(xray, strong), 0.30)

        # 2. Warm brown connector parts (butterfly keys / gusset plate) when present
        if meta["has_brown"]:
            shaded = _arctic_render(meta["solid"], target, "1.0", outlines="1")
            r_s, _, b_s = shaded.split()
            brown_mask = ImageChops.subtract(r_s, b_s).point(lambda v: 255 if v > 16 else 0)
            # Exclude saturated red toolpath strokes so only brown timber parts use shaded fill
            tp_front_mask = _saturated_mask(strong, 22)
            only_brown = ImageChops.subtract(brown_mask, tp_front_mask)
            image.paste(shaded, (0, 0), only_brown)

        # 3. Interior (occluded) toolpath segments shown at 55% see-through translucency inside the Arctic wood
        tp_all_mask = _saturated_mask(tp_all, 18)
        blended_tp = Image.blend(image, tp_all, 0.55)
        image.paste(blended_tp, (0, 0), tp_all_mask)

        # 4. Unoccluded front toolpath segments at 100% crisp saturation on top
        tp_front_mask = _saturated_mask(strong, 18)
        image.paste(strong, (0, 0), tp_front_mask)

    clear = image.getpixel((2, 2))
    box = (
        ImageChops.difference(image, Image.new("RGB", image.size, clear))
        .convert("L")
        .point(lambda v: 255 if v > 12 else 0)
        .getbbox()
    )
    if box:
        crop = (
            max(0, box[0] - 60),
            max(0, box[1] - 60),
            min(image.width, box[2] + 60),
            min(image.height, box[3] + 60),
        )
        w = max(crop[2] - crop[0], int((crop[3] - crop[1]) * 1.5))
        h = max(crop[3] - crop[1], int(w / 1.5))
        cx = (crop[0] + crop[2]) // 2
        cy = (crop[1] + crop[3]) // 2
        framed = Image.new("RGB", (w, h), clear)
        framed.paste(image, (w // 2 - cx, h // 2 - cy))
        image = framed

    out_path = out_dir / f"{stem}.png"
    image.resize(library.SIZE, Image.Resampling.LANCZOS).save(out_path)
    return out_path

BTL_DIR = WOOD / "docs/btl"
BTL_IMAGES = WOOD / "docs/images/btl"
ELEMENT_IMAGES = WOOD / "docs/images/elements"

SHOWCASE_STEMS = [
    "btl_beam_cut_drill",
    "btl_column_support",
    "btl_beveled_plate",
    "btl_plate_top_side_90",
    "btl_plate_top_side_60",
    "btl_plate_inplane_butterfly",
    "btl_plate_outplane_fingers",
    "btl_slotted_truss_node",
    "btl_half_lap_splice",
    "btl_dovetail_half_lap",
    "btl_notched_oblique_thrust",
    "btl_chidori_puzzle",
]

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
                scene_pb = pb_dir / f"{stem}.pb"
                out_path = draw_btl_figure(scene_pb, BTL_IMAGES, stem, connector_parts)
                print(out_path.relative_to(WOOD), flush=True)

    for example in ELEMENT_EXAMPLES:
        if only and example not in only:
            continue
        subprocess.run([str(WOOD / "build" / example)], cwd=WOOD, env=dict(os.environ), check=True)
        with tempfile.TemporaryDirectory() as tmp:
            scene_pb = pathlib.Path(tmp) / "live.pb"
            scene_pb.write_bytes((WOOD / "data/output/pb/live.pb").read_bytes())
            out_path = draw_btl_figure(scene_pb, ELEMENT_IMAGES, example, [])
            print(out_path.relative_to(WOOD), flush=True)


if __name__ == "__main__":
    main()
