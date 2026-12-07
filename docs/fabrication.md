# CNC Fabrication (BTLx & BTL 10.6) {#fabrication}

[TOC]

Universal, controller-neutral **BTLx 2.2** (`.btlx`) and **BTL V10.6** (`.btl`) fabrication export and exact-BRep CSG verification for timber elements, plate joinery, beam connectors, and the 407-design joinery compendium.

Every `WoodSession` exports directly to both standards without proprietary CAM plugins or paid postprocessors. Any timber fabricator running Hundegger (`Cambium`), Weinmann, SCM (`Maestro`), Krüsi, Essetre, Dietrich's, Cadwork, SEMA, hsbcad, or Compass can open the generated files natively.

## Quick Start & Free Standard Viewers {#fab_quickstart}

```cpp
#include "wood_session.h"
#include "wood_btl.h"

// 1. Export any solved WoodSession directly to BTLx 2.2 (.btlx) and BTL 10.6 (.btl):
scene.btlx_dump(btlx_path("project"));
scene.btl_dump(btl_path("project"));

// 2. Inspect lowered CNC operations, fabricability tier, CSG volume checks, and exact post-CNC BReps:
BtlOptions opts;
opts.plate_tool_diameter = 16.0; // mm -> R = 8.1 mm female dogbones on plates
opts.beam_tool_diameter  = 20.0; // mm -> R = 10.1 mm female dogbones on beams
opts.relief_margin       = 0.1;  // mm clearance margin

const WoodBtl btl(scene, opts);
for (const BtlCheck& chk : btl.checks(scene)) {
    assert(chk.ok);
}
WoodSession machined = btl.machined_session(); // exact BReps with cylindrical dogbone bores
```

To preview any exported `.btlx` or `.btl` file (including every downloadable file in the showcase below) without buying any third-party software:

1. **Browser — BTL Web Viewer** ([btlwebviewer.lignocam.com](https://btlwebviewer.lignocam.com/)): open the page in any browser and drag-and-drop the `.btlx` or `.btl` file onto the viewport to inspect parts, reference sides, contours, drillings, and 3D assembly placement.
2. **Desktop — design2machine BTL-Viewer** ([github.com/design2machine/BtlViewer/releases](https://github.com/design2machine/BtlViewer/releases)): open `.btlx` or `.btl` locally to inspect the machining tree, `RS 1..6` reference frames, `<ProcessingGroup>` parameters, and XSD schema validity.

## Part Reference Frame & RS 1..6 Convention {#fab_frames}

Following the *design2machine* BTLx specification, every timber member or wooden connector piece is placed in a right-handed local stock frame `PartRef` (`<Transformation><Position>`) with dimensions in millimetres and stock box `[0, L] × [0, H] × [0, W]` (`+X = Length`, `+Y = Height`, `+Z = Width`, `z = x × y`).

Machining operations are anchored to the six standard right-handed reference sides `RS 1..6` (with `+Z_rs` pointing **outward** from the wood and machining depth running along `-Z_rs` into the wood), or to a `<UserReferencePlane ID="100..">` for arbitrary 5-axis compound faces:

| Plane ID | Member Face | Origin in `PartRef` | `+X_rs` | `+Y_rs` | Outward `+Z_rs` | Typical Operations |
|---|---|---|---|---|---|---|
| `RS 1` | Bottom (`Y = 0`) | `(0, 0, 0)` | `(1, 0, 0)` | `(0, 0, 1)` | `(0, -1, 0)` | Underside laps, housings, drills |
| `RS 2` | Back (`Z = 0`) | `(0, H, 0)` | `(1, 0, 0)` | `(0, -1, 0)` | `(0, 0, -1)` | Side mortises, V-notches, cross bores |
| `RS 3` | Top (`Y = H`) | `(0, H, W)` | `(1, 0, 0)` | `(0, 0, -1)` | `(0, 1, 0)` | Plate `<Outline>` / `<Apertures>`, top `<Lap>`, pockets |
| `RS 4` | Front (`Z = W`) | `(0, 0, W)` | `(1, 0, 0)` | `(0, 1, 0)` | `(0, 0, 1)` | Front housings, side slots |
| `RS 5` | Start end (`X = 0`) | `(0, 0, 0)` | `(0, 0, 1)` | `(0, 1, 0)` | `(-1, 0, 0)` | Round/profile beam `<Outline>`, end `<Slot>` |
| `RS 6` | End grain (`X = L`) | `(L, H, 0)` | `(0, 0, 1)` | `(0, -1, 0)` | `(1, 0, 0)` | End-grain slots, tenon kerfs, dowels |
| `ID >= 100` | `<UserReferencePlane>` | Arbitrary `(x, y, z)` | Unit `e_x` | Unit `e_y` | `e_x × e_y` | Compound 5-axis plane cuts, oblique pockets |

## Corner Relief Rule & 3-Tier Lowering {#fab_relief}

A rotating cylindrical endmill of diameter `D` cannot cut a sharp concave interior pocket corner (`< 180°`) without leaving a fillet of radius `R = D / 2` that blocks a sharp mating tenon. Relying on machine postprocessors (`Recess="automatic"`) is non-portable across shop controllers, because a single `.btlx` file does not tell every postprocessor which contour belongs to a male tenon versus a female housing.

`WoodBtl` resolves this deterministically in the exported geometry:

- **Male tenons, fingers, dovetail tails, wedges, and keys (`target 0` / protruding perimeters)**: exported with **razor-sharp `<Line>` corners** (`0` relief arcs), because the cylindrical cutter machines around the *outside* of convex corners cleanly.
- **Female mortises, `<Apertures>`, blind housings, and key pockets (`target >= 1`, connector housings, and interior holes)**: every trapped concave corner (`β < 172°` bounded by wood on both walls) receives a baked circular **`<Arc>` dogbone** along the corner bisector (or a **T-bone `<Arc>`** along the longer wall when a narrow slot cannot fit a symmetric bisector) with radius `R = 0.5 * D_tool + margin` and `Recess="noPassOver"`, clearing the sharp male vertex by `~0.1 mm`.
- **Open two-plane through-kerfs** (full-width `<Lap>` steps and open across-the-beam 2-plane V-notches): machined sharp by `<Lap>`, saw kerf, or tilted 5-axis endmill without unnecessary relief troughs across bearing faces.

Each joint feature is lowered through a 3-tier hierarchy:

1. **Tier 1 — Native Parametric Macros**: `<JackRafterCut>` (`CUT` in BTL 10.6) for half-space plane cuts and bevels, `<Drilling>` (`DRILLING`) for cylindrical bores and circular counterbores, `<Lap>` (`LAP`) for full-width orthogonal steps, and `<Slot>` (`SLOT`) for end/through gusset kerfs.
2. **Tier 2 — Standard 3-Axis & 5-Axis Contours**: `<Outline>` and `<Aperture>` on `RS 3` / `RS 5`, `<MillContour>` / `<SawContour>` (`FREECONTOUR` in BTL 10.6) with `<Contour>` for 3-axis prisms and `<DualContour>` (`<PrincipalContour>` + `<AssociatedContour>`) for 5-axis inclined/tapered ruled walls, plus `<FreeSurface>` NURBS patches for curved glulam and shells.
3. **Tier 3 — Manual Chisel Hybrid (`Fabricability::manual_chisel`)**: joints with blind internal undercuts, non-ruled polyhedral cavities (e.g. Kawai Tsugite), or preserved internal round necks (e.g. Chidori) emit CNC roughing pockets marked `Recess="manual"` together with the exact finished X3D `<Shape><IndexedFaceSet>` target mesh on `<Part>`.

| `BtlOptions` Field | Default | Purpose |
|---|---|---|
| `btlx_version` | `"2.2.0"` | Target BTLx schema version (`"2.2.0"` default; `"2.1.0"` or `"2.4.0"` optional) |
| `plate_tool_diameter` | `16.0` mm | Endmill diameter for plate female dogbones (`R = 8.1 mm`; `0` disables) |
| `beam_tool_diameter` | `20.0` mm | Endmill diameter for beam female dogbones (`R = 10.1 mm`; `0` disables) |
| `relief_margin` | `0.1` mm | Extra radial clearance added to `0.5 * tool_diameter` at relieved corners |
| `emit_markings` | `true` | Emits `<Text>` (`TEXT`) member numbering on `RS 3` |

## Visual Showcase & Downloadable BTLx / BTL Files {#fab_showcase}

Every figure below is rendered directly from `WoodBtl::machined_session()` — reconstructing each member strictly from its exported BTLx stock, `<Outlines>`, `<Apertures>`, `<Processings>`, and analytic cylindrical dogbone bores — and verified for XSD schema compliance, volume parity, and zero male-female overlap. Download any `.btlx` or `.btl` file below and drop it into the [BTL Web Viewer](https://btlwebviewer.lignocam.com/).

### Elements & Reference Operations

| Post-CNC Machined Exact BRep | Verification Files & Emitted Operations |
|---|---|
| ![](btl/btl_beam_cut_drill.png) | **Compound Beam Cut & Inclined Bore** (`five_axis`)<br>Download: [btl_beam_cut_drill.btlx](btl_beam_cut_drill.btlx) · [btl_beam_cut_drill.btl](btl_beam_cut_drill.btl)<br>Operations: compound `<JackRafterCut>` (`Angle` + `Inclination` on `RS 1..4`) and oblique through `<Drilling>` with exact elliptical entry/exit loops. |
| ![](btl/btl_column_support.png) | **Column on Steel Base Support** (`five_axis`)<br>Download: [btl_column_support.btlx](btl_column_support.btlx) · [btl_column_support.btl](btl_column_support.btl)<br>Operations: `NodeSupportElement` hardware excluded from timber bill of materials; circular base-plate recess recognized as an exact `<Drilling>` counterbore on `RS 5` alongside 3 inclined pin `<Drilling>` bores. |
| ![](btl/btl_beveled_plate.png) | **Beveled Plate with Dogboned Aperture & Bore** (`five_axis`)<br>Download: [btl_beveled_plate.btlx](btl_beveled_plate.btlx) · [btl_beveled_plate.btl](btl_beveled_plate.btl)<br>Operations: 5-axis `<Outline><DualContour>` for the beveled edge, `<MillContour>` rectangular through-aperture with 4 cylindrical Ø16 mm `<Arc>` dogbones, and orthogonal `<Drilling>`. |

### Plate & Gusset Joinery

| Post-CNC Machined Exact BRep | Verification Files & Emitted Operations |
|---|---|
| ![](btl/btl_plate_top_side_90.png) | **Orthogonal Top-to-Side Plate Tenons, 90°** (`three_axis`)<br>Download: [btl_plate_top_side_90.btlx](btl_plate_top_side_90.btlx) · [btl_plate_top_side_90.btl](btl_plate_top_side_90.btl)<br>Operations: sharp 16-segment `<Outline><Contour>` on the male upright plate (`0` relief arcs) and 3 `<Aperture><Contour>` mortises on the female base plate with 12 cylindrical Ø16 mm dogbones (`24` `<Arc>` halves). |
| ![](btl/btl_plate_top_side_60.png) | **Inclined Top-to-Side Plate Tenons, 60°** (`five_axis`)<br>Download: [btl_plate_top_side_60.btlx](btl_plate_top_side_60.btlx) · [btl_plate_top_side_60.btl](btl_plate_top_side_60.btl)<br>Operations: 5-axis `<Outline><DualContour>` + `<JackRafterCut>` shoulder bevel on the male plate, and 3 inclined `<MillContour><DualContour>` mortises with tilted Ø16 mm cylindrical dogbones on the female plate. |
| ![](btl/btl_plate_inplane_butterfly.png) | **In-Plane Plate Butterfly Keys** (`three_axis`)<br>Download: [btl_plate_inplane_butterfly.btlx](btl_plate_inplane_butterfly.btlx) · [btl_plate_inplane_butterfly.btl](btl_plate_inplane_butterfly.btl)<br>Operations: both mating plates receive `<Outline>` half-butterfly housings on `RS 3` with Ø16 mm `<Arc>` dogbones at the acute dovetail corners, plus 2 sharp-cornered double-dovetail wooden key `<Part>`s. |
| ![](btl/btl_plate_outplane_fingers.png) | **Out-of-Plane Mitered Plate Fingers** (`five_axis`)<br>Download: [btl_plate_outplane_fingers.btlx](btl_plate_outplane_fingers.btlx) · [btl_plate_outplane_fingers.btl](btl_plate_outplane_fingers.btl)<br>Operations: 45° mitered `<Outline><DualContour>` + `<MillContour><DualContour>` finger pockets along the folded corner seam. |
| ![](btl/btl_slotted_truss_node.png) | **Slotted Gusset Plate Truss Node** (`five_axis`)<br>Download: [btl_slotted_truss_node.btlx](btl_slotted_truss_node.btlx) · [btl_slotted_truss_node.btl](btl_slotted_truss_node.btl)<br>Operations: Tier 1 axial `<Slot>` kerfs and cross dowel `<Drilling>` bores on chord and web beams, plus the wooden gusset plate exported as its own `<Part>` with matched `<Drilling>` pattern. |

### Beam Compendium Across All Three Fabricability Tiers

| Post-CNC Machined Exact BRep | Verification Files & Emitted Operations |
|---|---|
| ![](btl/btl_half_lap_splice.png) | **Half-Lap Splice** (`three_axis`, Tier 1 Macro)<br>Download: [btl_half_lap_splice.btlx](btl_half_lap_splice.btlx) · [btl_half_lap_splice.btl](btl_half_lap_splice.btl)<br>Operations: native Tier 1 `<Lap>` (`LAP` in BTL 10.6) on `RS 3` and `RS 1` with sharp 90° step shoulders across the full beam width. |
| ![](btl/btl_dovetail_half_lap.png) | **Stopped Dovetail Half-Lap** (`three_axis`, Tier 2 Blind Housing)<br>Download: [btl_dovetail_half_lap.btlx](btl_dovetail_half_lap.btlx) · [btl_dovetail_half_lap.btl](btl_dovetail_half_lap.btl)<br>Operations: sharp `<JackRafterCut>` + `<MillContour>` flanks on the male dovetail member, and a blind `<MillContour>` housing (`DepthBounded="yes"`, `Depth="60"`) on `RS 1` with Ø20 mm cylindrical `<Arc>` dogbone reliefs at both trapped interior corners. |
| ![](btl/btl_notched_oblique_thrust.png) | **Notched Oblique Thrust Joint** (`three_axis`, Open Two-Plane V-Notch)<br>Download: [btl_notched_oblique_thrust.btlx](btl_notched_oblique_thrust.btlx) · [btl_notched_oblique_thrust.btl](btl_notched_oblique_thrust.btl)<br>Operations: compound `<JackRafterCut>` heel/toe planes on the inclined strut and an unobstructed two-plane V-notch `<MillContour>` across the carrier width keeping the compression bearing heel sharp. |
| ![](btl/btl_chidori_puzzle.png) | **Chidori Three-Way Interlocking Node** (`manual_chisel`, Tier 3 Hybrid)<br>Download: [btl_chidori_puzzle.btlx](btl_chidori_puzzle.btlx) · [btl_chidori_puzzle.btl](btl_chidori_puzzle.btl)<br>Operations: internal preserved cylindrical neck (`JointElement::target_posts`) flagged `Fabricability::manual_chisel`; emits CNC roughing pockets (`Recess="manual"`) plus the exact finished X3D `<Shape>` solid on `<Part>`. |

## Timber Element Fabricability Matrix {#fab_elements}

| Element Class | Exported BTLx Representation | BTL 10.6 Fallback | Default Fabricability |
|---|---|---|---|
| `EdgeStraightElement` (rectangular) | `<Part Length Height Width>` + end `<JackRafterCut>`s + hosted joint processings | `[PART]` + `CUT` + processings | `three_axis` (`five_axis` with compound cuts/drills) |
| `EdgeStraightElement` (round cylinder) | `<Part>` + circular 2-arc `<Outline ReferencePlaneID="5" Process="no">` + bores/cuts | `[PART]` (`ANNOTATION: "Round R=..."`) + `DRILLING`/`CUT` | `three_axis` / `five_axis` |
| `EdgeStraightElement` (custom profile) | `<Part>` + `<Outline ReferencePlaneID="5" Process="yes">` profile contour | `[PART]` + `FREECONTOUR` | `three_axis` (`five_axis` if hollow/undercut) |
| `EdgeVariableElement` | Bounding `<Part>` + `<Outline ReferencePlaneID="5"><DualContour>` tapered sweep | `[PART]` + `CUT` planes / `FREECONTOUR` | `five_axis` |
| `EdgeCurvedElement` | Bounding `<Part>` + exact `<FreeSurface>` NURBS patches + hosted cuts | `[PART]` + `COMMENT` (NURBS surfaces require BTLx) | `five_axis` |
| `EdgeRawElement` | `<Rawparts><Rawpart PartType="blank"><Shape>` linked via `<PartRefs>` to `<Part>` | `[PART]` (`PARTTYPE: "Rawpart"`) + processings | `five_axis` |
| `FacePlanarElement` | `<Part Height=thickness>` + `<Outline ReferencePlaneID="3">` (`<Contour>` or `<DualContour>`) + `<Apertures>` | `[PART]` + `FREECONTOUR` perimeter & apertures | `three_axis` (orthogonal) / `five_axis` (beveled) |
| `FaceCurvedElement` | Bounding `<Part>` + exact `<FreeSurface>` NURBS shell patches + boundary cuts | `[PART]` + `COMMENT` (NURBS surfaces require BTLx) | `five_axis` |
| `NodeBlockElement` | `<Part>` + `<JackRafterCut>` / `<Outline>` / `<FreeContour>` + X3D `<Shape>` when freeform | `[PART]` + `CUT` / `FREECONTOUR` | `three_axis` / `five_axis` / `manual_chisel` |
| `NodeSupportElement` | Excluded from timber `<Parts>` BOM; its `JointElement::support` recess & pin bores machine the hosted column | Same | Non-timber hardware |
| `JointPinElement` | Wooden dowel `<Part>` (or excluded steel bolt); hosted `<Drilling>` bores on every target member | `[PART]` + `DRILLING` on targets | `three_axis` (orthogonal) / `five_axis` (skewed) |
| `JointConnectorPartElement` | Separate `<Part>` for each wooden wedge, spline, butterfly key, or gusset plate + female housings on targets | Separate `[PART]` + `FREECONTOUR`/`SLOT`/`DRILLING` | `three_axis` / `five_axis` |

## Joinery Fabricability Reference {#fab_joinery}

### Plate Joint Families (`JointPlateElement`)

| Plate Joint Family | Representative Constructors | BTLx Lowering | Fabricability |
|---|---|---|---|
| Top-to-Side (90°) | `top_side_three_tenons`, `top_side_tenons`, `top_side_dense_tenons`, `top_side_snap_fit` | Sharp male `<Outline><Contour>` + female `<Aperture><Contour>` with Ø16 mm `<Arc>` dogbones | `three_axis` |
| Top-to-Side (inclined `≠ 90°`, Annen) | `top_side_three_tenons` (`θ ≠ 90°`), `top_side_annen_tenons`, `top_side_milled_wedge` | 5-axis `<Outline><DualContour>` + `<MillContour><DualContour>` with tilted Ø16 mm dogbones | `five_axis` |
| Side-to-Side In-Plane | `side_side_inplane_three_fingers`, `dovetails`, `butterfly_keys`, `tooth_keys` | Sharp male fingers / key `<Part>`s + female `<MillContour>` edge pockets with Ø16 mm `<Arc>` dogbones | `three_axis` (`five_axis` for skewed `splayed_scarf`) |
| Side-to-Side Out-of-Plane | `side_side_outplane_fingers`, `graded_fingers`, `miter_tenon`, `tenons`, `annen_fingers` | Ruled `<Outline><DualContour>` + `<MillContour><DualContour>` mitered pockets | `five_axis` (`three_axis` for 90° `notch` / `three_fingers`) |
| Side-to-Side Rotated & Vidy | `side_side_rotated_miter`, `rotated_hooks`, `rotated_keys`, `JointVidyElement::folded_double_layer_node` | `<JackRafterCut>` / `<SawContour><DualContour>` seams + spline key `<Part>`s + pin `<Drilling>`s | `five_axis` |
| Cross | `cross_slot`, `cross_half_lap`, `cross_sliced_half_lap`, `cross_brussels_half_lap` | `<Outline><Contour>` / `<SawContour>` slots + optional relief `<Drilling>`s | `three_axis` (90°) / `five_axis` (oblique) |
| Top-to-Top & Border | `top_top_centre_pin`, `circle_pins`, `ring_pins`, `grid_pins`, `rectangle_pins`, `border` | Multi-bore `<Drilling>` arrays + `<Outline>` border trims | `three_axis` |

### Beam Connectors & Automatic Joints (`JointBeamElement`)

| Beam Joint / Connector | Constructors | BTLx Lowering | Fabricability |
|---|---|---|---|
| Plane Butts | `butt`, `butt_side_side`, `butt_top_side` | `<JackRafterCut>` (`RS 1..4` or `<UserReferencePlane>`) + run-on stock sizing | `three_axis` / `five_axis` |
| Slotted Gusset & Let-In Plates | `node_plate` + `slotted_plate`, `let_in_plate` + `rectangle_plate` | Tier 1 `<Slot>` + `<Drilling>` pin bores on beams + separate plate `<Part>` | `three_axis` / `five_axis` |
| Wooden Keys, Wedges & Keyed Lierne | `butterfly_key`, `wedge`, `keyed_lierne` | Dogbone-relieved `<MillContour>` female housings on members + separate wedge/key `<Part>`s | `three_axis` (orthogonal) / `five_axis` (compound) |
| Dowels & Skewed/Headed Pins | `centred_pins`, `skewed_pins`, `headed_pins` | `<Drilling>` (`DepthLimited="no"` through or `"yes"` blind/counterbored) | `three_axis` (orthogonal) / `five_axis` (skewed) |

### 407-Design Beam Joinery Compendium (`data/joints/*.yaml`)

All **407** parametric carpentry records in `JointBeamElement::from_library` are verified by `joint_btl` (`BTL_FULL_LIBRARY=1`) for XSD schema validity, BTL 10.6 fixed-point formatting, post-CNC volume parity, and collision-free assembly:

- **`256 / 407` designs (`62.9%`)** are **100% CNC-fabricatable** directly with standard 3-axis or 5-axis cutters and automatic female dogbone reliefs (zero manual chiseling).
- **`151 / 407` designs (`37.1%`)** contain traditional hand-cut blind internal corners, non-ruled polyhedral sectors (e.g. *Kawai Tsugite*), or preserved internal round necks (e.g. *Chidori*), and export CNC roughing pockets (`Recess="manual"`) paired with exact X3D `<Shape>` target solids.

| Compendium Chapter (`data/joints/`) | Total Designs | `three_axis` (3-Axis CNC) | `five_axis` (5-Axis CNC) | `manual_chisel` (CNC Rough + Chisel) |
|---|---:|---:|---:|---:|
| `splicing.yaml` — Splicing Joints | 111 | 37 | 20 | 54 |
| `corner.yaml` — Corner Joints | 79 | 31 | 12 | 36 |
| `t.yaml` — T-Joints & Bridles | 81 | 35 | 25 | 21 |
| `angled.yaml` — Angled & Oblique Thrust Joints | 31 | 17 | 14 | 0 |
| `cross_lap.yaml` — Cross-Lap & Halving Joints | 31 | 15 | 8 | 8 |
| `specialty.yaml` — Multi-Member & Puzzle Nodes | 29 | 3 | 4 | 22 |
| `case_corner.yaml` — Casework Corner Joints | 15 | 11 | 2 | 2 |
| `case_t.yaml` — Casework T-Housings | 7 | 7 | 0 | 0 |
| `case_end.yaml` — Casework Board Splices | 10 | 6 | 0 | 4 |
| `case_edge.yaml` — Casework Edge Joints | 13 | 6 | 3 | 4 |
| **Total Verified Compendium** | **407** | **168 (41.3%)** | **88 (21.6%)** | **151 (37.1%)** |
