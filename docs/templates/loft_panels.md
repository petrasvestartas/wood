# Loft Panels {#templates_loft_panels}

[TOC]

Panel shells in `src/templates/loft_panels/`: the inputs in `loft_panels_guide.h`, the builder in `loft_panels.h`. `LoftPanels` lofts every polygon of an original surface (the top polylines) onto its polygon of the offset surface (the bottom polylines) into one closed panel, and joins every two panels that share an edge with one row of pins along it, made once and bored into both.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="#loft_panels_panels">
    <img src="templates_loft_panels_1_icosahedron_panels.webp" alt="Panels">
    <span class="wood-card-title">Panels</span>
  </a>
  <a class="wood-card" href="#loft_panels_pins">
    <img src="templates_loft_panels_1_icosahedron_pins.webp" alt="Seam Pins">
    <span class="wood-card-title">Seam Pins</span>
  </a>
</div>

## Parameters

`LoftPanelsGuide` holds the polygons; `LoftPanelsGuide::offset(surface, depth)` makes them from a polyhedral surface, every face offset by `depth` and cut by the mitre planes of its edges, so neighbours share a corner only where three faces meet. `LoftPanels` holds the pins.

| Parameter | Type | Default | Role |
| --- | --- | --- | --- |
| `top` | `std::vector<Polyline>` | | Per panel, its outline on the original surface; neighbours share their edges exactly |
| `bottom` | `std::vector<Polyline>` | | Per panel, its outline on the offset surface, in the order of `top` |
| `merge_precision` | `double` | `0.001` | mm under which two corners are one |
| `PIN_SPACING` | `double` | `100.0` | mm between two pins along a seam, the count read off its top edge |
| `PIN_RADIUS` | `double` | `5.0` | mm, every seam pin |
| `PIN_LENGTH` | `double` | `60.0` | mm, every seam pin, centred on the seam |

## Panels {#loft_panels_panels}

`Mesh::loft_panels` lofts every top polygon onto its bottom polygon, quad walls where their edges match and triangles where the offset surface has more corners; every panel is a `NodeBlockElement`, `panel_<i>` in the group `panels`.

![](templates/templates_loft_panels_1_icosahedron_panels.webp)

```cpp
const std::shared_ptr<TreeNode> group = add_group("panels");
for (size_t i = 0; i < guide.loft.panels.size(); i++)
    add(std::make_shared<NodeBlockElement>(guide.loft.panels[i].mesh, fmt::format("panel_{}", i)), group);
```

## Seam Pins {#loft_panels_pins}

Two walls are paired by the top edge they share, never by their bottom edge: on the offset surface two neighbours can end apart, and a wall divided along its own mid-line would put its holes elsewhere than its neighbour's. `JointBeamElement::seam_pins` lays the pins out once per seam, one every `PIN_SPACING` of its top edge, each halfway down the shallower of the two walls and across both; the one joint is given to both panels, so their holes are the same pins.

![](templates/templates_loft_panels_1_icosahedron_pins.webp)

```cpp
const std::shared_ptr<JointBeamElement> pins =
    JointBeamElement::seam_pins(*seams[k].a, *seams[k].b, seams[k].edge, PIN_SPACING, PIN_RADIUS, PIN_LENGTH);
pins->name = fmt::format("seam_pins_{}", k);
add(pins, group);
add_interaction(pins, seams[k].a, pins->interaction(0));
add_interaction(pins, seams[k].b, pins->interaction(1));
```

## Example

An icosahedron of edge about 1000, every corner pushed out or in by up to 12 %, offset 80 inwards: five panels meet at every corner, so all thirty seams end apart on the offset surface. `tests/loft_panels_elements` checks that every pin of every seam is 30 mm inside each of its two panels, centred on their shared wall.

\include{lineno} templates_loft_panels_1_icosahedron.cpp
