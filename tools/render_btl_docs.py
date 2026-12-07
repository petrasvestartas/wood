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
    BTL_DIR.mkdir(parents=True, exist_ok=True)
    BTL_IMAGES.mkdir(parents=True, exist_ok=True)
    ELEMENT_IMAGES.mkdir(parents=True, exist_ok=True)

    with tempfile.TemporaryDirectory() as tmp:
        pb_dir = pathlib.Path(tmp)
        subprocess.run(
            [str(WOOD / "build/joint_btl"), "--export-docs", str(BTL_DIR), str(pb_dir)],
            cwd=WOOD,
            env=dict(os.environ),
            check=True,
        )
        for stem in SHOWCASE_STEMS:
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

    for example in ELEMENT_EXAMPLES:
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
