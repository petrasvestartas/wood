"""Generates downloadable BTLx 2.2 (.btlx) and BTL 10.6 (.btl) files under docs/btl/ and renders their post-CNC
exact-BRep pictures (with cylindrical female dogbone reliefs and sharp male tenons) under docs/images/btl/ and
docs/images/elements/ in the standard wood Arctic see-through look.

    python3 tools/render_btl_docs.py
"""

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


_NEEDS_BROWN_PARTS = False


def _arctic_render(pb: str, target: list, opacity: str, outlines: str = "0") -> Image.Image:
    """Renders the solid pass in DisplayStyle::Arctic (VIEWER_OUTLINES=0 when opacity=1.0 -> GTAO + ground contact shadow +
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


def _arctic_drawing(pair: list, target: list, opaque: bool = False) -> Image.Image:
    """Composites subtle grey hidden lines over the crisp neutral-grey Arctic GTAO + ground-shadow pass, keeping brown parts."""
    strong = _arctic_render(pair[1], target, "1.0", outlines="0")
    if opaque:
        return strong
    xray = _arctic_render(pair[0], target, "0.45", outlines="0")
    image = Image.blend(strong, ImageChops.darker(xray, strong), 0.30)
    if _NEEDS_BROWN_PARTS:
        shaded = _arctic_render(pair[1], target, "1.0", outlines="1")
        red, _, blue = shaded.split()
        brownish = ImageChops.subtract(red, blue).point(lambda value: 255 if value > 16 else 0)
        image.paste(shaded, (0, 0), brownish)
    return image


library.render = _arctic_render
library.drawing = _arctic_drawing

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
    global _NEEDS_BROWN_PARTS
    only = set(sys.argv[1:])
    BTL_DIR.mkdir(parents=True, exist_ok=True)
    BTL_IMAGES.mkdir(parents=True, exist_ok=True)
    ELEMENT_IMAGES.mkdir(parents=True, exist_ok=True)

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
                _NEEDS_BROWN_PARTS = stem in ("btl_plate_inplane_butterfly", "btl_slotted_truss_node")
                scene_pb = pb_dir / f"{stem}.pb"
                for out_path in library.draw(
                    scene_pb,
                    "-",
                    "",
                    [],
                    1,
                    stem,
                    {"joints": [], "parts": [
                        "connector_gusset",
                        "side_side_inplane_butterfly_keys_key_0",
                        "side_side_inplane_butterfly_keys_key_1",
                    ]},
                    BTL_IMAGES,
                    animate=False,
                ):
                    print(out_path.relative_to(WOOD), flush=True)

    _NEEDS_BROWN_PARTS = False
    for example in ELEMENT_EXAMPLES:
        if only and example not in only:
            continue
        subprocess.run([str(WOOD / "build" / example)], cwd=WOOD, env=dict(os.environ), check=True)
        with tempfile.TemporaryDirectory() as tmp:
            scene_pb = pathlib.Path(tmp) / "live.pb"
            scene_pb.write_bytes((WOOD / "data/output/pb/live.pb").read_bytes())
            for out_path in library.draw(
                scene_pb,
                "-",
                "",
                [],
                1,
                example,
                {"joints": [], "parts": []},
                ELEMENT_IMAGES,
                animate=False,
            ):
                print(out_path.relative_to(WOOD), flush=True)


if __name__ == "__main__":
    main()
