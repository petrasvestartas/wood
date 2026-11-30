# Tiling {#templates_tiling}

[TOC]

A vault tiled with one standard tile after Du, Van Mele and Block (IASS 2023), `TilingVault(TilingGuide)` in
`src/templates/tiling/`: every tile the same rigid 280 x 140 x 15 mm brick, laid in herringbone, cut only on the open edge and
where two tiles still meet at a reset line of the pattern. The vault is an oculus vault form-found with compas_tna on four corner
supports with the oculus brought down to the ground (`tools/tna`), 6 m square, its surface shown without thickness.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="#tiling_quadrangulation">
    <img src="templates_tiling_1_oculus_vault_quadrangulation.webp" alt="Quadrangulation">
    <span class="wood-card-title">1. Quadrangulation</span>
  </a>
  <a class="wood-card" href="#tiling_matching">
    <img src="templates_tiling_1_oculus_vault_matching.webp" alt="Matching">
    <span class="wood-card-title">2. Matching</span>
  </a>
  <a class="wood-card" href="#tiling_tiles">
    <img src="templates_tiling_1_oculus_vault_placed.webp" alt="Tiles">
    <span class="wood-card-title">3. Tiles</span>
  </a>
  <a class="wood-card" href="#tiling_vault">
    <img src="templates_tiling_1_oculus_vault_all.webp" alt="Tiled Oculus Vault">
    <span class="wood-card-title">Tiled Oculus Vault</span>
  </a>
</div>

## Parameters {#tiling_parameters}

| Parameter | Default | Description |
|---|---:|---|
| `tile_length` x `tile_width` x `thickness` | 280 x 140 x 15 mm | The one standard tile; a half tile is 140 x 140. |
| `joint` | 10 mm | Between every two tiles; a quad of step 1 is half a tile and half a joint, 145 mm. |
| `relaxation` | 3000 | Steps the tiles slide and turn on the vault toward a joint to every neighbour. |
| `max_turn_degrees` | 10 | The most a tile turns from where step 3 placed it, so the herringbone keeps its lines. |
| `min_piece_width` | 20 mm | A cut piece narrower than this is left out. |

`TilingGuide::oculus_vault()` reads the vault's surface (`data/templates/tiling_vault_surface.json`) and the quads and pairs of
steps 1 and 2 (`data/templates/tiling_vault_du.json`), and scales the surface to the span the quads were made on.

---

## Tiled Oculus Vault {#tiling_vault}

The paper's three steps: a quad mesh of near-square faces half a tile wide (1), the faces matched in pairs, one pair per tile (2),
and a rigid tile on every pair (3). Steps 1 and 2 are `tools/tiling/du_tiling.py`, run once into the data file, as the form finding
is; step 3 and what follows it are the constructor.

<div class="wood-pair-grid">
  <img src="templates_tiling_1_oculus_vault_all.webp" alt="Tiled oculus vault">
  <img src="templates_tiling_1_oculus_vault_plan.webp" alt="Tiled oculus vault in plan">
</div>

### Surface {#tiling_surface}

The thrust network subdivided, the surface every tile is laid on (`Closest::mesh_point_aabb`), drawn without thickness.

![](templates/templates_tiling_1_oculus_vault_surface.webp)

### 1. Quadrangulation {#tiling_quadrangulation}

The vault is grown 400 mm past its open edges in its tangent plane, less where an edge runs close to another part of itself as the
oculus does where it comes down, so the quads cover it to the edge. It is remeshed field-aligned (Instant Meshes, the method
QuadriFlow builds on; the paper uses QuadriFlow) at twice the cell and split into four, so every quad is near a square of half a tile
and half a joint, 145 mm, with few singularities. The quads are then squared up on the vault (Shape-Up: the square that fits every
face best, the faces averaged, the corners put back on the vault). The faces with a corner over the vault are kept.

![](templates/templates_tiling_1_oculus_vault_quadrangulation.webp)

### 2. Matching {#tiling_matching}

Every two neighbouring quads may become a tile; a binary integer program (HiGHS; the paper uses Gurobi) takes the most pairs with no
quad in two. The pattern is a reward in its objective, as the paper's staggered and running-bond terms are: every quad is labelled
with its place in the herringbone, (i + j) mod 4 of its grid walked from the crown, which says along which side it pairs, and a pair
that agrees with both labels is worth three instead of one. Two quads bent more than 12 degrees to each other are never paired:
one flat tile on them would stand off the vault, so where the vault folds tight, as in the funnel where the oculus comes down, they
stay half tiles and run down it in courses. Where the walk meets itself around the oculus and a singularity, the
labels disagree: a reset line, along which the herringbone stops and quads are left single, as on the glass vault the paper cites.
The example: 1823 quads, 835 pairs, 751 of them herringbone, 153 quads left single.

![](templates/templates_tiling_1_oculus_vault_matching.webp)

### 3. Tiles {#tiling_tiles}

A rigid standard tile on every pair, at the middle of its two quads' centres, its length along them, on the plane of their corners
(their Newell normals summed), resting on the vault; a half tile on every quad left single. Placed so, a third of the neighbouring
tiles overlap and some joints open to 30 mm: the quads cannot all be squares of one size on a doubly curved vault, as the paper
finds on its more curved shell.

![](templates/templates_tiling_1_oculus_vault_placed.webp)

### Relaxed and Cut {#tiling_cuts}

Every tile slides on the vault and turns at most `max_turn_degrees`, step by step: every two neighbours are pushed apart or pulled
together along the axis that separates them most, half each, and turned about where they meet, until the joint between them is
`joint` wide. A tile past the open edge slides on the vault's tangent plane there, so the edge tiles move off rather than press the
rest together. Then a tile with a corner off the vault is cut to the vault's faces around it laid into its plane, a tile still
overlapping a lower neighbour by more than a millimetre is cut a joint off it, a half tile before a whole one, and a piece narrower
than `min_piece_width` is left out. Every tile is flat, its thickness up from the vault, raised where the vault bulges above it.

<div class="wood-pair-grid">
  <img src="templates_tiling_1_oculus_vault_closeup.webp" alt="Herringbone at the crown">
  <img src="templates_tiling_1_oculus_vault_corner.webp" alt="A corner support">
</div>

The funnel where the oculus comes down to the ground, from above: half tiles in courses down it.

![](templates/templates_tiling_1_oculus_vault_drop_down.webp)

The example: 507 whole tiles and 60 half tiles, 347 tiles cut on the open edge and 123 at a reset line, 25 pieces left out; the
joints 8.7 mm in the median and 95 % under 13.6 mm, 9 wider than 20 mm. The tiles lie on the vault's upper face; under the arch
where the oculus comes down, the funnel's lower face shows bare, as on a built vault.

\include{lineno} templates_tiling_1_oculus_vault.cpp

## References {#tiling_references}

- C. Du, T. Van Mele and P. Block, "Tile patterning on free-form surfaces that reduces tile cutting", IASS Annual Symposium 2023,
  Melbourne: quadrangulation, matching by binary integer programming, and tile generation
  ([github.com/duchaoyu/Tiling_pattern](https://github.com/duchaoyu/Tiling_pattern), the matching scripts).
- W. Jakob, M. Tarini, D. Panozzo and O. Sorkine-Hornung, "Instant Field-Aligned Meshes", ACM Transactions on Graphics 34(6), 2015.
- S. Bouaziz, M. Deuss, Y. Schwartzburg, T. Weise and M. Pauly, "Shape-Up: Shaping Discrete Geometry with Projections", Computer
  Graphics Forum 31(5), 2012.
