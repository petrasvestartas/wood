"""The PolygonEngineering test files (github.com/petrasvestartas/PolygonEngineering/tree/main/data) as top and bottom polygons
for the loft panels template: per face of the original surface (green) and of the offset surface (grey) its outer loop, the
collinear points dropped, written to data/templates/loft_panels/<test>.json.

    python tools/tna/polygon_engineering_datasets.py <PolygonEngineering/data> <wood/data/templates/loft_panels>
"""

import glob
import json
import pathlib
import re
import sys

import rhino3dm


def loops(brep):
    """Every face's outer loop, its corners in order, points on a straight run dropped."""
    polygons = []
    for face in brep.Faces:
        loop = face.OuterLoop
        points = []
        for k in range(loop.TrimCount):
            trim = loop.Trims[k]
            p = brep.Vertices[trim.StartVertexIndex].Location
            points.append([p.X, p.Y, p.Z])
        cleaned = []
        for k, p in enumerate(points):
            a, b = points[k - 1], points[(k + 1) % len(points)]
            u = [p[i] - a[i] for i in range(3)]
            v = [b[i] - p[i] for i in range(3)]
            cross = [u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]]
            length = sum(c * c for c in cross) ** 0.5
            if length > 1e-6 * max(1e-9, (sum(c * c for c in u) * sum(c * c for c in v)) ** 0.5):
                cleaned.append(p)
        polygons.append(cleaned)
    return polygons


source, target = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
target.mkdir(parents=True, exist_ok=True)
for path in sorted(glob.glob(str(source / "Test *.3dm"))):
    if "GOAL" in path:
        continue
    model = rhino3dm.File3dm.Read(path)
    breps = [(o.Attributes.ObjectColor, o.Geometry) for o in model.Objects if isinstance(o.Geometry, rhino3dm.Brep)]
    # the original surface is green, the offset grey
    top = [b for c, b in breps if c[1] > 200 and c[0] < 100]
    bottom = [b for c, b in breps if not (c[1] > 200 and c[0] < 100)]
    # the original surface is the one whose faces meet at shared corners; the offset splits them where many faces meet
    def split_corners(polygons):
        points = [p for polygon in polygons for p in polygon]
        return sum(1 for i, a in enumerate(points) for b in points[i + 1:] if 1e-6 < sum((x - y) ** 2 for x, y in zip(a, b)) ** 0.5 < 5.0)

    top_loops = [p for b in top for p in loops(b)]
    bottom_loops = [p for b in bottom for p in loops(b)]
    swapped = split_corners(top_loops) > 0 and split_corners(bottom_loops) == 0
    if swapped:
        top_loops, bottom_loops = bottom_loops, top_loops
    name = pathlib.Path(path).stem
    number = int(re.match(r"Test (\d+)", name).group(1))
    slug = re.sub(r"[^a-z0-9]+", "_", name.split("_", 1)[1].lower()).strip("_")
    out = {"name": name, "top": top_loops, "bottom": bottom_loops, "colours_swapped": swapped}
    (target / f"test_{number:02d}_{slug}.json").write_text(json.dumps(out, separators=(",", ":")))
    print(f"test_{number:02d}_{slug}", "top", len(out["top"]), "bottom", len(out["bottom"]), "colours swapped in the file" if swapped else "")
