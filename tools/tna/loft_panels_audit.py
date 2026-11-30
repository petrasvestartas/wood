"""Per PolygonEngineering dataset: the panels lofted, the walls paired by their shared top edge, and how many of those pairs
do not share a bottom edge: the walls whose holes the plugin drifted when it paired walls by their bottom edge.

    python tools/tna/loft_panels_audit.py templates/loft_panels/data/templates/loft_panels
"""

import json
import pathlib
import sys

from laika_py.mesh import Mesh
from laika_py.point import Point

for path in sorted(pathlib.Path(sys.argv[1]).glob("test_*.json")):
    data = json.loads(path.read_text())
    top = [[Point(*p) for p in polygon] for polygon in data["top"]]
    bottom = [[Point(*p) for p in polygon] for polygon in data["bottom"]]
    result = Mesh.loft_panels(top, bottom, 0.001)
    panels, pairs = result.panels, result.adjacency
    walls = sum(len(p.wall_faces) for p in panels)
    quads = sum(1 for p in panels for w in p.wall_faces if w.is_quad)
    drifting = 0
    for pair in pairs:
        wi = panels[pair.pi].wall_faces[pair.wi]
        wj = panels[pair.pj].wall_faces[pair.wj]
        drifting += sorted((wi.bot_v0, wi.bot_v1)) != sorted((wj.bot_v0, wj.bot_v1))
    print(f"{path.stem:42s} faces {len(top):4d}/{len(bottom):4d} panels {len(panels):4d} walls {walls:4d} quad {quads:4d} seams {len(pairs):4d} bottom-edge pairing would drift {drifting:4d}")
