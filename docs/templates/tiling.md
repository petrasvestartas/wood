# Tiling {#templates_tiling}

[TOC]

Free-form brick and tile pattern shells in `src/templates/tiling/`: every template is a session built from `TilingGuide` (`TilingShell(TilingGuide)` / `tile_shell(TilingGuide)`) in `tiling_guide.h` and `tiling.h`. Pure-C++ seamless field-guided quad remeshing (`Directional` power-field alignment + curl-reduced seamless parameterization + exact integer-grid polygon tracing, Vaxman) and `ShapeUp` local-global squareness regularization (Bouaziz et al., SGP 2012) paired with Binary Integer Programming brick matching (Du, Van Mele &amp; Block, IASS 2023), alongside constant-bed-height geodesic-coordinate running-bond courses (`GEODESIC_COURSES`, Adiels, Ander &amp; Williams, IASS 2017), materialise free-form funicular oculus shells and cantilevered three-support tripod shells into planar-sided stereotomic blocks (`MERGED_BLOCKS`) and constant-size rectangular tiles (`STANDARD_TILES`).

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="#tiling_funicular_running">
    <img src="templates_tiling_1_brick_tiling_funicular_running.webp" alt="Funicular Running-Bond Blocks">
    <span class="wood-card-title">Funicular Running-Bond Blocks</span>
  </a>
  <a class="wood-card" href="#tiling_funicular_tiles">
    <img src="templates_tiling_1_brick_tiling_funicular_tiles.webp" alt="Funicular Standard Tiles">
    <span class="wood-card-title">Funicular Standard Tiles</span>
  </a>
  <a class="wood-card" href="#tiling_funicular_herringbone">
    <img src="templates_tiling_1_brick_tiling_funicular_herringbone.webp" alt="Funicular Herringbone Blocks">
    <span class="wood-card-title">Funicular Herringbone Blocks</span>
  </a>
  <a class="wood-card" href="#tiling_funicular_geodesic">
    <img src="templates_tiling_1_brick_tiling_funicular_geodesic.webp" alt="Funicular Polar Geodesic Courses">
    <span class="wood-card-title">Funicular Polar Geodesic Courses</span>
  </a>
  <a class="wood-card" href="#tiling_tripod_staggered">
    <img src="templates_tiling_1_brick_tiling_tripod_staggered.webp" alt="Tripod Staggered Blocks">
    <span class="wood-card-title">Tripod Staggered Blocks</span>
  </a>
  <a class="wood-card" href="#tiling_tripod_running">
    <img src="templates_tiling_1_brick_tiling_tripod_running.webp" alt="Tripod Running-Bond Tiles">
    <span class="wood-card-title">Tripod Running-Bond Tiles</span>
  </a>
  <a class="wood-card" href="#tiling_tripod_herringbone">
    <img src="templates_tiling_1_brick_tiling_tripod_herringbone.webp" alt="Tripod Herringbone Tiles">
    <span class="wood-card-title">Tripod Herringbone Tiles</span>
  </a>
  <a class="wood-card" href="#tiling_tripod_geodesic">
    <img src="templates_tiling_1_brick_tiling_tripod_geodesic.webp" alt="Tripod Geodesic Courses">
    <span class="wood-card-title">Tripod Geodesic Courses</span>
  </a>
  <a class="wood-card" href="#tiling_assembly_sequence">
    <img src="assembly_templates_tiling_1_brick_tiling_funicular_running.gif" alt="Assembly Sequence">
    <span class="wood-card-title">Assembly Sequence</span>
  </a>
</div>

## Parameters {#tiling_parameters}

| Parameter | Default | Description |
|---|---:|---|
| `pattern` | `RUNNING_BOND` | Bond topology: `STAGGERED`, `RUNNING_BOND`, `HERRINGBONE`, or `GEODESIC_COURSES`. |
| `materialisation` | `STANDARD_TILES` | Output geometry: `STANDARD_TILES` (2h × h × t constant-size bricks) or `MERGED_BLOCKS` (watertight planar-sided blocks). |
| `tile_width` | `140.0` mm | Target quad edge or geodesic bed-joint height `h` (full brick length is `2 * tile_width`). |
| `thickness` | `28.0` mm | Oriented brick or stereotomic block thickness. |
| `shell_thickness` | `24.0` mm | Closed manifold substrate shell thickness when `include_shell` is enabled. |
| `mortar_gap` | `6.0` mm | Clearance gap around constant-size standard tiles. |
| `orientation_degrees` | `0.0` deg | Rotation offset of the 4-RoSy direction field (e.g. `0` or `45`). |
| `shapeup_iterations` | `60` | `ShapeUp` local-global squareness regularization iterations (`0` disables). |
| `penalty_weight` / `reward_weight` | `0.35` / `0.30` | BIP penalty against stack-bond joints and reward for running-bond / herringbone pairs. |
| `border_weight` | `0.60` | BIP matching weight (< 1) on boundary quads so cut half-tiles concentrate at borders. |
| `align_boundary` | `false` | Leaves the 4-RoSy field free at boundaries by default (Du et al. 2023). |
| `include_shell` | `true` | Emits the closed watertight manifold shell substrate underneath the tiles. |
| `polar_geodesics` | `true` | Seeds `GEODESIC_COURSES` from inner oculus holes when present. |
| `planar_sides` | `true` | Planarizes shared side-joint quads in `MERGED_BLOCKS` mode. |

---

## Free-Form Brick &amp; Tile Shells {#tiling_brick_shells}

### Funicular Running-Bond Blocks {#tiling_funicular_running}

<div class="wood-pair-grid">
  <img src="templates_tiling_1_brick_tiling_funicular_running.webp" alt="Funicular running-bond brick shell 3D view">
  <img src="templates_tiling_1_brick_tiling_funicular_running_bottom.webp" alt="Funicular running-bond brick shell top plan view">
</div>

### Funicular Standard Tiles {#tiling_funicular_tiles}

<div class="wood-pair-grid">
  <img src="templates_tiling_1_brick_tiling_funicular_tiles.webp" alt="Funicular standard tile shell 3D view">
  <img src="templates_tiling_1_brick_tiling_funicular_tiles_bottom.webp" alt="Funicular standard tile shell top plan view">
</div>

### Funicular Herringbone Blocks {#tiling_funicular_herringbone}

<div class="wood-pair-grid">
  <img src="templates_tiling_1_brick_tiling_funicular_herringbone.webp" alt="Funicular herringbone brick shell 3D view">
  <img src="templates_tiling_1_brick_tiling_funicular_herringbone_bottom.webp" alt="Funicular herringbone brick shell top plan view">
</div>

### Funicular Polar Geodesic Courses {#tiling_funicular_geodesic}

<div class="wood-pair-grid">
  <img src="templates_tiling_1_brick_tiling_funicular_geodesic.webp" alt="Funicular polar geodesic brick shell 3D view">
  <img src="templates_tiling_1_brick_tiling_funicular_geodesic_bottom.webp" alt="Funicular polar geodesic brick shell top plan view">
</div>

### Tripod Staggered Blocks {#tiling_tripod_staggered}

<div class="wood-pair-grid">
  <img src="templates_tiling_1_brick_tiling_tripod_staggered.webp" alt="Tripod staggered brick shell 3D view">
  <img src="templates_tiling_1_brick_tiling_tripod_staggered_bottom.webp" alt="Tripod staggered brick shell top plan view">
</div>

### Tripod Running-Bond Tiles {#tiling_tripod_running}

<div class="wood-pair-grid">
  <img src="templates_tiling_1_brick_tiling_tripod_running.webp" alt="Tripod running-bond tile shell 3D view">
  <img src="templates_tiling_1_brick_tiling_tripod_running_bottom.webp" alt="Tripod running-bond tile shell top plan view">
</div>

### Tripod Herringbone Tiles {#tiling_tripod_herringbone}

<div class="wood-pair-grid">
  <img src="templates_tiling_1_brick_tiling_tripod_herringbone.webp" alt="Tripod herringbone tile shell 3D view">
  <img src="templates_tiling_1_brick_tiling_tripod_herringbone_bottom.webp" alt="Tripod herringbone tile shell top plan view">
</div>

### Tripod Geodesic Courses {#tiling_tripod_geodesic}

<div class="wood-pair-grid">
  <img src="templates_tiling_1_brick_tiling_tripod_geodesic.webp" alt="Tripod parallel geodesic brick shell 3D view">
  <img src="templates_tiling_1_brick_tiling_tripod_geodesic_bottom.webp" alt="Tripod parallel geodesic brick shell top plan view">
</div>

\include{lineno} templates_tiling_1_brick_tiling.cpp

<!-- assembly:begin -->
## Assembly Sequence {#tiling_assembly_sequence}

Course by course over the substrate shell from the springings to the crown along each tile's outward normal or planarized bed joint. Every move is a `ModuleSequence` move: the module taken apart piece by piece, each piece swept as a solid against every piece still in, the moving ones drawn brown, a GIF per kind of module and one of the whole.

| assembly | | |
|---|---|---|
| **Free-form brick tiling**, 2001 elements, 1993 moves | | |
| ![funicular geodesic, 250 pieces](assembly/assembly_templates_tiling_1_brick_tiling_funicular_geodesic.gif) funicular geodesic, 250 pieces | ![funicular herringbone, 253 pieces](assembly/assembly_templates_tiling_1_brick_tiling_funicular_herringbone.gif) funicular herringbone, 253 pieces | ![funicular running, 255 pieces](assembly/assembly_templates_tiling_1_brick_tiling_funicular_running.gif) funicular running, 255 pieces |
| ![funicular tiles, 256 pieces](assembly/assembly_templates_tiling_1_brick_tiling_funicular_tiles.gif) funicular tiles, 256 pieces | ![tripod geodesic, 242 pieces](assembly/assembly_templates_tiling_1_brick_tiling_tripod_geodesic.gif) tripod geodesic, 242 pieces | ![tripod herringbone, 271 pieces](assembly/assembly_templates_tiling_1_brick_tiling_tripod_herringbone.gif) tripod herringbone, 271 pieces |
| ![tripod running, 261 pieces](assembly/assembly_templates_tiling_1_brick_tiling_tripod_running.gif) tripod running, 261 pieces | ![tripod staggered, 213 pieces](assembly/assembly_templates_tiling_1_brick_tiling_tripod_staggered.gif) tripod staggered, 213 pieces |  |

<!-- assembly:end -->
