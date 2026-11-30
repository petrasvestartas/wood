"""Steps 1 and 2 of Du, Van Mele and Block (IASS 2023) on the oculus vault: a quad mesh of near-square half-tile faces, then
the faces matched in pairs, one pair per tile, in herringbone. Step 3, the tiles, is the wood template TilingVault.

    python du_tiling.py <span mm> <out.json>

1. Quadrangulation: the vault grown past its open edges, remeshed field-aligned (Instant Meshes, the method QuadriFlow builds
   on) into quads of half a tile and a joint, then squared up on the vault (Shape-Up, a square of that side fitted to every
   face and the faces averaged back onto the vault).
2. Matching: every face labelled with its place in the herringbone, (i + j) mod 4 of its grid walked from the crown, and the
   faces paired by a binary integer program (HiGHS): the most pairs, a pair rewarded where it is the herringbone's.
"""
import json
import sys
from collections import defaultdict
from collections import deque
from pathlib import Path

import igl
import numpy as np
import pynanoinstantmeshes
import scipy.sparse
from scipy.optimize import Bounds
from scipy.optimize import LinearConstraint
from scipy.optimize import milp

SURFACE = Path(__file__).resolve().parents[2] / "data" / "templates" / "tiling_vault_surface.json"
TILE, WIDTH, JOINT = 280.0, 140.0, 10.0
CELL = 0.5 * (TILE + JOINT)
GROWTH, RINGS = 100.0, 4
SQUARE_UP = 60
OVER = 40.0
HERRINGBONE = 2.0
BEND = 12.0


def load_surface(path, span):
    data = json.load(open(path))
    keys = sorted(data["vertex"], key=int)
    index = {key: i for i, key in enumerate(keys)}
    vertices = np.array([[data["vertex"][k][c] for c in "xyz"] for k in keys])
    faces = [[index[str(v)] for v in data["face"][k]] for k in sorted(data["face"], key=int)]
    vertices *= span / (vertices[:, 0].max() - vertices[:, 0].min())
    return vertices, faces


def triangles(faces):
    return np.array([t for f in faces for t in ([f[0], f[1], f[2]], [f[0], f[2], f[3]])], dtype=np.int64)


def boundary_loops(faces):
    count = defaultdict(int)
    for f in faces:
        for k in range(len(f)):
            count[tuple(sorted((f[k], f[(k + 1) % len(f)])))] += 1
    after = {}
    for f in faces:
        for k in range(len(f)):
            a, b = f[k], f[(k + 1) % len(f)]
            if count[tuple(sorted((a, b)))] == 1:
                after[a] = b
    loops, seen = [], set()
    for start in after:
        if start in seen:
            continue
        loop, v = [start], after[start]
        seen.add(start)
        while v != start:
            loop.append(v)
            seen.add(v)
            v = after[v]
        loops.append(loop)
    return loops


def grown(vertices, faces):
    """The surface grown past its open edges by RINGS strips GROWTH wide, in its tangent plane, so the remesh covers it to the edge."""
    tris = triangles(faces)
    normals = np.zeros_like(vertices)
    face_normals = np.cross(vertices[tris[:, 1]] - vertices[tris[:, 0]], vertices[tris[:, 2]] - vertices[tris[:, 0]])
    for k in range(3):
        np.add.at(normals, tris[:, k], face_normals)
    normals /= np.linalg.norm(normals, axis=1)[:, None]
    around = defaultdict(list)
    for f in faces:
        for v in f:
            around[v].extend(f)
    points = list(vertices)
    strips = []
    for loop in boundary_loops(faces):
        edge = np.array([vertices[v] for v in loop])
        out = np.cross(np.roll(edge, -1, 0) - np.roll(edge, 1, 0), normals[loop])
        out /= np.linalg.norm(out, axis=1)[:, None]
        inner = np.array([np.mean([vertices[u] for u in around[v]], axis=0) for v in loop])
        if np.einsum("ij,ij->i", out, edge - inner).sum() < 0:
            out = -out
        for _ in range(20):
            out = 0.5 * out + 0.25 * (np.roll(out, 1, 0) + np.roll(out, -1, 0))
            out /= np.linalg.norm(out, axis=1)[:, None]
        # narrower where the edge runs close to another part of itself, as the oculus does where it comes down, so the strips
        # off its two sides do not cross the opening into each other
        along = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(edge, axis=0), axis=1))])
        gap = np.full(len(loop), np.inf)
        for k in range(len(loop)):
            apart = np.minimum(np.abs(along - along[k]), along[-1] - np.abs(along - along[k]))
            far = apart > 4 * GROWTH * RINGS
            if far.any():
                gap[k] = np.linalg.norm(edge[far] - edge[k], axis=1).min()
        width = np.minimum(GROWTH, 0.4 * gap / RINGS)
        previous = loop
        for r in range(1, RINGS + 1):
            ring = []
            for k in range(len(loop)):
                points.append(edge[k] + out[k] * width[k] * r)
                ring.append(len(points) - 1)
            n = len(loop)
            strips += [[previous[(k + 1) % n], previous[k], ring[k], ring[(k + 1) % n]] for k in range(n)]
            previous = ring
    return np.array(points), triangles(faces + strips)


def square_up(quads, faces, vertices, tris):
    """Shape-Up: every face pulled to the square of side CELL that fits it best, the faces averaged, the points put back on the vault."""
    canon = np.array([[-1, -1], [1, -1], [1, 1], [-1, 1]]) * CELL / 2
    for _ in range(SQUARE_UP):
        total = np.zeros_like(quads)
        count = np.zeros(len(quads))
        for f in faces:
            p = quads[f]
            centre = p.mean(0)
            _, _, frame = np.linalg.svd(p - centre)
            flat = np.stack([(p - centre) @ frame[0], (p - centre) @ frame[1]], 1)
            d1, d2 = flat[1] - flat[0], flat[2] - flat[1]
            square = canon if d1[0] * d2[1] - d1[1] * d2[0] > 0 else canon[::-1].copy()
            u, _, vt = np.linalg.svd(square.T @ flat)
            turn = (u @ vt).T
            if np.linalg.det(turn) < 0:
                vt[1] *= -1
                turn = (u @ vt).T
            fitted = square @ turn.T
            for k, v in enumerate(f):
                total[v] += centre + fitted[k, 0] * frame[0] + fitted[k, 1] * frame[1]
                count[v] += 1
        moved = count > 0
        quads[moved] = total[moved] / count[moved][:, None]
        _, _, quads = igl.point_mesh_squared_distance(quads, vertices, tris)
    return quads


def across(faces):
    owner = {}
    for i, f in enumerate(faces):
        for k in range(4):
            owner[(f[k], f[(k + 1) % 4])] = i
    return owner


def side(faces, owner, i, j):
    f = faces[i]
    for k in range(4):
        if owner.get((f[(k + 1) % 4], f[k])) == j:
            return k
    return None


def herringbone_partners(faces, keep, root):
    """Every face's partner in the herringbone of its grid, walked breadth first from root: s = (i + j) mod 4 pairs along +i, -i, +j, -j."""
    owner = across(faces)
    frame, grid = {root: 0}, {root: (0, 0)}
    queue = deque([root])
    while queue:
        a = queue.popleft()
        f, k0, (i, j) = faces[a], frame[a], grid[a]
        for k in range(4):
            b = owner.get((f[(k + 1) % 4], f[k]))
            if b is None or not keep[b] or b in frame:
                continue
            r = (k - k0) % 4
            step = [(1, 0), (0, 1), (-1, 0), (0, -1)][r]
            frame[b] = (side(faces, owner, b, a) - (r + 2)) % 4
            grid[b] = (i + step[0], j + step[1])
            queue.append(b)
    partner = {}
    for a, k0 in frame.items():
        k = (k0 + [0, 2, 1, 3][(grid[a][0] + grid[a][1]) % 4]) % 4
        f = faces[a]
        partner[a] = owner.get((f[(k + 1) % 4], f[k]))
    return partner


def normals(quads, faces):
    """Every face's unit normal, the sum of its two diagonals' cross product."""
    n = np.array([np.cross(quads[f[2]] - quads[f[0]], quads[f[3]] - quads[f[1]]) for f in faces])
    return n / np.linalg.norm(n, axis=1)[:, None]


def matching(faces, keep, partner, normal):
    """The binary integer program: one pair at most per face, the most pairs, each herringbone pair worth HERRINGBONE more; no
    pair of faces bent more than BEND to each other, where one flat tile would stand off the vault, those left half tiles."""
    owner = across(faces)
    pairs = sorted({(min(i, j), max(i, j)) for (a, b), i in owner.items() if (j := owner.get((b, a))) is not None and keep[i] and keep[j]})
    pairs = [(a, b) for a, b in pairs if normal[a] @ normal[b] > np.cos(np.radians(BEND))]
    reward = np.array([1.0 if partner.get(a) == b and partner.get(b) == a else 0.0 for a, b in pairs])
    rows = [f for pair in pairs for f in pair]
    cols = [e for e in range(len(pairs)) for _ in range(2)]
    once = scipy.sparse.csr_matrix((np.ones(len(rows)), (rows, cols)), shape=(len(faces), len(pairs)))
    result = milp(-(1.0 + HERRINGBONE * reward), constraints=[LinearConstraint(once, -np.inf, 1)], integrality=np.ones(len(pairs)), bounds=Bounds(0, 1))
    return [pairs[e] for e in range(len(pairs)) if result.x[e] > 0.5]


span, out = float(sys.argv[1]), sys.argv[2]
vertices, faces = load_surface(SURFACE, span)
tris = triangles(faces)

# 1. quadrangulation: the grown vault remeshed at twice the cell and split into four, then squared up on the vault
grown_vertices, grown_tris = grown(vertices, faces)
quads, quad_faces = pynanoinstantmeshes.remesh(grown_vertices.astype(np.float32), grown_tris.astype(np.uint32), -1, rosy=4, posy=4, scale=2 * CELL, smooth_iter=2, deterministic=True)
quads, quad_faces = quads.astype(float), quad_faces.tolist()
quads = square_up(quads, quad_faces, grown_vertices, grown_tris)

# the faces over the vault: a corner within OVER of it
distance, _, _ = igl.point_mesh_squared_distance(quads, vertices, tris)
over = np.sqrt(distance) < OVER
keep = [any(over[v] for v in f) for f in quad_faces]
used = sorted({v for f, k in zip(quad_faces, keep) if k for v in f})
renumber = {v: i for i, v in enumerate(used)}
quad_faces = [[renumber[v] for v in f] for f, k in zip(quad_faces, keep) if k]
quads = quads[used]

# 2. matching: herringbone partners walked from the crown, then the integer program
centres = np.array([quads[f].mean(0) for f in quad_faces])
crown = int(np.argmax(centres[:, 2] - 0.2 * np.hypot(centres[:, 0], centres[:, 1])))
partner = herringbone_partners(quad_faces, [True] * len(quad_faces), crown)
pairs = matching(quad_faces, [True] * len(quad_faces), partner, normals(quads, quad_faces))
herringbone = sum(partner.get(a) == b and partner.get(b) == a for a, b in pairs)
print(f"{len(quad_faces)} faces, {len(pairs)} pairs ({herringbone} herringbone), {len(quad_faces) - 2 * len(pairs)} faces left single")
json.dump({"span": span, "cell": CELL, "vertices": np.round(quads, 3).tolist(), "faces": quad_faces, "pairs": [list(p) for p in pairs]}, open(out, "w"))
