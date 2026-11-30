# Tiling {#templates_tiling}

[TOC]

Thin tiles laid flat on a vault, in `src/templates/tiling/`: a sail vault, `SailVault(SailGuide)`, the dome over a square room
filled in rings from its edge arches after the thin tile vaults of IW Lab; and a Guastavino barrel, `GuastavinoVault(GuastavinoGuide)`,
a shallow tile barrel on four brick piers with tie rods, the way one is built on a bench.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="#tiling_sail">
    <img src="templates_tiling_1_sail_vault_all.webp" alt="Sail Vault">
    <span class="wood-card-title">Sail Vault</span>
  </a>
  <a class="wood-card" href="#tiling_sail_lips">
    <img src="templates_tiling_1_sail_vault_lips.webp" alt="Lips">
    <span class="wood-card-title">Lips</span>
  </a>
  <a class="wood-card" href="#tiling_sail_rings">
    <img src="templates_tiling_1_sail_vault_plan.webp" alt="Rings">
    <span class="wood-card-title">Rings</span>
  </a>
  <a class="wood-card" href="#tiling_guastavino">
    <img src="templates_tiling_2_guastavino_vault_all.webp" alt="Guastavino Barrel">
    <span class="wood-card-title">Guastavino Barrel</span>
  </a>
</div>

## Sail Vault {#tiling_sail}

A square room of 2400 mm roofed by part of a dome: the sphere through four edge arches over the room's sides, each rising a tenth
of the side, cut by the sides and standing on its four corners. Its crown is 463 mm over the corners, about a fifth of the side,
which gives the vault the flatness of a cross vault and the quick building of a sail vault. One layer of thin tiles
280 x 140 x 15 mm with 10 mm joints.

<div class="wood-pair-grid">
  <img src="templates_tiling_1_sail_vault_all.webp" alt="Sail vault">
  <img src="templates_tiling_1_sail_vault_front.webp" alt="Sail vault from the front">
</div>

### Surface {#tiling_sail_surface}

The dome's radius comes from the edge arches: each is the circle of its side with the edge rise at its middle, and the sphere
through all four has its centre under the crown, at the height of their centres.

![](templates/templates_tiling_1_sail_vault_surface.webp)

### Lips {#tiling_sail_lips}

The edge arches are laid first: a band of tiles one tile wide along every arch, the lips, mitred where two meet at a corner.

![](templates/templates_tiling_1_sail_vault_lips.webp)

### Rings {#tiling_sail_rings}

The vault is filled from the lips inward: every course is offset from the perimeter by a tile and a joint, measured along the
dome, and laid along the four sides, mitred at the diagonals with a joint, in running bond with the ring before it, until the last
ring closes the crown. Every tile is flat, tangent to the dome at its middle, and cut with `Mesh::cut_by_plane` to its ring, in
the middle of the joints around it, to its side between the diagonals and to the ground; a piece with less area than a 20 mm strip
across a tile is left out.

![](templates/templates_tiling_1_sail_vault_plan.webp)

| Parameter | Default | Description |
|---|---:|---|
| `side`, `edge_rise` | 2400 mm, 240 mm | The square room, and the rise of its edge arches. |
| `tile_length` x `tile_width` x `tile_thickness` | 280 x 140 x 15 mm | A tile; its length along a course, a course one tile wide. |
| `joint` | 10 mm | Between two tiles, along a course, between rings and at the mitres. |
| `min_piece` | 20 mm | A cut piece with less area than a strip this wide across a tile is left out. |

The example: a dome of radius 3343 mm, 9 rings with the lips, 36 lip tiles; 112 whole and 64 cut tiles, 4 pieces left out.

\include{lineno} templates_tiling_1_sail_vault.cpp

---

## Guastavino Barrel {#tiling_guastavino}

A tile barrel as it is built without centering: a circular barrel 900 mm between the springings with a 300 mm rise and 860 mm
deep, of thin tiles 280 x 140 x 15 mm laid flat in one layer with 10 mm joints. Every course is one tile wide and parallel to the
springing, laid from both springings at once toward the crown and closed there by a key cut to what is left; along the barrel the
courses are in running bond, three whole tiles beside two whole tiles and two halves.

<div class="wood-pair-grid">
  <img src="templates_tiling_2_guastavino_vault_all.webp" alt="Guastavino barrel">
  <img src="templates_tiling_2_guastavino_vault_front.webp" alt="Guastavino barrel from the front">
</div>

### Piers, Skewbacks and Tie Rods {#tiling_guastavino_supports}

Four piers of 240 x 115 x 65 mm bricks, two a course and turned every course, carry the barrel at its corners. On each pier a brick
is cut to the springing, its face toward the barrel square to the arch, so the courses bear on it. Two tie rods of 12 mm run across
the span through the top course of the piers, each held by an anchor plate on both outer faces: they take the barrel's thrust. A
rod is a `JointPinElement` that bores the bricks and plates it passes (`add_interaction` with its drill). The intrados, drawn here,
is the surface the tiles are laid on.

![](templates/templates_tiling_2_guastavino_vault_supports.webp)

### Plan {#tiling_guastavino_plan}

![](templates/templates_tiling_2_guastavino_vault_plan.webp)

| Parameter | Default | Description |
|---|---:|---|
| `span` x `rise` x `depth` | 900 x 300 x 860 mm | The intrados between the springings, and the barrel's length. |
| `tile_length` x `tile_width` x `tile_thickness` | 280 x 140 x 15 mm | A tile; its length along the barrel, a course one tile wide. |
| `joint`, `bed` | 10 mm, 10 mm | Between two tiles of a layer, and between two layers. |
| `layers` | 1 | More layers are laid the other way, from a course on the crown to cut courses at the springings, so each breaks the joints of the one under it. |
| `min_cut` | 20 mm | A cut course narrower than this is left to the mortar. |
| `brick_length` x `brick_width` x `brick_height` | 240 x 115 x 65 mm | The piers' bricks. |
| `pier_courses`, `skewback_height` | 4, 25 mm | The piers' courses, and the skewback's inner face up to the springing. |
| `rod_diameter`, `plate_size` x `plate_thickness` | 12 mm, 100 x 10 mm | The tie rods and their anchor plates. |

The example: 8 courses, 16 whole tiles, 4 half tiles and 7 cut tiles; 32 bricks.

\include{lineno} templates_tiling_2_guastavino_vault.cpp

## References {#tiling_references}

- M. W. Al Asali, Vaults from Buildings: thin tile vaulting from stabilized rubble tiles, IW Lab, 2021
  ([iw-lab.com](https://www.iw-lab.com/work/vaults-from-buildings-thin-tile-vaulting-from-stabilized-rubble-tiles)): edge arches of
  a tenth of the side built first, the vault filled from them.
- J. Ochsendorf, Guastavino Vaulting: The Art of Structural Tile, Princeton Architectural Press, 2010.
