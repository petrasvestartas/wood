import json
import sys

from compas.datastructures import Mesh
from compas.geometry import closest_point_on_polyline

d = json.load(open(sys.argv[1]))
mesh = Mesh.from_vertices_and_faces(d["vertices"], d["faces"])
edges = [[mesh.vertex_coordinates(v) for v in loop] for loop in mesh.vertices_on_boundaries()]
dense = mesh.subdivided("catmullclark", k=int(sys.argv[3]), fixed=list(mesh.vertices_on_boundary()))

# the boundary back on the thrust network's own edges: the scheme has no boundary rule
for loop in dense.vertices_on_boundaries():
    for v in loop[:-1]:
        p = dense.vertex_coordinates(v)
        polyline = min(edges, key=lambda e: min(sum((a - b) ** 2 for a, b in zip(q, p)) for q in e))
        dense.vertex_attributes(v, "xyz", closest_point_on_polyline(p, polyline))
# the inside smoothed a little so the edge's correction blends in
for _ in range(int(sys.argv[4]) if len(sys.argv) > 4 else 3):
    boundary = set(dense.vertices_on_boundary())
    moved = {}
    for v in dense.vertices():
        if v in boundary:
            continue
        nbrs = dense.vertex_neighbors(v)
        moved[v] = [sum(dense.vertex_coordinates(u)[k] for u in nbrs) / len(nbrs) for k in range(3)]
    for v, p in moved.items():
        q = dense.vertex_coordinates(v)
        dense.vertex_attributes(v, "xyz", [0.5 * (a + b) for a, b in zip(p, q)])
keys = list(dense.vertices())
index = {k: i for i, k in enumerate(keys)}
print("dense", dense.number_of_vertices(), dense.number_of_faces())
json.dump({"vertices": [dense.vertex_coordinates(k) for k in keys], "faces": [[index[k] for k in dense.face_vertices(f)] for f in dense.faces()]}, open(sys.argv[2], "w"))
