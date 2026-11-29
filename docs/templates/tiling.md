# Tiling {#templates_tiling}

[TOC]

A vault tiled in patches with one standard tile, `TilingVault(TilingGuide)` in `src/templates/tiling/`, after Du, Van Mele and Block
(IASS 2023): identical tiles everywhere, cut only where they must be, along the seams between
patches, along the open edges and where the vault bends too much under a tile. The vault is an oculus vault form-found with
compas_tna on four corner supports with one node of the oculus brought down to the ground (`tools/tna`), 6 m square, its surface
shown without thickness. Every tile is 280 x 140 x 15 mm with 10 mm joints.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="#tiling_vault">
    <img src="templates_tiling_1_oculus_vault_all.webp" alt="Tiled Oculus Vault">
    <span class="wood-card-title">Tiled Oculus Vault</span>
  </a>
  <a class="wood-card" href="#tiling_band">
    <img src="templates_tiling_1_oculus_vault_band.webp" alt="Oculus Band">
    <span class="wood-card-title">Oculus Band</span>
  </a>
  <a class="wood-card" href="#tiling_patches">
    <img src="templates_tiling_1_oculus_vault_patches.webp" alt="Herringbone Patches">
    <span class="wood-card-title">Herringbone Patches</span>
  </a>
  <a class="wood-card" href="#tiling_cuts">
    <img src="templates_tiling_1_oculus_vault_closeup.webp" alt="Seams and Cuts">
    <span class="wood-card-title">Seams and Cuts</span>
  </a>
</div>

## Parameters {#tiling_parameters}

| Parameter | Default | Description |
|---|---:|---|
| `tile_length` x `tile_width` x `thickness` | 280 x 140 x 15 mm | The one standard tile. |
| `joint` | 10 mm | Between every two tiles, at the seams and at the band. |
| `band_courses` | 3 | Running-bond courses around the oculus. |
| `patches_per_side` | 2 | Herringbone patches between two corner radials. |
| `herringbone_degrees` | 45 | The herringbone turned from the patch's inner edge. |
| `fit_tolerance` | 5 mm | How far a standard tile's corner may land from its cell's corner: half a joint, so no two tiles touch. |
| `min_cut_width` | 10 mm | A piece narrower than this is left out. |
| `sampling` | 8 | Points per network edge along the oculus, the band's curves and the patches' rows. |

`TilingGuide::oculus_vault(span)` reads the thrust network and its subdivided surface from `data/templates` and scales them to
`span` (6000 mm): a funicular form stays funicular scaled.

---

## Tiled Oculus Vault {#tiling_vault}

The constructor is the recipe: the surface, then the band around the oculus, then the field patches.

<div class="wood-pair-grid">
  <img src="templates_tiling_1_oculus_vault_all.webp" alt="Tiled oculus vault">
  <img src="templates_tiling_1_oculus_vault_plan.webp" alt="Tiled oculus vault in plan">
</div>

### Surface {#tiling_surface}

The thrust network subdivided, the surface every tile is laid on and projected to (`Closest::mesh_point_aabb`). It is drawn
without thickness, a tile's thickness under the tiles' bed: the mortar a flat tile's edge sinks into where the vault bends.

![](templates/templates_tiling_1_oculus_vault_surface.webp)

### Oculus Band {#tiling_band}

Three running-bond courses around the oculus. The courses lie between curves half a course apart: every point of the oculus edge is
walked on the vault straight away from its closest point of the edge until it is that far from the edge, so the curves stay true
offsets and meet in a mitre where the oculus comes down to the ground instead of looping. A course is measured along the longer of
its two curves, so no tile is longer than the standard tile on either side; it starts at the drop-down, every other course half a
tile on, and what is left is one or two cut tiles before the drop-down. Around the small oculus the courses taper, so most band
tiles are standard tiles trimmed to their cell; at the drop-down both ends of a course are trimmed half a joint off the mitre.

<div class="wood-pair-grid">
  <img src="templates_tiling_1_oculus_vault_band.webp" alt="Oculus band">
  <img src="templates_tiling_1_oculus_vault_drop_down.webp" alt="The band's mitre at the drop-down, in plan">
</div>

### Herringbone Patches {#tiling_patches}

Between the corner radials, from the band's outer curve to the open edge, `patches_per_side` patches side by side. A patch's sides
are the band's outer curve between where two network radials cross it, the open edge laid on the surface's own boundary, and the
two radials, the seams. Its grid is the Coons patch of the four sides laid on the vault.

Each patch is flattened (`PatchMap`): its grid unrolled triangle by triangle from the middle column, then relaxed to the lengths of
its edges and diagonals on the vault, no triangle let shrink below half its area so no cell turns over. A point of the plane maps
back onto the vault through the bilinear cell holding it. The herringbone is laid exactly in the plane: a tile along x at
m (a, a) + k (-(length + width + 2 joint), length - width), a = width + joint, and one along y at its end, so every two tiles
meet a joint apart; it is shifted over one period to keep the most tiles whole and the fewest narrow pieces.

![](templates/templates_tiling_1_oculus_vault_patches.webp)

### Seams and Cuts {#tiling_cuts}

The patch outline is moved in half a joint on the vault (the flat's own scale across each side), except on the open edge, and every
tile is clipped to it in the plane: a whole tile inside, a cut tile across a seam or an edge, none past them. Back on the vault a
whole tile is the rigid standard tile where its corners land within `fit_tolerance` of its mapped cell and no corner stands more
than its thickness off the vault; otherwise it is fitted, the standard tile cut to its cell. Every tile is flat, as every tile is
cut from a flat one, and one that would bend off its plane by more than its thickness is cut in two a joint apart.

<div class="wood-pair-grid">
  <img src="templates_tiling_1_oculus_vault_closeup.webp" alt="Band, herringbone and a seam">
  <img src="templates_tiling_1_oculus_vault_corner.webp" alt="A corner in plan">
</div>

The example's tiles: 96 in the band and 855 in the field, 408 standard, 419 cut and 135 fitted, the worst standard corner 4.7 mm
from its cell. No two tiles intersect; of 60000 points sampled on the surface all but 48 lie under a tile or in a joint at most
13 mm wide, the rest where three cuts meet at a seam, at most 50 mm across.

\include{lineno} templates_tiling_1_oculus_vault.cpp

## References {#tiling_references}

- C. Du, T. Van Mele and P. Block, IASS Annual Symposium 2023: tiling free-form vaults in patches with identical tiles,
  cut only at the patches' seams and edges ([github.com/duchaoyu/Tiling_pattern](https://github.com/duchaoyu/Tiling_pattern)).
