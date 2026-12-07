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

// 2. Inspect lowered CNC operations, fabricability tier, CSG volume checks, exact post-CNC BReps, and 3D toolpaths:
BtlOptions opts;
opts.plate_tool_diameter = 10.0; // mm -> R = 5.1 mm female dogbones on plates
opts.beam_tool_diameter  = 16.0; // mm -> R = 8.1 mm female dogbones on beams
opts.relief_margin       = 0.1;  // mm clearance margin

const WoodBtl btl(scene, opts);
for (const BtlCheck& chk : btl.checks(scene)) {
    assert(chk.ok);
}
WoodSession machined = btl.machined_session(true, true); // exact NURBS BReps + 3D CNC toolpaths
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
- **Female mortises, `<Apertures>`, blind housings, and key pockets (`target >= 1`, connector housings, and interior holes)**: every trapped concave corner (`β < 172°` bounded by wood on both walls) receives a baked circular **`<Arc>` relief** with radius `R = 0.5 * D_tool + margin` and `Recess="noPassOver"`:
  - **Square and obtuse corners (`β >= 82°`)**: symmetric **bisector dogbone** clearing the mating vertex equally along both walls (falling back to a single-wall **T-bone** in narrow slots).
  - **Acute dovetail and butterfly corners (`β < 82°`)**: **tangent-flank relief** kept tangent to the load-bearing angled dovetail flank so the wedging surface remains 100% straight while relieving cleanly into the back wall.
- **Open two-plane through-kerfs** (full-width `<Lap>` steps and open across-the-beam 2-plane V-notches): machined sharp by `<Lap>`, saw kerf, or tilted 5-axis endmill without unnecessary relief troughs across bearing faces.

Each joint feature is lowered through a 3-tier hierarchy:

1. **Tier 1 — Native Parametric Macros**: `<JackRafterCut>` (`CUT` in BTL 10.6) for half-space plane cuts and bevels, `<Drilling>` (`DRILLING`) for cylindrical bores and circular counterbores, `<Lap>` (`LAP`) for full-width orthogonal steps, and `<Slot>` (`SLOT`) for end/through gusset kerfs.
2. **Tier 2 — Standard 3-Axis & 5-Axis Contours**: `<Outline>` and `<Aperture>` on `RS 3` / `RS 5`, `<MillContour>` / `<SawContour>` (`FREECONTOUR` in BTL 10.6) with `<Contour>` for 3-axis prisms and `<DualContour>` (`<PrincipalContour>` + `<AssociatedContour>`) for 5-axis inclined/tapered ruled walls, plus `<FreeSurface>` NURBS patches for curved glulam and shells.
3. **Tier 3 — Manual Chisel Hybrid (`Fabricability::manual_chisel`)**: joints with blind internal undercuts, non-ruled polyhedral cavities (e.g. Kawai Tsugite), or preserved internal round necks (e.g. Chidori) emit CNC roughing pockets marked `Recess="manual"` together with the exact finished X3D `<Shape><IndexedFaceSet>` target mesh on `<Part>`.

| `BtlOptions` Field | Default | Purpose |
|---|---|---|
| `btlx_version` | `"2.2.0"` | Target BTLx schema version (`"2.2.0"` default; `"2.1.0"` or `"2.4.0"` optional) |
| `plate_tool_diameter` | `10.0` mm | Router diameter for plate female dogbones & toolpaths (`R = 5.1 mm`; `0` disables) |
| `beam_tool_diameter` | `16.0` mm | End-mill diameter for beam female dogbones & toolpaths (`R = 8.1 mm`; `0` disables) |
| `relief_margin` | `0.1` mm | Extra radial clearance added to `0.5 * tool_diameter` at relieved corners |
| `emit_markings` | `true` | Emits `<Text>` (`TEXT`) member numbering on `RS 3` |

## CNC Toolpath Generation & Preview {#fab_toolpaths}

Alongside the controller-neutral `.btlx` and `.btl` files, `WoodBtl` synthesizes explicit 3D CNC toolpath trajectories (`btl.toolpaths()` and `btl.add_toolpaths_to_session(session)` / `btl.machined_session(true, true)`) directly from every lowered `<Outline>`, `<Aperture>`, and `<Processing>` so tool entry, cutter compensation, corner-relief motion, and multi-axis reachability can be inspected visually in `laika` alongside standard BTL viewers:

1. **End-Mill & Router Cutter Compensation (`BtlToolKind::end_mill`)**:
   - **Outer `<Outline>` perimeters**: offset outward by `+0.5 * D_tool` with round corner roll-around on sharp male tenons and direct center-pokes into indented female key housings.
   - **Closed `<Aperture>` & `<MillContour>` pockets**: offset inward by `-0.5 * D_tool`; at every baked dogbone `<Arc>` of radius `0.5 * D_tool + margin`, the cutter centerline drives straight into the dogbone circle center `arc_center` and out onto the next wall's offset line, with inner pocket-clearing rings on wide cavities and multi-level Z step-down passes.
   - **Open-mouth housings (`FaceLimited="no"` segments)**: open boundary segments expand outward into free air before offsetting so the cutter plunges outside the timber stock, enters the housing mouth cleanly, relieves the trapped interior corners, and exits back to safe clearance (`+14 mm` along `+Z_rp`).
   - **Tier 1 `<Lap>`**: multi-level zig-zag clearing raster extending into free air on open faces and stopping `0.5 * D_tool` inside bounded shoulders.
2. **5-Axis Flank Rulings (`BtlMotionKind::tool_axis`)**: on `<DualContour>` beveled perimeters and inclined 5-axis mortises, cutter passes interpolate between the offset `<PrincipalContour>` and `<AssociatedContour>` while emitting periodic cutter-axis orientation rulings along the tilted flank.
3. **Saw & Slot Passes (`BtlToolKind::saw_blade`)**: `<JackRafterCut>` planes clip against the stock box to trace the saw-blade kerf perimeter and cross-stroke with exterior lead-in/retract; `<Slot>` and `<SawCut>` trace multi-depth axial kerf passes from the open end.
4. **Drill Plunges (`BtlToolKind::drill_bit`)**: `<Drilling>` emits a safe-clearance approach along the bore axis, linear feed plunge to full ortho/slant depth, entry bore perimeter ring (plus bottom ring on blind counterbores), and axial retract.

| Stroke Style in Figures | Motion / Tool Category |
|---|---|
| **Crimson solid + arrow** | End-mill / router cutting feed (`<Outline>`, `<Aperture>`, `<MillContour>`, `<Lap>`, dogbone pokes) |
| **Cobalt blue solid + arrow** | Saw-blade / slot-cutter kerf pass (`<JackRafterCut>`, `<SawCut>`, `<Slot>`, `<SawContour>`) |
| **Forest green solid + arrow** | Drill plunge centerline & bore diameter ring (`<Drilling>`) |
| **Amber dashed** | Safe-clearance rapid, lead-in plunge, and retract (`+14 mm` along `+Z_rp`) |
| **Violet dashed** | 5-axis cutter-axis flank orientation rulings (`<DualContour>`) |

## Visual Showcase & Downloadable BTLx / BTL Files {#fab_showcase}

Every figure below is rendered directly from `WoodBtl::machined_session(true, true)` — reconstructing each member as a watertight analytic NURBS `BRep` strictly from its exported BTLx stock, `<Outlines>`, `<Apertures>`, and `<Processings>` (with smooth degree-(2,1) rational cylindrical dogbone faces and generated 3D CNC toolpaths overlaid) — and verified for XSD schema compliance, face tessellation integrity, volume parity, and zero male-female overlap. Download any `.btlx` or `.btl` file below and drop it into the [BTL Web Viewer](https://btlwebviewer.lignocam.com/).

### Elements & Reference Operations

| Post-CNC Machined Exact BRep | Verification Files & Emitted Operations |
|---|---|
| ![](btl/btl_beam_cut_drill.png) | **Compound Beam Cut & Inclined Bore** (`five_axis`)<br>Download: [btl_beam_cut_drill.btlx](btl_beam_cut_drill.btlx) · [btl_beam_cut_drill.btl](btl_beam_cut_drill.btl)<br>Operations: compound `<JackRafterCut>` (`Angle` + `Inclination` on `RS 1..4`) and oblique through `<Drilling>` with exact elliptical entry/exit loops. |
| ![](btl/btl_column_support.png) | **Column on Steel Base Support** (`five_axis`)<br>Download: [btl_column_support.btlx](btl_column_support.btlx) · [btl_column_support.btl](btl_column_support.btl)<br>Operations: `NodeSupportElement` hardware excluded from timber bill of materials; circular base-plate recess recognized as an exact `<Drilling>` counterbore on `RS 5` alongside 3 inclined pin `<Drilling>` bores. |
| ![](btl/btl_beveled_plate.png) | **Beveled Plate with Dogboned Aperture & Bore** (`five_axis`)<br>Download: [btl_beveled_plate.btlx](btl_beveled_plate.btlx) · [btl_beveled_plate.btl](btl_beveled_plate.btl)<br>Operations: 5-axis `<Outline><DualContour>` for the beveled edge, top-setup `RS 3` `<MillContour>` rectangular through-aperture with 4 cylindrical Ø10 mm `<Arc>` dogbones + inner clearing pass, and orthogonal `<Drilling>`. |

### Plate & Gusset Joinery

| Post-CNC Machined Exact BRep & Toolpaths | Verification Files & Emitted Operations |
|---|---|
| ![](btl/btl_plate_top_side_90.png) | **Orthogonal Top-to-Side Plate Tenons, 90°** (`three_axis`)<br>Download: [btl_plate_top_side_90.btlx](btl_plate_top_side_90.btlx) · [btl_plate_top_side_90.btl](btl_plate_top_side_90.btl)<br>Operations: sharp 16-segment `<Outline><Contour>` on the male upright plate (`0` relief arcs) and 3 `<Aperture><Contour>` mortises on the female base plate with 12 cylindrical Ø10 mm dogbones (`24` `<Arc>` halves). |
| ![](btl/btl_plate_top_side_60.png) | **Inclined Top-to-Side Plate Tenons, 60°** (`five_axis`)<br>Download: [btl_plate_top_side_60.btlx](btl_plate_top_side_60.btlx) · [btl_plate_top_side_60.btl](btl_plate_top_side_60.btl)<br>Operations: 5-axis `<Outline><DualContour>` + `<JackRafterCut>` shoulder bevel on the male plate, and 3 inclined `<MillContour><DualContour>` mortises with tilted Ø10 mm cylindrical dogbones and 5-axis flank rulings on the female plate. |
| ![](btl/btl_plate_inplane_butterfly.png) | **In-Plane Plate Butterfly Keys** (`three_axis`)<br>Download: [btl_plate_inplane_butterfly.btlx](btl_plate_inplane_butterfly.btlx) · [btl_plate_inplane_butterfly.btl](btl_plate_inplane_butterfly.btl)<br>Operations: both mating plates receive `<Outline>` half-butterfly housings on `RS 3` with tangent-flank Ø10 mm `<Arc>` reliefs preserving the angled dovetail flanks, plus 2 sharp-cornered double-dovetail wooden key `<Part>`s. |
| ![](btl/btl_plate_outplane_fingers.png) | **Out-of-Plane Mitered Plate Fingers** (`five_axis`)<br>Download: [btl_plate_outplane_fingers.btlx](btl_plate_outplane_fingers.btlx) · [btl_plate_outplane_fingers.btl](btl_plate_outplane_fingers.btl)<br>Operations: 45° mitered `<Outline><DualContour>` + `<MillContour><DualContour>` finger pockets along the folded corner seam. |
| ![](btl/btl_slotted_truss_node.png) | **Slotted Gusset Plate Truss Node** (`five_axis`)<br>Download: [btl_slotted_truss_node.btlx](btl_slotted_truss_node.btlx) · [btl_slotted_truss_node.btl](btl_slotted_truss_node.btl)<br>Operations: Tier 1 axial `<Slot>` kerfs and cross dowel `<Drilling>` bores on chord and web beams, plus the wooden gusset plate exported as its own `<Part>` with matched `<Drilling>` pattern. |

### Beam Compendium Across All Three Fabricability Tiers

| Post-CNC Machined Exact BRep | Verification Files & Emitted Operations |
|---|---|
| ![](btl/btl_half_lap_splice.png) | **Half-Lap Splice** (`three_axis`, Tier 1 Macro)<br>Download: [btl_half_lap_splice.btlx](btl_half_lap_splice.btlx) · [btl_half_lap_splice.btl](btl_half_lap_splice.btl)<br>Operations: native Tier 1 `<Lap>` (`LAP` in BTL 10.6) on `RS 3` and `RS 1` with sharp 90° step shoulders across the full beam width. |
| ![](btl/btl_dovetail_half_lap.png) | **Stopped Dovetail Half-Lap** (`three_axis`, Tier 2 Blind Housing)<br>Download: [btl_dovetail_half_lap.btlx](btl_dovetail_half_lap.btlx) · [btl_dovetail_half_lap.btl](btl_dovetail_half_lap.btl)<br>Operations: sharp `<JackRafterCut>` + `<MillContour>` flanks on the male dovetail member, and a blind `<MillContour>` housing (`DepthBounded="yes"`, `Depth="60"`) on `RS 1` with Ø16 mm tangent-flank cylindrical `<Arc>` corner reliefs and air-entry pocket toolpaths. |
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
| Top-to-Side (90°) | `top_side_three_tenons`, `top_side_tenons`, `top_side_dense_tenons`, `top_side_snap_fit` | Sharp male `<Outline><Contour>` + female `<Aperture><Contour>` with Ø10 mm `<Arc>` dogbones | `three_axis` |
| Top-to-Side (inclined `≠ 90°`, Annen) | `top_side_three_tenons` (`θ ≠ 90°`), `top_side_annen_tenons`, `top_side_milled_wedge` | 5-axis `<Outline><DualContour>` + `<MillContour><DualContour>` with tilted Ø10 mm dogbones | `five_axis` |
| Side-to-Side In-Plane | `side_side_inplane_three_fingers`, `dovetails`, `butterfly_keys`, `tooth_keys` | Sharp male fingers / key `<Part>`s + female `<MillContour>` edge pockets with Ø10 mm `<Arc>` dogbones | `three_axis` (`five_axis` for skewed `splayed_scarf`) |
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
