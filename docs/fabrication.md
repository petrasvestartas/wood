# CNC Fabrication (BTLx & BTL 10.6) {#fabrication}

[TOC]

Machine-independent **BTLx 2.2** (`.btlx`) and **BTL V10.6** (`.btl`) export and exact-`BRep` verification for timber elements, plate joinery, beam connectors, and the 407-design joinery compendium.

Both formats store **only stock blanks, local reference frames, and parametric or contour cutting geometry** — never G-code, cutter-centerline offsets, zig-zag clearing rasters, feeds, speeds, or rapid moves. Any timber CNC postprocessor or CAD/CAM system (Hundegger `Cambium`, Weinmann, SCM `Maestro`, Krüsi, Essetre, Dietrich's, Cadwork, SEMA, hsbcad, Compass) opens `.btlx` and `.btl` natively and generates machine-specific toolpaths for its own head kinematics and tooling magazine.

## What BTLx (`.btlx`) and BTL 10.6 (`.btl`) Store {#fab_format}

A `.btlx` (XML, validated against `BTLx_2_2_0.xsd`) or `.btl` (fixed-point ASCII, `BTL V10.6`) file contains strictly four top-level geometric sections:

| Stored Entity | BTLx 2.2 XML (`.btlx`) | BTL V10.6 ASCII (`.btl`) | Stored Data |
|---|---|---|---|
| **Header & Project** | `<FileHistory>`, `<Project Name GUID ProcessingQuality Recess>` | `VERSION: "BTL V10.6"`, `[GENERAL]`, `PROJECTNAME`, `SCALEUNIT` | Exporter metadata, project identifier, fixed-point decimal precision (`SCALEUNIT`), default recess policy |
| **Raw Blanks** | `<Rawparts><Rawpart PartType Length Height Width><Transformations><Shape><PartRefs>` | `[RAWPART]`, `PARTTYPE`, `LENGTH`, `HEIGHT`, `WIDTH`, `TRANSFORMATION` | Unprocessed curved/freeform blank geometry and `<PartRef>` links to finished parts |
| **Timber Parts** | `<Parts><Part SingleMemberNumber OrderNumber Designation Count Length Height Width>` | `[PART]`, `SINGLEMEMBERNUMBER`, `ORDERNUMBER`, `DESIGNATION`, `COUNT`, `LENGTH`, `HEIGHT`, `WIDTH` | Uncut bounding stock box `[0, L] × [0, H] × [0, W]`, `<Transformations>` (`UID` + `TRANSFORMATION`), `GrainDirection`, `ReferenceSide`, `<UserReferencePlanes>`, `<Outlines>`, `<Processings>`, and optional X3D `<Shape>` |
| **Sub-Assemblies** | `<Composites><Modules><Module><Transformations><PartRefs>` | `[COMPOSITE]`, `DESIGNATION`, `TRANSFORMATION`, `PARTREF` | Prefabrication assembly modules referencing placed `<Part>` instances by `GUID` / `UID` |

```cpp
#include "wood_session.h"
#include "wood_btl.h"

// 1. Export any solved WoodSession directly to BTLx 2.2 (.btlx) and BTL 10.6 (.btl):
scene.btlx_dump(btlx_path("project"));
scene.btl_dump(btl_path("project"));

// 2. Inspect the literal stored BTL stock + cutting geometry, machined solids (Stock - Processings), and XSD/CSG checks:
BtlOptions opts;
opts.plate_tool_diameter = 10.0; // mm -> R = 5.1 mm female relief <Arc>s on plates
opts.beam_tool_diameter  = 16.0; // mm -> R = 8.1 mm female relief <Arc>s on beams
opts.relief_margin       = 0.1;  // mm clearance margin

const WoodBtl btl(scene, opts);
for (const BtlCheck& chk : btl.checks(scene)) {
    assert(chk.ok);
}
WoodSession stored   = btl.stored_session();   // uncut <Part> stock boxes + brown <Outlines>/<Apertures>/<Processings> volumes
WoodSession machined = btl.machined_session(); // exact NURBS BReps of (Stock - Processings)
```

To inspect any `.btlx` or `.btl` file in an external standard viewer without purchasing third-party CAM software:

1. **Browser — BTL Web Viewer** ([btlwebviewer.lignocam.com](https://btlwebviewer.lignocam.com/)): drag-and-drop any `.btlx` or `.btl` file from the showcase below to inspect parts, `RS 1..6` reference sides, contours, drillings, and 3D placement.
2. **Desktop — design2machine BTL-Viewer** ([github.com/design2machine/BtlViewer/releases](https://github.com/design2machine/BtlViewer/releases)): inspect the part tree, `<Processings>` parameters, reference frames, and XSD schema validity offline.

## Stock Box & Reference Planes (`RS 1..6` & `UserReferencePlane`) {#fab_frames}

Per the *design2machine* BTLx specification, every `<Part>` defines a rectangular stock box `[0, Length] × [0, Height] × [0, Width]` in millimetres in its right-handed local frame `PartRef` (`+X = Length`, `+Y = Height`, `+Z = Width`, `z = x × y`), positioned in 3D project space by `<Transformation GUID><Position>` (`ReferencePoint`, `XVector`, `YVector`).

Every `<Outline>` and `<Processing>` is anchored via `ReferencePlaneID` to one of the six standard reference sides `RS 1..6` (`+Z_rs` points **outward** from the stock face; `Depth` runs along `-Z_rs` into the timber) or to a `<UserReferencePlane ID="100..">` (`REFERENCEPLANE` in BTL 10.6):

| Plane ID | Stock Face | Origin in `PartRef` | `+X_rs` | `+Y_rs` | Outward `+Z_rs` | Stored Operations |
|---|---|---|---|---|---|---|
| `RS 1` | Bottom (`Y = 0`) | `(0, 0, 0)` | `(1, 0, 0)` | `(0, 0, 1)` | `(0, -1, 0)` | Underside `<Lap>`, pockets, `<Drilling>` |
| `RS 2` | Back (`Z = 0`) | `(0, H, 0)` | `(1, 0, 0)` | `(0, -1, 0)` | `(0, 0, -1)` | Side mortises, notches, cross `<Drilling>` |
| `RS 3` | Top (`Y = H`) | `(0, H, W)` | `(1, 0, 0)` | `(0, 0, -1)` | `(0, 1, 0)` | Plate `<Outline>` / `<Apertures>`, top `<Lap>`, `<MillContour>`, `<Text>` |
| `RS 4` | Front (`Z = W`) | `(0, 0, W)` | `(1, 0, 0)` | `(0, 1, 0)` | `(0, 0, 1)` | Front housings, side `<Slot>` |
| `RS 5` | Start end (`X = 0`) | `(0, 0, 0)` | `(0, 0, 1)` | `(0, 1, 0)` | `(-1, 0, 0)` | Beam cross-section `<Outline>`, end `<Slot>`, counterbore `<Drilling>` |
| `RS 6` | End grain (`X = L`) | `(L, H, 0)` | `(0, 0, 1)` | `(0, -1, 0)` | `(1, 0, 0)` | End-grain `<Slot>`, tenon kerfs, dowels |
| `ID >= 100` | `<UserReferencePlane>` | `(x, y, z)` in `PartRef` | Unit `e_x` | Unit `e_y` | `e_x × e_y` | Oblique `<JackRafterCut>`, inclined `<MillContour>` / `<Drilling>` |

## Stored Cutting Geometry: Outlines, Apertures & Processings {#fab_processings}

Every geometric modification to a `<Part>`'s stock box is stored using one of the following standard BTLx 2.2 elements and BTL 10.6 `PROCESSKEY` records:

| BTLx 2.2 Element | BTL 10.6 `PROCESSKEY` | Stored Geometric Parameters |
|---|---|---|
| `<Outlines><Outline>` | `4-250-x` (`FREECONTOUR`, `P13=0`) | Outer part cross-section (`RS 5`) or plate perimeter (`RS 3`), with `Process="yes"` (machined from rectangular stock) or `"no"` (pre-shaped round stock), stored as `<Contour>` or `<DualContour>` |
| `<Apertures><Aperture>` | `4-250-x` (`FREECONTOUR`, `P13=2`) | Interior through-cutout loop inside an `<Outline>`, stored as `<Contour>` or `<DualContour>` |
| `<JackRafterCut>` | `1-010-x` / `2-010-x` (`CUT`) | Infinite planar half-space cut: `Orientation` (`start`/`end`), `StartX`, `StartY`, `StartDepth`, `Angle`, `Inclination` |
| `<Lap>` | `3-030-x` (`LAP`) | Rectangular step/halving prism: `Orientation`, `StartX`, `StartY`, `Angle`, `Inclination`, `Slope`, `Length`, `Width`, `Depth`, `<MachiningLimits>` |
| `<Slot>` | `3-016-x` (`SLOT`) | Narrow gusset or kerf slot: `Orientation`, `StartX`, `StartY`, `StartDepth`, `Angle`, `Inclination`, `Length`, `Depth`, `Thickness`, `<MachiningLimits>` |
| `<Drilling>` | `3-040-x` (`DRILLING`) | Cylindrical bore or circular counterbore: `StartX`, `StartY`, `Angle`, `Inclination`, `DepthLimited` (`yes`/`no`), `Depth`, `Diameter` |
| `<MillContour>` / `<SawContour>` / `<FreeContour>` | `4-250-x` (`FREECONTOUR`, `P13=2/1/0`) | General pocket or kerf prism (`ToolPosition`, `Recess`), defined by `<Contour Depth DepthBounded Inclination>` or ruled `<DualContour>` (`<PrincipalContour>` + `<AssociatedContour>`) composed of `<StartPoint>`, `<Line FaceLimited>`, and 3-point `<Arc>` (`<EndPoint>`, `<PointOnArc>`) |
| `<FreeSurface>` | `COMMENT` (BTLx-only NURBS) | Exact rational NURBS boundary surface (`DegreeU`, `DegreeV`, `KnotsU`, `KnotsV`, `<ControlPoints>`) |
| `<Text>` / `<Marking>` | `4-061-x` (`TEXT`) | Member label (`StartX`, `StartY`, `Angle`, `TextHeight`, `Text`) and contact layout lines |
| `<Shape><IndexedFaceSet>` | — (BTLx X3D target mesh) | Closed target mesh in `PartRef` coordinates (`coordIndex` + `<Coordinate point="..."/>`), emitted when `emit_x3d_shape` is set or alongside `Recess="manual"` |

### Female `<Arc>` Corner Reliefs Stored in Contours

Because a `.btlx` or `.btl` file stores each `<Part>` independently without recording which contour mates against a sharp male tenon versus a female housing, `WoodBtl` bakes corner relief directly into the stored `<Contour>` / `<DualContour>` geometry:

- **Male tenons, fingers, dovetail tails, wedges, and keys**: stored purely with sharp `<Line>` segments (`0` relief arcs).
- **Female `<Aperture>` and `<MillContour>` housings**: every trapped concave interior corner bounded by wood on both walls stores explicit circular `<Arc>` segments (`R = 0.5 * D_tool + relief_margin`, `Recess="noPassOver"` — symmetric bisector dogbone for `β >= 82°`, or tangent-flank relief for acute dovetail/butterfly corners `β < 82°` so the angled wedging flank remains straight).
- **Blind non-prism cavities or preserved internal round posts** (such as *Chidori*): stored as roughing `<FreeContour Recess="manual">` pockets paired with the finished `<Shape>` mesh on `<Part>`.

| `BtlOptions` Field | Default | Stored Effect |
|---|---|---|
| `btlx_version` | `"2.2.0"` | Target BTLx schema version (`"2.1.0"`, `"2.2.0"`, or `"2.4.0"`) |
| `btl_scale_unit` | `1` | BTL 10.6 fixed-point precision (`1` = `0.1 mm`, `2` = `0.01 mm`) |
| `plate_tool_diameter` | `10.0` mm | Female `<Arc>` relief diameter on plates (`R = 5.1 mm`; `0` emits sharp contours) |
| `beam_tool_diameter` | `16.0` mm | Female `<Arc>` relief diameter on beams (`R = 8.1 mm`; `0` emits sharp contours) |
| `relief_margin` | `0.1` mm | Radial clearance added to `0.5 * tool_diameter` on female relief `<Arc>`s |
| `emit_markings` | `true` | Emits `<Text>` (`4-061-3`) member numbering on `RS 3` |
| `emit_x3d_shape` | `false` | Attaches `<Shape><IndexedFaceSet>` to every `<Part>` |

## Stored Geometry & Machined `BRep` Showcase {#fab_showcase}

Every row below renders **strictly what the downloadable `.btlx` and `.btl` files store**:

- **Left (`Stored in BTLx / BTL`)**: `WoodBtl::stored_session()` — each `<Part>`'s uncut `[0, L] × [0, H] × [0, W]` stock box in translucent Arctic grey, with every stored `<Outline>`, `<Aperture>`, and `<Processing>` cutting volume highlighted in warm brown.
- **Middle (`Machined Solid`)**: `WoodBtl::machined_session()` — the boolean subtraction `Stock − Processings` reconstructed directly from those stored BTL tags as watertight analytic NURBS `BRep`s (with wooden connector `<Part>`s in warm brown).

### Elements & Reference Processings

| Stored in BTLx / BTL (`Stock + Processings`) | Machined Solid (`Stock − Processings`) | Files & Stored Tags |
|---|---|---|
| ![](btl/btl_beam_cut_drill_stored.png) | ![](btl/btl_beam_cut_drill.png) | **Compound Beam Cut & Inclined Bore**<br>[btl_beam_cut_drill.btlx](btl_beam_cut_drill.btlx) · [btl_beam_cut_drill.btl](btl_beam_cut_drill.btl)<br>1 `<Part>` (`600 × 120 × 120`): compound `<JackRafterCut>` (`2-010-x`) end plane and inclined through `<Drilling DepthLimited="no">` (`3-040-x`). |
| ![](btl/btl_column_support_stored.png) | ![](btl/btl_column_support.png) | **Column on Steel Base Support**<br>[btl_column_support.btlx](btl_column_support.btlx) · [btl_column_support.btl](btl_column_support.btl)<br>1 timber `<Part>` (`NodeSupportElement` steel hardware excluded): blind circular `<Drilling DepthLimited="yes">` counterbore on `RS 5` + 3 inclined pin `<Drilling>` bores. |
| ![](btl/btl_beveled_plate_stored.png) | ![](btl/btl_beveled_plate.png) | **Beveled Plate with Aperture & Bore**<br>[btl_beveled_plate.btlx](btl_beveled_plate.btlx) · [btl_beveled_plate.btl](btl_beveled_plate.btl)<br>1 `<Part>` (`400 × 40 × 300`): `<Outline ReferencePlaneID="3"><DualContour>` beveled edge trim, `<MillContour>` rectangular cutout with Ø10 mm `<Arc>` corner reliefs, and through `<Drilling>`. |

### Plate & Gusset Joinery

| Stored in BTLx / BTL (`Stock + Processings`) | Machined Solid (`Stock − Processings`) | Files & Stored Tags |
|---|---|---|
| ![](btl/btl_plate_top_side_90_stored.png) | ![](btl/btl_plate_top_side_90.png) | **Orthogonal Plate Tenons (90°)**<br>[btl_plate_top_side_90.btlx](btl_plate_top_side_90.btlx) · [btl_plate_top_side_90.btl](btl_plate_top_side_90.btl)<br>2 `<Part>`s: sharp 16-`<Line>` `<Outline><Contour>` on `upright` (`0` `<Arc>`s) and 3 `<Aperture><Contour>` mortises on `base` (`12` Ø10 mm dogbones = `24` `<Arc>`s). |
| ![](btl/btl_plate_top_side_60_stored.png) | ![](btl/btl_plate_top_side_60.png) | **Inclined Plate Tenons (60°)**<br>[btl_plate_top_side_60.btlx](btl_plate_top_side_60.btlx) · [btl_plate_top_side_60.btl](btl_plate_top_side_60.btl)<br>2 `<Part>`s: `<Outline><DualContour>` + `<JackRafterCut>` shoulder bevel on `upright`, and 3 ruled `<MillContour><DualContour>` mortises (`PrincipalContour` + `AssociatedContour` with tilted Ø10 mm `<Arc>`s) on `base`. |
| ![](btl/btl_plate_inplane_butterfly_stored.png) | ![](btl/btl_plate_inplane_butterfly.png) | **In-Plane Plate Butterfly Keys**<br>[btl_plate_inplane_butterfly.btlx](btl_plate_inplane_butterfly.btlx) · [btl_plate_inplane_butterfly.btl](btl_plate_inplane_butterfly.btl)<br>4 `<Part>`s: 2 plates with `<Outline><Contour>` half-butterfly edge housings (tangent-flank Ø10 mm `<Arc>` reliefs) + 2 wooden double-dovetail key `<Part>`s trimmed via sharp `<Outline><Contour>`. |
| ![](btl/btl_plate_outplane_fingers_stored.png) | ![](btl/btl_plate_outplane_fingers.png) | **Out-of-Plane Mitered Plate Fingers**<br>[btl_plate_outplane_fingers.btlx](btl_plate_outplane_fingers.btlx) · [btl_plate_outplane_fingers.btl](btl_plate_outplane_fingers.btl)<br>2 `<Part>`s: 45°-mitered `<Outline><DualContour>` and `<MillContour><DualContour>` finger cutouts along the folded seam. |
| ![](btl/btl_slotted_truss_node_stored.png) | ![](btl/btl_slotted_truss_node.png) | **Slotted Gusset Plate Truss Node**<br>[btl_slotted_truss_node.btlx](btl_slotted_truss_node.btlx) · [btl_slotted_truss_node.btl](btl_slotted_truss_node.btl)<br>3 `<Part>`s: axial `<Slot>` (`3-016-x`) kerfs and dowel `<Drilling>` (`3-040-x`) bores on `chord` and `web`, plus `connector_gusset` plate `<Part>` with matching `<Drilling>` pattern. |

### Beam Joinery Compendium

| Stored in BTLx / BTL (`Stock + Processings`) | Machined Solid (`Stock − Processings`) | Files & Stored Tags |
|---|---|---|
| ![](btl/btl_half_lap_splice_stored.png) | ![](btl/btl_half_lap_splice.png) | **Half-Lap Splice**<br>[btl_half_lap_splice.btlx](btl_half_lap_splice.btlx) · [btl_half_lap_splice.btl](btl_half_lap_splice.btl)<br>2 `<Part>`s: end-trim `<JackRafterCut>`s + parametric `<Lap>` (`3-030-x`) steps across full beam width on `RS 3` and `RS 1` with `<MachiningLimits>`. |
| ![](btl/btl_dovetail_half_lap_stored.png) | ![](btl/btl_dovetail_half_lap.png) | **Stopped Dovetail Half-Lap**<br>[btl_dovetail_half_lap.btlx](btl_dovetail_half_lap.btlx) · [btl_dovetail_half_lap.btl](btl_dovetail_half_lap.btl)<br>2 `<Part>`s: sharp `<JackRafterCut>` + `<MillContour>` shoulder cuts on the male dovetail beam, and a blind `<MillContour>` (`DepthBounded="yes"`, `Depth="60"`) with Ø16 mm tangent-flank `<Arc>` reliefs on the carrier beam. |
| ![](btl/btl_notched_oblique_thrust_stored.png) | ![](btl/btl_notched_oblique_thrust.png) | **Notched Oblique Thrust Joint**<br>[btl_notched_oblique_thrust.btlx](btl_notched_oblique_thrust.btlx) · [btl_notched_oblique_thrust.btl](btl_notched_oblique_thrust.btl)<br>2 `<Part>`s: angled `<JackRafterCut>` heel/toe planes on the inclined strut and an open two-plane V-notch `<MillContour>` across the carrier beam. |
| ![](btl/btl_chidori_puzzle_stored.png) | ![](btl/btl_chidori_puzzle.png) | **Chidori Three-Way Interlocking Node**<br>[btl_chidori_puzzle.btlx](btl_chidori_puzzle.btlx) · [btl_chidori_puzzle.btl](btl_chidori_puzzle.btl)<br>3 `<Part>`s: `<JackRafterCut>` + `<MillContour>` / `<FreeContour Recess="manual">` pockets paired with `<Shape><IndexedFaceSet>` target meshes for the preserved internal cylindrical post. |

## Element & Joinery BTLx / BTL Mapping {#fab_mapping}

### Timber Elements

| Element Class | Stored BTLx 2.2 Tags | Stored BTL V10.6 Records |
|---|---|---|
| `EdgeStraightElement` (rectangular) | `<Part Length Height Width>` + `<JackRafterCut>` + hosted `<Processings>` | `[PART]` + `1/2-010-x` (`CUT`) + processings |
| `EdgeStraightElement` (round) | `<Part>` + 2-`<Arc>` circular `<Outline ReferencePlaneID="5" Process="no">` + `<Processings>` | `[PART]` + `3-040-x` (`DRILLING`) / `CUT` |
| `EdgeStraightElement` (profile) | `<Part>` + `<Outline ReferencePlaneID="5" Process="yes"><Contour>` | `[PART]` + `4-250-0` (`FREECONTOUR`) |
| `EdgeVariableElement` | `<Part>` + `<Outline ReferencePlaneID="5" Process="yes"><DualContour>` | `[PART]` + `4-250-0` (`FREECONTOUR` dual chain) |
| `EdgeCurvedElement` | `<Part>` + `<FreeSurface>` NURBS patches + hosted `<Processings>` | `[PART]` + `COMMENT` + hosted processings |
| `EdgeRawElement` | `<Rawparts><Rawpart PartType="blank"><Shape><PartRefs>` + `<Part>` | `[RAWPART]` + `[PART]` + processings |
| `FacePlanarElement` | `<Part Height=thickness>` + `<Outline ReferencePlaneID="3">` (`<Contour>` / `<DualContour>`) + `<Apertures>` | `[PART]` + `4-250-3` (`FREECONTOUR`) |
| `FaceCurvedElement` | `<Part>` + `<FreeSurface>` NURBS patches + boundary `<Processings>` | `[PART]` + `COMMENT` + boundary processings |
| `NodeBlockElement` | `<Part>` + `<JackRafterCut>` / `<MillContour>` / `<FreeContour>` (+ `<Shape>` when `Recess="manual"`) | `[PART]` + `CUT` / `FREECONTOUR` |
| `NodeSupportElement` | Non-timber hardware (omitted from `<Parts>`); its `JointElement::support` emits `<Drilling>` counterbore + pin bores on the hosted column | Same on hosted `[PART]` |
| `JointPinElement` | Wooden dowel `<Part>` (steel fasteners omitted) + `<Drilling>` on target `<Part>`s | `[PART]` + `3-040-x` (`DRILLING`) |
| `JointConnectorPartElement` | Separate `<Part>` per wooden wedge, spline, butterfly key, or gusset plate + housings/slots/bores on target `<Part>`s | Separate `[PART]` + `FREECONTOUR` / `SLOT` / `DRILLING` |

### Plate & Beam Joinery

| Joint Family | Representative Constructors | Stored BTLx 2.2 / BTL 10.6 Geometry |
|---|---|---|
| Plate Top-to-Side (`90°`) | `top_side_three_tenons`, `top_side_tenons`, `top_side_dense_tenons`, `top_side_snap_fit` | Sharp male `<Outline><Contour>` (`0` `<Arc>`s) + female `<Aperture><Contour>` with Ø10 mm `<Arc>` reliefs (`4-250-3`) |
| Plate Top-to-Side (`≠ 90°`, Annen) | `top_side_three_tenons` (`θ ≠ 90°`), `top_side_annen_tenons`, `top_side_milled_wedge` | `<Outline><DualContour>` + `<MillContour><DualContour>` (`PrincipalContour` + `AssociatedContour`) with tilted Ø10 mm `<Arc>`s |
| Plate Side-to-Side In-Plane | `side_side_inplane_three_fingers`, `dovetails`, `butterfly_keys`, `tooth_keys` | `<Outline><Contour>` / `<MillContour>` pockets with Ø10 mm `<Arc>` reliefs + separate wooden key `<Part>`s |
| Plate Side-to-Side Out-of-Plane | `side_side_outplane_fingers`, `graded_fingers`, `miter_tenon`, `annen_fingers` | `<Outline><DualContour>` + `<MillContour><DualContour>` mitered finger cutouts |
| Plate Rotated, Cross & Top-to-Top | `side_side_rotated_*`, `JointVidyElement::folded_double_layer_node`, `cross_*`, `top_top_*`, `border` | `<JackRafterCut>`, `<SawContour>` / `<Outline>`, spline key `<Part>`s, and `<Drilling>` bore arrays |
| Beam Butts & Laps | `butt*`, `half_lap_splice`, `cross_half_lap` | `<JackRafterCut>` (`1/2-010-x`) and `<Lap>` (`3-030-x`) with `<MachiningLimits>` |
| Beam Gussets, Keys & Pins | `node_plate` + `slotted_plate`, `let_in_plate` + `rectangle_plate`, `butterfly_key`, `wedge`, `keyed_lierne`, `*_pins` | `<Slot>` (`3-016-x`), `<Drilling>` (`3-040-x`), dogboned `<MillContour>` housings, and connector `<Part>`s |
| 407-Design Beam Compendium (`data/joints/*.yaml`) | `JointBeamElement::from_library(...)` | All 407 records validated against `BTLx_2_2_0.xsd` and BTL 10.6 fixed-point format (`<JackRafterCut>`, `<Lap>`, `<Slot>`, `<Drilling>`, `<MillContour>` with Ø16 mm `<Arc>` reliefs, and `<FreeContour Recess="manual">` + `<Shape>` where blind undercuts or internal posts exist) |
