# Loft Panels {#templates_loft_panels}

[TOC]

Panel shells in `src/templates/loft_panels/`: the inputs in `loft_panels_guide.h`, the builder in `loft_panels.h`. `LoftPanels` lofts every polygon of an original surface (the top polylines) onto its polygon of the offset surface (the bottom polylines) into one closed panel, and joins every two panels that share an edge with one row of pins along it, made once and bored into both. The examples are the twelve test files of the Polygon Engineering plugin.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="#loft_panels_test_00_single_panel">
    <img src="templates_loft_panels_1_datasets_test_00_single_panel.webp" alt="Test 0, Single Panel">
    <span class="wood-card-title">Test 0, Single Panel</span>
  </a>
  <a class="wood-card" href="#loft_panels_test_01_icosahedron">
    <img src="templates_loft_panels_1_datasets_test_01_icosahedron.webp" alt="Test 1, Icosahedron">
    <span class="wood-card-title">Test 1, Icosahedron</span>
  </a>
  <a class="wood-card" href="#loft_panels_test_02_chamfered_cube">
    <img src="templates_loft_panels_1_datasets_test_02_chamfered_cube.webp" alt="Test 2, Chamfered Cube">
    <span class="wood-card-title">Test 2, Chamfered Cube</span>
  </a>
  <a class="wood-card" href="#loft_panels_test_03_random">
    <img src="templates_loft_panels_1_datasets_test_03_random.webp" alt="Test 3, Random">
    <span class="wood-card-title">Test 3, Random</span>
  </a>
  <a class="wood-card" href="#loft_panels_test_04_split_large_planar">
    <img src="templates_loft_panels_1_datasets_test_04_split_large_planar.webp" alt="Test 4, Split Large Planar">
    <span class="wood-card-title">Test 4, Split Large Planar</span>
  </a>
  <a class="wood-card" href="#loft_panels_test_05_hex_freeform_a_inward_offset">
    <img src="templates_loft_panels_1_datasets_test_05_hex_freeform_a_inward_offset.webp" alt="Test 5, Hex Freeform A, Inward">
    <span class="wood-card-title">Test 5, Hex Freeform A, Inward</span>
  </a>
  <a class="wood-card" href="#loft_panels_test_06_hex_freeform_a_outward_offset">
    <img src="templates_loft_panels_1_datasets_test_06_hex_freeform_a_outward_offset.webp" alt="Test 6, Hex Freeform A, Outward">
    <span class="wood-card-title">Test 6, Hex Freeform A, Outward</span>
  </a>
  <a class="wood-card" href="#loft_panels_test_07_hex_freeform_b_inward_offset">
    <img src="templates_loft_panels_1_datasets_test_07_hex_freeform_b_inward_offset.webp" alt="Test 7, Hex Freeform B, Inward">
    <span class="wood-card-title">Test 7, Hex Freeform B, Inward</span>
  </a>
  <a class="wood-card" href="#loft_panels_test_08_hex_freeform_b_outward_offset">
    <img src="templates_loft_panels_1_datasets_test_08_hex_freeform_b_outward_offset.webp" alt="Test 8, Hex Freeform B, Outward">
    <span class="wood-card-title">Test 8, Hex Freeform B, Outward</span>
  </a>
  <a class="wood-card" href="#loft_panels_test_09_planar_soap_inward_offset">
    <img src="templates_loft_panels_1_datasets_test_09_planar_soap_inward_offset.webp" alt="Test 9, Planar Soap, Inward">
    <span class="wood-card-title">Test 9, Planar Soap, Inward</span>
  </a>
  <a class="wood-card" href="#loft_panels_test_10_planar_soap_outward_offset">
    <img src="templates_loft_panels_1_datasets_test_10_planar_soap_outward_offset.webp" alt="Test 10, Planar Soap, Outward">
    <span class="wood-card-title">Test 10, Planar Soap, Outward</span>
  </a>
  <a class="wood-card" href="#loft_panels_test_11_planar_bowties">
    <img src="templates_loft_panels_1_datasets_test_11_planar_bowties.webp" alt="Test 11, Planar Bowties">
    <span class="wood-card-title">Test 11, Planar Bowties</span>
  </a>
</div>

## Parameters

`LoftPanelsGuide` holds the polygons: `LoftPanelsGuide::from_dataset(name)` reads a test file converted to `data/templates/loft_panels/<name>.json` by `tools/tna/polygon_engineering_datasets.py`, `LoftPanelsGuide::offset(surface, depth)` makes them from a polyhedral surface. `LoftPanels` holds the pins.

| Parameter | Type | Default | Role |
| --- | --- | --- | --- |
| `top` | `std::vector<Polyline>` | | Per panel, its outline on the original surface; neighbours share their edges exactly |
| `bottom` | `std::vector<Polyline>` | | Per panel, its outline on the offset surface |
| `merge_precision` | `double` | `0.001` | mm under which two corners are one |
| `PARALLEL_FACES` | `double` | `0.999` | cosine above which a bottom polygon's plane is parallel to its top's |
| `PARALLEL_EDGES` | `double` | `0.9999` | cosine above which a bottom edge is parallel to a top edge |
| `SEAM_TOLERANCE` | `double` | `0.5` | mm from one top edge's line within which a neighbour's top edge lies on it |
| `PIN_SPACING` | `double` | `100.0` | mm between two pins along a seam, the count read off its top edge |
| `PIN_RADIUS` | `double` | `5.0` | mm, every seam pin |
| `PIN_LENGTH` | `double` | `60.0` | mm, every seam pin, half of it into each panel past its hole |

## Panels

The guide first gives every top polygon its own bottom polygon (`LoftPanelsGuide::offsets`), never trusting the order of the file: a bottom polygon belongs to a top polygon when their planes are parallel, every top edge has a parallel bottom edge (a wall cuts two parallel planes in parallel lines) and its other edges are split corners, shorter than twice the depth; the nearest such pairs are taken first. A top polygon left without one (its offset face missing from the file, or joined to a neighbour's) gets one made from its neighbours as `LoftPanelsGuide::offset` makes every face: their mean depth along its normal, each corner where that plane meets the mitre planes of its two edges (`LoftPanelsGuide::completed`). `Mesh::loft_panels` then lofts every top polygon onto its bottom polygon, quad walls where their edges match and triangles where the offset surface has more corners; every panel is a `NodeBlockElement`, `panel_<i>` in the group `panels`, one for every face of every test file.

```cpp
const std::shared_ptr<TreeNode> group = add_group("panels");
for (size_t i = 0; i < guide.loft.panels.size(); i++)
    add(std::make_shared<NodeBlockElement>(guide.loft.panels[i].mesh, fmt::format("panel_{}", i)), group);
```

## Seam Pins

Two walls are paired by their top edges, never by their bottom edges (`LoftPanelsGuide::seams`): two quad walls of two panels whose top edges are parallel, within `SEAM_TOLERANCE` of one line and overlapping by half the shorter face each other, and their seam is the overlap. That pairs a shared edge, and an edge the original surface itself splits at a corner (Test 8), where the two top edges lie on one line but end apart. Walls are never paired by their bottom edge: on the offset surface two neighbours can end apart, and a wall divided along its own mid-line puts its holes elsewhere than its neighbour's. That is the misalignment found in production, and it occurs in seven of the twelve test files. `JointBeamElement::seam_pins` lays the pins out once per seam, one every `PIN_SPACING` of its top edge, each halfway down the shallower of the two walls at its station, through that point on both walls and half its length into each panel past its hole: across the gap where the two walls open apart, past the overlap where they cross. The one joint is given to both panels, so their holes are the same pins. `tests/loft_panels_elements` checks that every test file gives a closed panel for each face, all as thick as the offset (volume over the mean of the two faces, within 5 %), a row of pins on every seam, and that every pin reaches more than 25 mm into both of its panels.

The pictures are drawn as the element pictures are, see-through and as dark as solid, so the pins show inside the panels: the hexagons of Test 5, the planar soap of Test 9 and the bowties of Test 11 close up.

![](templates/templates_loft_panels_1_datasets_test_05_pins.webp)

![](templates/templates_loft_panels_1_datasets_test_09_pins.webp)

![](templates/templates_loft_panels_1_datasets_test_11_pins.webp)

```cpp
const std::shared_ptr<JointBeamElement> pins =
    JointBeamElement::seam_pins(*seams[k].a, *seams[k].b, seams[k].edge, PIN_SPACING, PIN_RADIUS, PIN_LENGTH);
pins->name = fmt::format("seam_pins_{}", k);
add(pins, group);
add_interaction(pins, seams[k].a, pins->interaction(0));
add_interaction(pins, seams[k].b, pins->interaction(1));
```

## Test Files

The plugin's `data` folder holds twelve test files, Test 0 to Test 11, each an original surface (green) and its offset (grey), and five GOAL files for Test 0 to Test 4, the closed panels the plugin should make (Test 0's with example rivet holes). Every top polygon here is paired with the same offset face as in its GOAL panel.

### Test 0, Single Panel {#loft_panels_test_00_single_panel}

One face and its offset; the offset has seven corners for the face's six, so one wall is a triangle.

![](templates/templates_loft_panels_1_datasets_test_00_single_panel.webp)

### Test 1, Icosahedron {#loft_panels_test_01_icosahedron}

Twenty triangles, 30 seams; every corner of the offset is shared, so no seam ends apart.

![](templates/templates_loft_panels_1_datasets_test_01_icosahedron.webp)

### Test 2, Chamfered Cube {#loft_panels_test_02_chamfered_cube}

The n-valence corner of a chamfered cube: 9 seams, triangular walls where the offset corners split.

![](templates/templates_loft_panels_1_datasets_test_02_chamfered_cube.webp)

### Test 3, Random {#loft_panels_test_03_random}

27 faces with difficult angles and n-valence corners, 54 seams.

![](templates/templates_loft_panels_1_datasets_test_03_random.webp)

### Test 4, Split Large Planar {#loft_panels_test_04_split_large_planar}

Large planar faces split for sheet sizes, 173 seams, 8 of them ending apart on the offset. In the GOAL file 16 panels have their offset face trimmed further, 7.7 mm short, where a split runs through a large face.

![](templates/templates_loft_panels_1_datasets_test_04_split_large_planar.webp)

### Test 5, Hex Freeform A, Inward {#loft_panels_test_05_hex_freeform_a_inward_offset}

76 hexagons offset inwards, 191 seams, 34 ending apart on the offset: the case of the misaligned holes.

![](templates/templates_loft_panels_1_datasets_test_05_hex_freeform_a_inward_offset.webp)

### Test 6, Hex Freeform A, Outward {#loft_panels_test_06_hex_freeform_a_outward_offset}

The same hexagons offset outwards, 191 seams, 34 ending apart.

![](templates/templates_loft_panels_1_datasets_test_06_hex_freeform_a_outward_offset.webp)

### Test 7, Hex Freeform B, Inward {#loft_panels_test_07_hex_freeform_b_inward_offset}

83 hexagons offset inwards, 208 seams, 36 ending apart.

![](templates/templates_loft_panels_1_datasets_test_07_hex_freeform_b_inward_offset.webp)

### Test 8, Hex Freeform B, Outward {#loft_panels_test_08_hex_freeform_b_outward_offset}

The offset of Test 7 offset outwards again: its original surface (green) is Test 7's offset, split at 36 corners, and its offset is Test 7's original. 208 seams, 36 of them on top edges split at a corner, paired within `SEAM_TOLERANCE` of one line; none ends apart on the offset.

![](templates/templates_loft_panels_1_datasets_test_08_hex_freeform_b_outward_offset.webp)

### Test 9, Planar Soap, Inward {#loft_panels_test_09_planar_soap_inward_offset}

112 faces but 110 offset faces: at x = ±1440, z = 1360 two coplanar triangles meet at a corner, and the file joins their two offset faces into one face of seven corners. Those faces are not taken; the four triangles get their offset faces from their neighbours, so all 112 panels are made: 192 seams, 16 ending apart.

![](templates/templates_loft_panels_1_datasets_test_09_planar_soap_inward_offset.webp)

### Test 10, Planar Soap, Outward {#loft_panels_test_10_planar_soap_outward_offset}

As Test 9, offset outwards: the same four triangles get their offset faces from their neighbours; 112 panels, 192 seams.

![](templates/templates_loft_panels_1_datasets_test_10_planar_soap_outward_offset.webp)

### Test 11, Planar Bowties {#loft_panels_test_11_planar_bowties}

76 bowties, 195 seams, 28 ending apart; neighbouring walls cross below the seam by up to 51 mm, the offset panels overlapping, so the pins run past the overlap into both.

![](templates/templates_loft_panels_1_datasets_test_11_planar_bowties.webp)

## Example

\include{lineno} templates_loft_panels_1_datasets.cpp
