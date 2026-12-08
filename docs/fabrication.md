# CNC Fabrication (BTLx 2.2) {#fabrication}

<div class="wood-article"></div>

[TOC]

## What BTLx is {#fab_overview}

**BTLx** is the open XML format, by [design2machine](https://www.design2machine.com/btlx/index.html), that sends timber parts to CNC machines. It stores **what** to cut, never **how**: each part is a box plus named cuts, and the machine's own software picks the tools and writes the G-code.

```text
finished part = (box ∩ outlines) − (apertures ∪ processings)
```

| Original documentation | |
|---|---|
| [BTLx manual 2.2 (PDF)](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf) | frames [p. 5](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=5) · user planes [p. 6](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=6) · raw parts [p. 7](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=7) · all cuts [p. 9](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=9) |
| [BTLx_2_2_0.xsd](https://www.design2machine.com/btlx/BTLx_2_2_0.xsd) · [schema reference](https://www.design2machine.com/btlx/documentation22/BTLx_2_2_0.html) | the rules every file follows; `wood` checks each file against them |
| [Lignocam BTL Web Viewer](https://btlwebviewer.lignocam.com/) · [BTL-Viewer](https://github.com/design2machine/BtlViewer/releases) · [examples](https://www.design2machine.com/example-btlx/index.html) | open any `.btlx` from the [showcase](#fab_showcase) |

## 1. The part {#fab_part}

![](btl/btl_anim_part.gif)

A part is a box `[0, Length] × [0, Height] × [0, Width]` in its own frame: **X** along Length, **Y** along Height, **Z = X × Y** along Width. `<Transformation>` puts the box in the project with one corner and two axes.

Every cut is measured on **one face** of the box, a reference side RS 1–6. Look at the face from outside: origin bottom left, **X** right, **Y** up, **Z** at you. `Depth` always goes into the wood.

```xml
<Part Length="570" Height="120" Width="120">
  <Transformations><Transformation><Position>
    <ReferencePoint X="0" Y="60" Z="-60"/>   <!-- box corner (0, 0, 0) in the project -->
    <XVector X="1" Y="0" Z="0"/>             <!-- Length -->
    <YVector X="0" Y="0" Z="1"/>             <!-- Height -->
  </Position></Transformation></Transformations>
  <Processings> ... </Processings>           <!-- each with ReferencePlaneID="1".."6" -->
</Part>
```

![](btl/btl_explain_sides.png)

| Side | Face | Origin | +X | +Y | +Z (out) |
|---|---|---|---|---|---|
| RS 1 | bottom | `(0, 0, 0)` | `+X` | `+Z` | `−Y` |
| RS 2 | back | `(0, H, 0)` | `+X` | `−Y` | `−Z` |
| RS 3 | top | `(0, H, W)` | `+X` | `−Z` | `+Y` |
| RS 4 | front | `(0, 0, W)` | `+X` | `+Y` | `+Z` |
| RS 5 | start end | `(0, 0, 0)` | `+Z` | `+Y` | `−X` |
| RS 6 | far end | `(L, H, 0)` | `+Z` | `−Y` | `+X` |

A cut on no face of the box uses a `<UserReferencePlane ID="100">`, given in the part frame ([p. 6](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=6)).

## 2. The cuts {#fab_processings}

### Plane cut

![](btl/btl_anim_jack.gif)

`<JackRafterCut>` ([p. 10](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=10)): both angles are measured in the wood that stays, 90 / 90 is square.

```xml
<JackRafterCut ReferencePlaneID="3">
  <Orientation>end</Orientation> <StartX>400</StartX> <StartY>0</StartY> <StartDepth>0</StartDepth>
  <Angle>60</Angle> <Inclination>105</Inclination>
</JackRafterCut>
```

### Hole

![](btl/btl_anim_drill.gif)

`<Drilling>` ([p. 48](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=48)): `Depth` is measured square to the face; `DepthLimited="no"` drills through.

```xml
<Drilling ReferencePlaneID="3">
  <StartX>340</StartX> <StartY>110</StartY> <Angle>40</Angle> <Inclination>58</Inclination>
  <DepthLimited>yes</DepthLimited> <Depth>170</Depth> <Diameter>40</Diameter>
</Drilling>
```

### Plate outline

![](btl/btl_anim_plate.gif)

`<Outline>` and `<Aperture>` ([p. 104](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=104)): a plate is one closed contour cut in one pass, tenons included; windows are apertures. A `<DualContour>` adds a second contour at the bottom for bevels.

```xml
<Outline ReferencePlaneID="3" Process="yes">
  <Contour>
    <StartPoint X="0" Y="0" Z="0"/>
    <Line><EndPoint X="60" Y="0" Z="0"/></Line>
    <Arc><EndPoint X="..." Y="..." Z="0"/> <PointOnArc X="..." Y="..." Z="0"/></Arc>
    ...
  </Contour>
  <Apertures><Aperture><Contour> ... </Contour></Aperture></Apertures>
</Outline>
```

### Lap, slot, pocket, curved surface

![](btl/btl_explain_lap_slot.png)

![](btl/btl_explain_contours.png)

![](btl/btl_explain_surface_raw.png)

| Cut | What it is | Manual |
|---|---|---|
| `<Lap>` | rectangular step `Length × Width × Depth` | [p. 31](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=31) |
| `<Slot>` | thin kerf `Length × Depth × Thickness` for a gusset | [p. 20](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=20) |
| `<MillContour>` | any closed contour milled to a depth | [p. 104](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=104) |
| `<FreeSurface>` | NURBS surface the machine mills down to | [p. 107](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=107) |
| `<Rawpart>` | a scanned blank that holds the part | [p. 7](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=7) |

## 3. How wood writes the cuts {#fab_wood}

![](btl/btl_anim_library.gif)

`wood` does not store joints as BTLx joint types. For every element it starts from the stock box, takes away what the joints remove, and names each removed piece by its **shape**:

```mermaid
flowchart LR
    A["element"] --> B["Part: stock box"]
    B --> C{"removed piece"}
    C -->|"one plane"| D["JackRafterCut"]
    C -->|"plate perimeter"| E["Outline + Aperture"]
    C -->|"cylinder"| F["Drilling"]
    C -->|"open step"| G["Lap"]
    C -->|"thin kerf"| H["Slot"]
    C -->|"prism"| I["MillContour"]
    C -->|"anything else"| J["FreeContour + Shape"]
```

1. **Stock** — each element becomes a `<Part>`: a box, or a round, profiled, curved or scanned blank. Joint hardware (steel pins, supports) is left out; wooden keys and wedges become parts of their own.
2. **Planes** — trimming planes become `<JackRafterCut>`s on RS 1–4, or on a user plane.
3. **Plates** — the plate outline after all joints is written as **one** `<Outline>`, holes inside it as `<Aperture>`s.
4. **Holes** — drills become `<Drilling>`s; blind when the hole ends in wood.
5. **Joint pieces** — what is left of each joint is split into pieces and named by shape. Female inside corners get an `<Arc>` of the tool radius (10 mm tool on plates, 16 mm on beams), male parts stay sharp.
6. **Check** — the solid rebuilt from the file must equal the joint geometry, and the file must pass the schema.

```cpp
scene.btlx_dump(btlx_path("project"));          // write project.btlx

const WoodBtl btl(scene, BtlOptions{});         // plate_tool_diameter = 10, beam_tool_diameter = 16
for (const BtlCheck& chk : btl.checks(scene))   // schema and solid checks
    assert(chk.ok);
WoodSession stored   = btl.stored_session();    // boxes + cuts, as in the file
WoodSession machined = btl.machined_session();  // the solid the machine cuts
```

## 4. Showcase {#fab_showcase}

Left: the file as stored. Middle: the solid it cuts. Open any file in the [Lignocam BTL Web Viewer](https://btlwebviewer.lignocam.com/).

### Elements

| Stored | Machined | File |
|---|---|---|
| ![](btl/btl_beam_cut_drill_stored.png) | ![](btl/btl_beam_cut_drill.png) | **Beam, plane cut, hole**<br>[btl_beam_cut_drill.btlx](btl_beam_cut_drill.btlx)<br>`JackRafterCut`, `Drilling` |
| ![](btl/btl_edge_round_stored.png) | ![](btl/btl_edge_round.png) | **Round log**<br>[btl_edge_round.btlx](btl_edge_round.btlx)<br>`Outline` on RS 5 (2 arcs), `JackRafterCut`, `Drilling` |
| ![](btl/btl_edge_profile_stored.png) | ![](btl/btl_edge_profile.png) | **Profile**<br>[btl_edge_profile.btlx](btl_edge_profile.btlx)<br>`Outline` on RS 5, `JackRafterCut`, `Drilling` |
| ![](btl/btl_edge_variable_stored.png) | ![](btl/btl_edge_variable.png) | **Tapered beam**<br>[btl_edge_variable.btlx](btl_edge_variable.btlx)<br>`Outline` `DualContour`, `JackRafterCut`, `Drilling` |
| ![](btl/btl_edge_curved_stored.png) | ![](btl/btl_edge_curved.png) | **Curved glulam**<br>[btl_edge_curved.btlx](btl_edge_curved.btlx)<br>`FreeSurface`, `JackRafterCut`, `Drilling` |
| ![](btl/btl_edge_raw_stored.png) | ![](btl/btl_edge_raw.png) | **Scanned fork**<br>[btl_edge_raw.btlx](btl_edge_raw.btlx)<br>`Rawpart`, `JackRafterCut`, `Drilling` |
| ![](btl/btl_beveled_plate_stored.png) | ![](btl/btl_beveled_plate.png) | **Bevelled plate**<br>[btl_beveled_plate.btlx](btl_beveled_plate.btlx)<br>`Outline` `DualContour`, `Aperture`, `Drilling` |
| ![](btl/btl_face_curved_stored.png) | ![](btl/btl_face_curved.png) | **Curved shell**<br>[btl_face_curved.btlx](btl_face_curved.btlx)<br>`FreeSurface`, `JackRafterCut` on plane 100, `Drilling` |
| ![](btl/btl_node_block_stored.png) | ![](btl/btl_node_block.png) | **Block**<br>[btl_node_block.btlx](btl_node_block.btlx)<br>`Outline`, `JackRafterCut`, `MillContour`, `Drilling` |
| ![](btl/btl_column_support_stored.png) | ![](btl/btl_column_support.png) | **Column on a support**<br>[btl_column_support.btlx](btl_column_support.btlx)<br>counterbore + 3 pin `Drilling`s |
| ![](btl/btl_joint_pin_stored.png) | ![](btl/btl_joint_pin.png) | **Headed pins**<br>[btl_joint_pin.btlx](btl_joint_pin.btlx)<br>counterbores, shanks, blind `Drilling`s |
| ![](btl/btl_connector_wedge_stored.png) | ![](btl/btl_connector_wedge.png) | **Wooden wedge**<br>[btl_connector_wedge.btlx](btl_connector_wedge.btlx)<br>`MillContour` housings, wedge `Part` |

### Plates

| Stored | Machined | File |
|---|---|---|
| ![](btl/btl_plate_top_side_90_stored.png) | ![](btl/btl_plate_top_side_90.png) | **Tenons, 90°**<br>[btl_plate_top_side_90.btlx](btl_plate_top_side_90.btlx)<br>`Outline`, 3 `Aperture`s |
| ![](btl/btl_plate_top_side_60_stored.png) | ![](btl/btl_plate_top_side_60.png) | **Tenons, 60°**<br>[btl_plate_top_side_60.btlx](btl_plate_top_side_60.btlx)<br>`Outline` `DualContour`, 3 tilted `Aperture`s |
| ![](btl/btl_plate_inplane_butterfly_stored.png) | ![](btl/btl_plate_inplane_butterfly.png) | **Butterfly keys**<br>[btl_plate_inplane_butterfly.btlx](btl_plate_inplane_butterfly.btlx)<br>`Outline`s, 2 key `Part`s |
| ![](btl/btl_plate_outplane_fingers_stored.png) | ![](btl/btl_plate_outplane_fingers.png) | **Fingers, 90° fold**<br>[btl_plate_outplane_fingers.btlx](btl_plate_outplane_fingers.btlx)<br>`Outline`, `Outline` `DualContour` |
| ![](btl/btl_slotted_truss_node_stored.png) | ![](btl/btl_slotted_truss_node.png) | **Slotted gusset**<br>[btl_slotted_truss_node.btlx](btl_slotted_truss_node.btlx)<br>`Slot`, `Drilling`, gusset `Part` |

### Beams

| Stored | Machined | File |
|---|---|---|
| ![](btl/btl_half_lap_splice_stored.png) | ![](btl/btl_half_lap_splice.png) | **Half-lap splice**<br>[btl_half_lap_splice.btlx](btl_half_lap_splice.btlx)<br>`Lap` on RS 1 and RS 3 |
| ![](btl/btl_dovetail_half_lap_stored.png) | ![](btl/btl_dovetail_half_lap.png) | **Dovetail half-lap**<br>[btl_dovetail_half_lap.btlx](btl_dovetail_half_lap.btlx)<br>`Lap`, `MillContour` |
| ![](btl/btl_notched_oblique_thrust_stored.png) | ![](btl/btl_notched_oblique_thrust.png) | **Oblique thrust notch**<br>[btl_notched_oblique_thrust.btlx](btl_notched_oblique_thrust.btlx)<br>`JackRafterCut`, `MillContour` |
| ![](btl/btl_chidori_puzzle_stored.png) | ![](btl/btl_chidori_puzzle.png) | **Chidori**<br>[btl_chidori_puzzle.btlx](btl_chidori_puzzle.btlx)<br>`Lap`, `MillContour`, `FreeContour` + `Shape` |
