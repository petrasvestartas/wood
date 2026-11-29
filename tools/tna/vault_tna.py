import json
import sys
from math import atan2

from compas.datastructures import Mesh
from compas.geometry import Point
from compas_tna.diagrams import ForceDiagram
from compas_tna.diagrams import FormDiagram
from compas_tna.equilibrium import horizontal_nodal
from compas_tna.equilibrium import vertical_from_zmax

from load_shell import load_shell

SHELL = "/home/user/petrasvestartas/wood/data/templates/materialisation_vault_shell.json"
per_side, rings, out = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]

# the given vault: its outer edge, its oculus and its heights
shell = load_shell(SHELL)
loops = sorted(shell.vertices_on_boundaries(), key=len)
oculus = [shell.vertex_coordinates(v) for v in loops[0][:-1]]
outer = [shell.vertex_coordinates(v) for v in loops[1][:-1]]
if sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(outer, outer[1:] + outer[:1])) < 0:
    outer = outer[::-1]
corners = [i for i, p in enumerate(outer) if p[2] < 1.0]
centre = [sum(p[k] for p in oculus) / len(oculus) for k in range(3)]


def ray_hit(origin, direction, polygon):
    """The nearest crossing of a ray from origin along direction with a closed polygon in plan."""
    best, hit = None, None
    for a, b in zip(polygon, polygon[1:]):
        ex, ey = b[0] - a[0], b[1] - a[1]
        den = direction[0] * ey - direction[1] * ex
        if abs(den) < 1e-12:
            continue
        t = ((a[0] - origin[0]) * ey - (a[1] - origin[1]) * ex) / den
        s = ((a[0] - origin[0]) * direction[1] - (a[1] - origin[1]) * direction[0]) / den
        if t > 0 and 0 <= s <= 1 and (best is None or t < best):
            best, hit = t, [origin[0] + direction[0] * t, origin[1] + direction[1] * t, 0.0]
    return hit


def along(polyline, start, end, t):
    """The point a share t of the way along the closed polyline from index start to index end, by arc length."""
    points = [polyline[(start + k) % len(polyline)] for k in range((end - start) % len(polyline) + 1)]
    lengths = [Point(*a).distance_to_point(Point(*b)) for a, b in zip(points, points[1:])]
    target = t * sum(lengths)
    for (a, b), length in zip(zip(points, points[1:]), lengths):
        if target <= length or length == lengths[-1]:
            s = 0.0 if length == 0 else min(1.0, target / length)
            return [a[k] + (b[k] - a[k]) * s for k in range(3)]
        target -= length
    return points[-1]


# 1. pattern: radials from the oculus to the outer edge, per_side of them between two corners, and rings between
corners = sorted(corners, key=lambda i: atan2(outer[i][1] - centre[1], outer[i][0] - centre[0]))
outer_points = []
for c in range(4):
    for k in range(per_side):
        outer_points.append(along(outer, corners[c], corners[(c + 1) % 4], k / per_side))
oculus_xy = [[p[0], p[1], 0.0] for p in oculus] + [[oculus[0][0], oculus[0][1], 0.0]]
inner_points = []
for p in outer_points:
    inner_points.append(ray_hit(centre, [p[0] - centre[0], p[1] - centre[1]], oculus_xy))
n = len(outer_points)
vertices = []
for j in range(rings + 1):
    for i in range(n):
        a, b = inner_points[i], outer_points[i]
        vertices.append([a[0] + (b[0] - a[0]) * j / rings, a[1] + (b[1] - a[1]) * j / rings, 0.0])
faces = [[j * n + i, (j + 1) * n + i, (j + 1) * n + (i + 1) % n, j * n + (i + 1) % n] for j in range(rings) for i in range(n)]
mesh = Mesh.from_vertices_and_faces(vertices, faces)
if sum(mesh.face_normal(f)[2] for f in mesh.faces()) < 0:
    mesh.flip_cycles()
form = FormDiagram.from_mesh(mesh)

# 2. supports: the four corners, and where the oculus comes down to the ground
drop = [p for p in oculus if p[2] < 1.0]
drop_point = [sum(p[k] for p in drop) / len(drop) for k in range(3)]
nearest = sorted(range(n), key=lambda i: Point(*inner_points[i]).distance_to_point(Point(drop_point[0], drop_point[1], 0)))[:int(sys.argv[5]) if len(sys.argv) > 5 else 1]
foot = int(sys.argv[6]) if len(sys.argv) > 6 and sys.argv[6].isdigit() else 0
supports = [rings * n + (c * per_side + k) % n for c in range(4) for k in range(-foot, foot + 1)] + nearest
openings_from = [(c * per_side + foot) % n for c in range(4)]
form.vertices_attribute("is_support", True, keys=supports)

# 3. relax the open edges into equilibrium, every side of the outer edge to the sag of the given vault's side
from compas.geometry import Line
from compas.itertools import pairwise
from compas_tna.equilibrium import relax_boundary_openings


def sag_of(points):
    span = Line(points[0], points[-1])
    return max(Point(*p).distance_to_line(span) for p in points[1:-1]) / span.length


targets = []
for c in range(4):
    side = [outer[(corners[c] + k) % len(outer)] for k in range((corners[(c + 1) % 4] - corners[c]) % len(outer) + 1)]
    targets.append(sag_of([[p[0], p[1], 0.0] for p in side]))
openings = [[rings * n + (c * per_side + k) % n for k in range(foot, per_side + 1 - foot)] for c in range(4)]
# and the oculus to the plan area of the given vault's oculus
def area_of(points):
    return 0.5 * abs(sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(points, points[1:] + points[:1])))


hole = list(range(n))
hole_target = area_of([[p[0], p[1]] for p in oculus])
relax_boundary_openings(form, supports)
for _ in range(30):
    sags = [sag_of([form.vertex_coordinates(v) for v in opening]) for opening in openings]
    hole_area = area_of([form.vertex_coordinates(v)[:2] for v in hole])
    if all(abs(value - target) < 0.005 for value, target in zip(sags, targets)) and abs(hole_area / hole_target - 1) < 0.02:
        break
    for value, target, opening in zip(sags, targets, openings):
        for edge in pairwise(opening):
            form.edge_attribute(edge, "q", form.edge_attribute(edge, "q") * value / target)
    for edge in pairwise(hole + hole[:1]):
        if form.has_edge(edge):
            form.edge_attribute(edge, "q", form.edge_attribute(edge, "q") * (hole_area / hole_target) ** 0.5)
    relax_boundary_openings(form, supports)
print("sags", [round(s, 3) for s in sags], "targets", [round(t, 3) for t in targets], "oculus area", round(hole_area / hole_target, 3))
# the rings spaced evenly again along every radial, between the relaxed oculus and the relaxed outer edge
keys = list(form.vertices())
middle = int(sys.argv[9]) if len(sys.argv) > 9 else rings
for i in range(n):
    a = form.vertex_coordinates(keys[i])
    b = form.vertex_coordinates(keys[middle * n + i])
    for j in range(1, middle):
        form.vertex_attributes(keys[j * n + i], "xyz", [a[0] + (b[0] - a[0]) * j / middle, a[1] + (b[1] - a[1]) * j / middle, 0.0])
form.vertices_attribute("z", 0)

if len(sys.argv) > 7:
    keys = list(form.vertices())
    for j in (rings - 2, rings - 1, rings):
        print("ring", j, [tuple(round(c) for c in form.vertex_coordinates(keys[j * n + i])[:2]) for i in (n - 1, 0, 1, 2)])
# 4-6. form diagram, force diagram, horizontal and vertical equilibrium
form.update_boundaries()
force = ForceDiagram.from_formdiagram(form)
horizontal_nodal(form, force, alpha=float(sys.argv[8]) if len(sys.argv) > 8 else 100, kmax=int(sys.argv[4]) if len(sys.argv) > 4 else 1500)
form, scale = vertical_from_zmax(form, zmax=max(p[2] for p in outer + oculus + [shell.vertex_coordinates(v) for v in shell.vertices()]))

edges = list(form.edges_where(_is_edge=True))
print("pattern", n, "radials", rings, "rings", "supports", len(supports))
print("largest angle deviation:", round(max(form.edges_attribute("_a", keys=edges)), 2))
bad = sorted(((form.edge_attribute(e, "_a"), e) for e in edges), reverse=True)[:12]
for a, (u, v) in bad:
    iu, iv = list(form.vertices()).index(u), list(form.vertices()).index(v)
    print("  bad", round(a, 1), "ring", iu // n, iv // n, "radial", iu % n, iv % n)
print("height range:", round(min(form.vertices_attribute("z")), 1), round(max(form.vertices_attribute("z")), 1))

# how far the thrust network is from the given vault, in height at the same plan point
from compas.geometry import closest_point_on_plane
shell_xyz = [shell.vertex_coordinates(v) for v in shell.vertices()]
diffs = []
for v in form.vertices():
    x, y, z = form.vertex_coordinates(v)
    near = min(shell_xyz, key=lambda p: (p[0] - x) ** 2 + (p[1] - y) ** 2)
    diffs.append(abs(near[2] - z))
print("height difference to the given vault: mean", round(sum(diffs) / len(diffs), 1), "max", round(max(diffs), 1))

loaded = [form.face_vertices(f) for f in form.faces_where(_is_loaded=True)]
keys = list(form.vertices())
index = {k: i for i, k in enumerate(keys)}
json.dump({
    "vertices": [form.vertex_coordinates(k) for k in keys],
    "faces": [[index[k] for k in f] for f in loaded],
    "supports": [index[k] for k in supports],
    "radials": n, "rings": rings, "per_side": per_side,
    "forces": {f"{index[u]},{index[v]}": form.edge_attribute((u, v), "_f") for u, v in edges},
}, open(out, "w"))
