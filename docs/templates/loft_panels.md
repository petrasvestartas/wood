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
| `PIN_SPACING` | `double` | `100.0` | mm between two pins along a seam, the count read off its top edge |
| `PIN_RADIUS` | `double` | `5.0` | mm, every seam pin |
| `PIN_LENGTH` | `double` | `60.0` | mm, every seam pin, half of it into each panel past its hole |

## Panels

`Mesh::loft_panels` lofts every top polygon onto its bottom polygon, quad walls where their edges match and triangles where the offset surface has more corners; every panel is a `NodeBlockElement`, `panel_<i>` in the group `panels`. A panel whose offset face is missing from the file is lofted onto a neighbour's; the guide finds it, its offset's centre not lying under its own face (`LoftPanelsGuide::strays`), and leaves it out.

```cpp
const std::shared_ptr<TreeNode> group = add_group("panels");
for (size_t i = 0; i < guide.loft.panels.size(); i++)
    if (std::find(guide.strays.begin(), guide.strays.end(), i) == guide.strays.end())
        add(std::make_shared<NodeBlockElement>(guide.loft.panels[i].mesh, fmt::format("panel_{}", i)), group);
```

## Seam Pins

Two walls are paired by the top edge they share, never by their bottom edge: on the offset surface two neighbours can end apart, and a wall divided along its own mid-line puts its holes elsewhere than its neighbour's. That is the misalignment found in production, and it occurs in eight of the twelve test files. `JointBeamElement::seam_pins` lays the pins out once per seam, one every `PIN_SPACING` of its top edge, each halfway down the shallower of the two walls at its station, through that point on both walls and half its length into each panel past its hole: across the gap where the two walls open apart, past the overlap where they cross. The one joint is given to both panels, so their holes are the same pins. `tests/loft_panels_elements` checks every pin of every test file reaches more than 25 mm into both of its panels.

```cpp
const std::shared_ptr<JointBeamElement> pins =
    JointBeamElement::seam_pins(*seams[k].a, *seams[k].b, seams[k].edge, PIN_SPACING, PIN_RADIUS, PIN_LENGTH);
pins->name = fmt::format("seam_pins_{}", k);
add(pins, group);
add_interaction(pins, seams[k].a, pins->interaction(0));
add_interaction(pins, seams[k].b, pins->interaction(1));
```

## Test Files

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

Large planar faces split for sheet sizes, 173 seams, 8 of them ending apart on the offset.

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

Offset outwards, 208 seams, 36 ending apart. In the file the colours are swapped, the original surface grey and the offset green; the converter takes the surface whose faces meet at shared corners as the original.

![](templates/templates_loft_panels_1_datasets_test_08_hex_freeform_b_outward_offset.webp)

### Test 9, Planar Soap, Inward {#loft_panels_test_09_planar_soap_inward_offset}

112 faces but 110 offset faces: the offset is missing the two triangles at x = ±1440, z = 1360, so those two panels are left out; 188 seams, 8 ending apart.

![](templates/templates_loft_panels_1_datasets_test_09_planar_soap_inward_offset.webp)

### Test 10, Planar Soap, Outward {#loft_panels_test_10_planar_soap_outward_offset}

As Test 9, offset outwards: the same two offset faces missing.

![](templates/templates_loft_panels_1_datasets_test_10_planar_soap_outward_offset.webp)

### Test 11, Planar Bowties {#loft_panels_test_11_planar_bowties}

76 bowties, 195 seams, 28 ending apart; neighbouring walls cross below the seam by up to 51 mm, the offset panels overlapping, so the pins run past the overlap into both.

![](templates/templates_loft_panels_1_datasets_test_11_planar_bowties.webp)

## Example

\include{lineno} templates_loft_panels_1_datasets.cpp
