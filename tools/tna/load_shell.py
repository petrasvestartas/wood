import json
from compas.datastructures import Mesh


def load_shell(path):
    data = json.load(open(path))
    keys = sorted(data["vertex"], key=int)
    index = {k: i for i, k in enumerate(keys)}
    vertices = [[data["vertex"][k][c] for c in "xyz"] for k in keys]
    faces = [[index[str(v)] for v in f] for f in data["face"].values()]
    return Mesh.from_vertices_and_faces(vertices, faces)
