# Tiling {#templates_tiling}

[TOC]

Thin tiles laid flat on a vault, in `src/templates/tiling/`: a tile vault after IW Lab, `SailVault(SailGuide)`, a cross vault
blended with a sail vault over a rectangular room, its edge arches built first as thick lips and its web laid in rings of whole tiles
from them; and a Guastavino barrel, `GuastavinoVault(GuastavinoGuide)`, a shallow tile barrel. Both are their tiles alone, standing on
the ground.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="#tiling_sail">
    <img src="templates_tiling_1_sail_vault_all.webp" alt="Tile Vault">
    <span class="wood-card-title">Tile Vault</span>
  </a>
  <a class="wood-card" href="#tiling_sail_lips">
    <img src="templates_tiling_1_sail_vault_lips.webp" alt="Lips">
    <span class="wood-card-title">Lips</span>
  </a>
  <a class="wood-card" href="#tiling_sail_web">
    <img src="templates_tiling_1_sail_vault_plan.webp" alt="Web">
    <span class="wood-card-title">Web</span>
  </a>
  <a class="wood-card" href="#tiling_guastavino">
    <img src="templates_tiling_2_guastavino_vault_all.webp" alt="Guastavino Barrel">
    <span class="wood-card-title">Guastavino Barrel</span>
  </a>
</div>

## Tile Vault {#tiling_sail}

A thin tile vault after IW Lab's vaults from rubble tiles: a room of 4200 x 3300 mm roofed by a cross vault blended with a sail
vault, its sections catenaries, standing on its four corners. The four edge arches rise 420 mm, a tenth of the long side; the
centre rises 630 mm, 0.15 of it, a little over the arches, so the vault keeps the flatness of a cross vault and the quick
building of a sail vault. Tiles 280 x 140 x 15 mm, 10 mm joints and beds, every tile whole.

<div class="wood-pair-grid">
  <img src="templates_tiling_1_sail_vault_all.webp" alt="Tile vault">
  <img src="templates_tiling_1_sail_vault_front.webp" alt="Tile vault, front elevation">
</div>

### Surface {#tiling_sail_surface}

Each edge arch is a catenary over its side; the vault is the blend of the two families of arches, the cross vault's and the sail
vault's: its height is the long sides' arch plus the short sides' arch plus their product scaled so the centre reaches its rise, so
on every edge it is that edge's arch and every section through it is a catenary.

![](templates/templates_tiling_1_sail_vault_surface.webp)

### Lips {#tiling_sail_lips}

The edge arches are built first, on formwork, as thick lips: every edge arch is extruded outward, level and square to its side,
and tiles are laid along the arch on that extrusion, two courses wide, in two layers, the second breaking the joints of the first. The lips stand outside the vault, not on it; the web is laid against
their inner edge.

![](templates/templates_tiling_1_sail_vault_lips.webp)

### Web {#tiling_sail_web}

The web is laid on the vault from the edge arches inward without formwork, in two layers, in rings of courses offset from the
perimeter, measured along the vault's middle sections, each ring resting on the one before it, until the long sides meet and a
course along the middle closes the vault. Every course is laid from its middle out, a tile or a joint on the middle by turns, so each
ring breaks the joints of the one before it.

At the diagonals the courses of two sides interlock: one runs through the corner, the other stops a joint short of it, and the
sides change every ring and every layer, as a brick corner is bonded. Each end of a course is closed by a tile cut to what is left
when that is three quarters of a tile at least; a shorter rest is spread over the course's joints, so no square piece is laid and
no corner is left open.

![](templates/templates_tiling_1_sail_vault_plan.webp)

The second layer is turned square to the first: its tiles lie across its rings, which are a tile long wide, so its joints cross
the first layer's, as in a Catalan vault.

![](templates/templates_tiling_1_sail_vault_second_layer.webp)

The first layer of the web on the lips.

![](templates/templates_tiling_1_sail_vault_first_layer.webp)

| Parameter | Default | Description |
|---|---:|---|
| `length` x `width` | 4200 x 3300 mm | The room, the long side along x. |
| `edge_rise`, `crown`, `catenary` | 420 mm, 630 mm, 1 | The edge arches' rise, the centre's, and the catenaries' shape. |
| `tile_length` x `tile_width` x `tile_thickness` | 280 x 140 x 15 mm | A tile; a course is one tile wide. |
| `joint`, `bed` | 10 mm, 10 mm | Between two tiles of a layer, and between two layers. |
| `lip_courses`, `long_lip_layers`, `short_lip_layers` | 2, 2, 2 | The lips' width in courses on the arches' extrusions, and their layers over the long and short sides. |
| `web_layers` | 2 | The web's layers, every other one turned square. |

The example: 11 rings, 208 lip tiles and 642 web tiles, 76 of them cut to length at the ends of their courses.

\include{lineno} templates_tiling_1_sail_vault.cpp

---

## Guastavino Barrel {#tiling_guastavino}

A tile barrel as it is built without centering: a circular barrel 900 mm between the springings with a 300 mm rise and 860 mm
deep, of thin tiles 280 x 140 x 15 mm laid flat in two layers with 10 mm joints and a 10 mm bed, springing from the ground. Every course is one tile wide and parallel to the
springing, laid from both springings at once toward the crown and closed there by a key cut to what is left; along the barrel every
course alternates its bond with the next, three whole tiles beside two whole tiles and two halves, so no joint lines up with the
next course's.

<div class="wood-pair-grid">
  <img src="templates_tiling_2_guastavino_vault_all.webp" alt="Guastavino barrel">
  <img src="templates_tiling_2_guastavino_vault_front.webp" alt="Guastavino barrel, front elevation">
</div>

The first layer alone; the second is laid the other way, from a course on the crown out to cut courses at the springings, so
its joints fall between the first layer's.

![](templates/templates_tiling_2_guastavino_vault_first_layer.webp)

### Intrados {#tiling_guastavino_intrados}

The circle through both springings and the crown, the surface the tiles are laid on, each flat and tangent to it at its middle.

![](templates/templates_tiling_2_guastavino_vault_intrados.webp)

### Plan {#tiling_guastavino_plan}

![](templates/templates_tiling_2_guastavino_vault_plan.webp)

| Parameter | Default | Description |
|---|---:|---|
| `span` x `rise` x `depth` | 900 x 300 x 860 mm | The intrados between the springings, and the barrel's length. |
| `tile_length` x `tile_width` x `tile_thickness` | 280 x 140 x 15 mm | A tile; its length along the barrel, a course one tile wide. |
| `joint`, `bed` | 10 mm, 10 mm | Between two tiles of a layer, and between two layers. |
| `layers` | 2 | The second is laid the other way, from a course on the crown to cut courses at the springings, so its joints fall between the first's. |
| `min_cut` | 20 mm | A cut course narrower than this is left to the mortar. |

The example: 8 courses, 16 whole tiles, 4 half tiles and 7 cut tiles.

\include{lineno} templates_tiling_2_guastavino_vault.cpp

## References {#tiling_references}

- M. W. Al Asali, Vaults from Buildings: thin tile vaulting from stabilized rubble tiles, IW Lab, 2021
  ([iw-lab.com](https://www.iw-lab.com/work/vaults-from-buildings-thin-tile-vaulting-from-stabilized-rubble-tiles)): the cross and sail
  vault blend, edge arches of a tenth of the side built first in layers, the web filled from them without cutting tiles.
- J. Ochsendorf, Guastavino Vaulting: The Art of Structural Tile, Princeton Architectural Press, 2010.
