# CNC Fabrication (BTLx 2.2) {#fabrication}

[TOC]

## What Is BTLx & How It Works {#fab_overview}

**BTLx** (*Building Transfer Language — XML*) is the open, vendor-neutral XML standard for transferring CNC-ready timber construction data from architectural/structural CAD software to automated timber joinery machines, 5-axis panel routers, and robotic fabrication cells. Maintained by **design2machine GmbH** (jointly established by **SEMA** and **Dietrich's** as the XML/XSD successor to legacy ASCII `.btl` 10.x), `.btlx` is natively imported by virtually all timber CAD/CAM platforms and machine postprocessors — including Hundegger (`Cambium`), Weinmann, SCM (`Maestro`), Krüsi, Essetre, Cadwork, Dietrich's, SEMA, hsbcad, Compass, and Lignocam.

### How BTLx Works: Declarative Stock + Features (Not G-Code)

A `.btlx` file **never** stores machine-specific G-code (`G0`/`G1`), cutter-centerline toolpaths, zig-zag pocket rasters, spindle speeds, feed rates, or head kinematics. Instead, it describes **what geometry must be produced on each timber blank** in four declarative layers:

1. **Uncut Stock Blank (`<Part>` / `<Rawpart>`)**: Every timber member declares a positive-octant rectangular stock envelope `[0, Length] × [0, Height] × [0, Width]` in millimetres in its local coordinate frame `PartRef` (or links to a 3D scanned/freeform `<Rawpart>`), placed into 3D project coordinates via `<Transformations><Transformation><Position>`.
2. **Face-Local Reference Planes (`RS 1..6` & `<UserReferencePlane>`)**: Every contour and machining operation attaches via `ReferencePlaneID` to one of the six faces `RS 1..6` of the stock box (or to an oblique `<UserReferencePlane ID="100..">`), with local coordinates `(X_rs, Y_rs)` on the face and cutting `Depth` directed inward along `-Z_rs`.
3. **Outer Shaping & Semantic Processings (`<Outlines>`, `<Apertures>`, `<Processings>`)**: Cross-sections and continuous plate perimeters are stored as `<Outlines><Outline>` (with interior through-windows as `<Apertures><Aperture>`), while discrete carpentry cuts are stored as typed parametric or contour operations (`<JackRafterCut>`, `<Lap>`, `<Slot>`, `<Drilling>`, `<MillContour>`, `<SawContour>`, `<FreeContour>`, `<FreeSurface>`, `<Text>`).
4. **CAM Postprocessing & CSG Evaluation**:
   - **On the CNC machine**, the machine's CAM postprocessor reads each semantic tag and automatically chooses the best physical aggregate from its tool magazine (5-axis circular saw for `<JackRafterCut>`, chain/slot cutter for `<Slot>`, drill bank for `<Drilling>`, end-mill for `<Outline>` / `<MillContour>`), schedules part flips/clamping, and generates machine-specific G-code.
   - **Geometrically**, the finished 3D solid of every `<Part>` is defined by constructive solid evaluation of its stored tags:
     `Finished Solid = (Stock Box [0, L] × [0, H] × [0, W] ∩ Outlines) − (Apertures ∪ Processings)`

### Standards, Schema & External Viewers {#fab_references}

- **Specification & Reference Manual**: design2machine GmbH — [*BTL / BTLx Official Documentation & Graphical Parameter Manual*](https://www.design2machine.com/btl/index.html) (defines all processing types, angle conventions, `MachiningLimits`, and `RS 1..6` frames).
- **XML Schema (`XSD`)**: [`https://www.design2machine.com/btlx/BTLx_2_2_0.xsd`](https://www.design2machine.com/btlx/BTLx_2_2_0.xsd) (XML namespace `https://www.design2machine.com`, `Version="2.2.0"`). Every `.btlx` file exported by `wood` is validated against `BTLx_2_2_0.xsd`.
- **Browser 3D Inspector — Lignocam BTL Web Viewer**: [btlwebviewer.lignocam.com](https://btlwebviewer.lignocam.com/) — drag-and-drop any `.btlx` file from the showcase below to inspect `RS 1..6` reference sides, `<Outlines>`, `<Processings>`, and toggle between *Raw beam* (stored stock + operations) and *Cut model* (boolean machined solid).
- **Desktop Inspector — design2machine BTL-Viewer**: [github.com/design2machine/BtlViewer/releases](https://github.com/design2machine/BtlViewer/releases) — offline part-tree, parameter, reference-plane, and XSD validator.

## Top-Level `.btlx` XML Structure & C++ API {#fab_format}

A `.btlx` XML document contains four top-level geometric sections under `<Project>`:

| Stored Entity | BTLx 2.2 XML Element | Stored Data |
|---|---|---|
| **Header & Project** | `<FileHistory>`, `<Project Name GUID ProcessingQuality Recess>` | Exporter metadata, project identifier, default recess policy |
| **Raw Blanks** | `<Rawparts><Rawpart PartType Length Height Width><Transformations><Shape><PartRefs>` | Unprocessed curved/scanned blank geometry and `<PartRef>` links to finished parts |
| **Timber Parts** | `<Parts><Part SingleMemberNumber OrderNumber Designation Count Length Height Width>` | Uncut bounding stock box `[0, L] × [0, H] × [0, W]`, `<Transformations>`, `GrainDirection`, `ReferenceSide`, `<UserReferencePlanes>`, `<Outlines>`, `<Processings>`, and optional X3D `<Shape>` |
| **Sub-Assemblies** | `<Composites><Modules><Module><Transformations><PartRefs>` | Prefabrication assembly modules referencing placed `<Part>` instances by `GUID` |

```cpp
#include "wood_session.h"
#include "wood_btl.h"

// 1. Export any solved WoodSession directly to BTLx 2.2 (.btlx):
scene.btlx_dump(btlx_path("project"));

// 2. Inspect stored BTLx stock + cutting geometry, machined solids (Stock ∩ Outlines − Processings), and XSD/CSG checks:
BtlOptions opts;
opts.plate_tool_diameter = 10.0; // mm -> R = 5.1 mm female relief <Arc>s on plates (0.0 = sharp CAD corners)
opts.beam_tool_diameter  = 16.0; // mm -> R = 8.1 mm female relief <Arc>s on beams  (0.0 = sharp CAD corners)
opts.relief_margin       = 0.1;  // mm clearance margin

const WoodBtl btl(scene, opts);
for (const BtlCheck& chk : btl.checks(scene)) {
    assert(chk.ok);
}
WoodSession stored   = btl.stored_session();   // uncut <Part> stock blanks + stored BTLx cutting volumes
WoodSession machined = btl.machined_session(); // exact NURBS BReps of (Stock ∩ Outlines − Processings)
```

## Stock Box & Reference Planes (`RS 1..6` & `UserReferencePlane`) {#fab_frames}

![](btl/btl_reference_sides.png)

BTLx 2.2 uses a **three-level right-handed coordinate hierarchy** (all lengths in `mm`, angles in degrees):

1. **Project Space → `<Part>` Local Stock Frame (`PartRef`)**:
   - Every `<Part Length="L" Height="H" Width="W">` defines an uncut positive-octant rectangular stock box `[0, L] × [0, H] × [0, W]` in its local frame `PartRef`:
     - **Red `+X_part`** (`<XVector>`): runs along **`Length`** (`0 → L`; beam axis / grain direction).
     - **Green `+Y_part`** (`<YVector>`): runs along **`Height`** (`0 → H`; plate thickness on `FacePlanarElement`).
     - **Blue `+Z_part = X_part × Y_part`**: derived by the right-hand rule, running along **`Width`** (`0 → W`).
   - `<Transformations><Transformation GUID><Position>` places the part's `(0, 0, 0)` corner (`<ReferencePoint>`) and unit axes (`<XVector>`, `<YVector>`) in 3D project space.
2. **`PartRef` → Six Standard Reference Sides (`RS 1..6`, `ReferencePlaneID="1..6"`)**:
   - `<Outline>`, `<Processing>`, and `<FreeSurface>` coordinates are **never** written in project or raw `PartRef` coordinates — every operation is anchored via `ReferencePlaneID` to one of the six faces `RS 1..6` of the `[0, L] × [0, H] × [0, W]` stock box (or to a `<UserReferencePlane>`).
   - On every reference side, **outward `+Z_rs = X_rs × Y_rs` points away from the wood**, so machining **`Depth > 0` always cuts along `-Z_rs` into the timber** (interior points have `Z_rs <= 0`).
   - On the four longitudinal sides **`RS 1..4`**, `+X_rs = (1, 0, 0)` always runs along `+X_part`, and each face's origin sits at the corner that keeps `(+X_rs, +Y_rs, outward +Z_rs)` right-handed — e.g. **`RS 3` (Top, `Y_part = H`)** has its origin at **`(0, H, W)`** with `+Y_rs = (0, 0, -1)` running along `-Z_part`.
   - On the two end-grain sides **`RS 5..6`**, `+X_rs = (0, 0, 1)` runs along `+Z_part` (`Width`).
3. **Custom Oblique Planes (`<UserReferencePlane ID="100..">`)**:
   - Stored inside `<Part><UserReferencePlanes>` via `<ReferencePoint>`, `<XVector>`, `<YVector>` **expressed in `PartRef` coordinates** (`+Z_urp = X × Y` outward), and referenced by `ReferencePlaneID="100.."`.

| Plane ID | Stock Face | Origin in `PartRef` | `+X_rs` | `+Y_rs` | Outward `+Z_rs` | Stored Operations |
|---|---|---|---|---|---|---|
| `RS 1` | Bottom (`Y = 0`) | `(0, 0, 0)` | `(1, 0, 0)` | `(0, 0, 1)` | `(0, -1, 0)` | Underside `<Lap>`, pockets, `<Drilling>` |
| `RS 2` | Back (`Z = 0`) | `(0, H, 0)` | `(1, 0, 0)` | `(0, -1, 0)` | `(0, 0, -1)` | Side mortises, notches, cross `<Drilling>` |
| `RS 3` | Top (`Y = H`) | `(0, H, W)` | `(1, 0, 0)` | `(0, 0, -1)` | `(0, 1, 0)` | Plate `<Outline>` / `<Apertures>`, `<FreeSurface>`, top `<Lap>`, `<MillContour>`, `<Text>` |
| `RS 4` | Front (`Z = W`) | `(0, 0, W)` | `(1, 0, 0)` | `(0, 1, 0)` | `(0, 0, 1)` | Front housings, side `<Slot>` |
| `RS 5` | Start end (`X = 0`) | `(0, 0, 0)` | `(0, 0, 1)` | `(0, 1, 0)` | `(-1, 0, 0)` | Beam cross-section `<Outline>`, end `<Slot>`, counterbore `<Drilling>` |
| `RS 6` | End grain (`X = L`) | `(L, H, 0)` | `(0, 0, 1)` | `(0, -1, 0)` | `(1, 0, 0)` | End-grain `<Slot>`, tenon kerfs, dowels |
| `ID >= 100` | `<UserReferencePlane>` | `(x, y, z)` in `PartRef` | Unit `e_x` | Unit `e_y` | `e_x × e_y` | Oblique `<JackRafterCut>`, inclined `<MillContour>` / `<Drilling>` |

## Stored Cutting Geometry: Outlines, Apertures & Processings {#fab_processings}

Every geometric modification to a `<Part>`'s stock box is stored using one of the following standard BTLx 2.2 elements:

| BTLx 2.2 Element | Stored Geometric Parameters |
|---|---|
| `<Outlines><Outline>` | Outer part cross-section (`RS 5`) or plate perimeter (`RS 3`), with `Process="yes"` (machined from rectangular stock) or `"no"` (pre-shaped round stock), stored as `<Contour>` or `<DualContour>` |
| `<Apertures><Aperture>` | Interior through-cutout loop inside an `<Outline>`, stored as `<Contour>` or `<DualContour>` |
| `<JackRafterCut>` | Infinite planar half-space cut: `Orientation` (`start`/`end`), `StartX`, `StartY`, `StartDepth`, `Angle`, `Inclination` |
| `<Lap>` | Rectangular step/halving prism: `Orientation`, `StartX`, `StartY`, `Angle`, `Inclination`, `Slope`, `Length`, `Width`, `Depth`, `<MachiningLimits>` |
| `<Slot>` | Narrow gusset or kerf slot: `Orientation`, `StartX`, `StartY`, `StartDepth`, `Angle`, `Inclination`, `Length`, `Depth`, `Thickness`, `<MachiningLimits>` |
| `<Drilling>` | Cylindrical bore or circular counterbore: `StartX`, `StartY`, `Angle`, `Inclination`, `DepthLimited` (`yes`/`no`), `Depth`, `Diameter` |
| `<MillContour>` / `<SawContour>` / `<FreeContour>` | General pocket or kerf prism (`ToolPosition`, `Recess`), defined by `<Contour Depth DepthBounded Inclination>` or ruled `<DualContour>` (`<PrincipalContour>` + `<AssociatedContour>`) composed of `<StartPoint>`, `<Line FaceLimited>`, and 3-point `<Arc>` (`<EndPoint>`, `<PointOnArc>`) |
| `<FreeSurface>` | Exact rational NURBS boundary surface (`DegreeU`, `DegreeV`, `KnotsU`, `KnotsV`, `<ControlPoints>`) |
| `<Text>` / `<Marking>` | Member label (`StartX`, `StartY`, `Angle`, `TextHeight`, `Text`) and contact layout lines |
| `<Shape><IndexedFaceSet>` | Closed X3D target mesh in `PartRef` coordinates (`coordIndex` + `<Coordinate point="..."/>`), emitted when `emit_x3d_shape` is set or alongside `Recess="manual"` |

### Female `<Arc>` Corner Reliefs Stored in Contours

Because a `.btlx` file stores each `<Part>` independently without recording which contour mates against a sharp male tenon versus a female housing, `WoodBtl` bakes corner relief directly into the stored `<Contour>` / `<DualContour>` geometry:

- **Male tenons, fingers, dovetail tails, wedges, and keys**: stored purely with sharp `<Line>` segments (`0` relief arcs).
- **Female `<Aperture>` and `<MillContour>` housings**: every trapped concave interior corner bounded by wood on both walls stores explicit circular `<Arc>` segments (`R = 0.5 * D_tool + relief_margin`, `Recess="noPassOver"` — symmetric bisector dogbone for `β >= 82°`, or tangent-flank relief for acute dovetail/butterfly corners `β < 82°` so the angled wedging flank remains straight).
- **Blind non-prism cavities or preserved internal round posts** (such as *Chidori*): stored as roughing `<FreeContour Recess="manual">` pockets paired with the finished `<Shape>` mesh on `<Part>`.

| `BtlOptions` Field | Default | Stored Effect |
|---|---|---|
| `btlx_version` | `"2.2.0"` | Target BTLx schema version (`"2.1.0"`, `"2.2.0"`, or `"2.4.0"`) |
| `plate_tool_diameter` | `10.0` mm | Female `<Arc>` relief diameter on plates (`R = 5.1 mm`; `0` emits sharp contours) |
| `beam_tool_diameter` | `16.0` mm | Female `<Arc>` relief diameter on beams (`R = 8.1 mm`; `0` emits sharp contours) |
| `relief_margin` | `0.1` mm | Radial clearance added to `0.5 * tool_diameter` on female relief `<Arc>`s |
| `emit_markings` | `true` | Emits `<Text>` member numbering on `RS 3` |
| `emit_x3d_shape` | `false` | Attaches `<Shape><IndexedFaceSet>` to every `<Part>` |

## Stored Geometry & Machined `BRep` Showcase {#fab_showcase}

Every row below renders **strictly what the downloadable `.btlx` file stores**:

- **Left (`Stored in BTLx`)**: Parsed **directly from the downloadable `.btlx` XML file** at its assembled `<Transformation><Position>` — showing each `<Part Length Height Width>` reference stock box `[0, L] × [0, H] × [0, W]` (and `<Rawpart>` mesh where present), its **`PartRef` RGB coordinate triad** at `<ReferencePoint>` (`Red = +X / Length`, `Green = +Y / Height`, `Blue = +Z / Width`), warm-brown **`<Outlines><Outline>` & `<Apertures><Aperture>` contour curves**, steel-blue **`<FreeSurface>` NURBS `(u, v)` surface grids**, planar **`<JackRafterCut>` cut sheets**, and warm-brown **`<Drilling>`, `<Lap>`, `<Slot>`, `<MillContour>` cutting volumes**.
- **Middle (`Machined Solid`)**: `WoodBtl::machined_session()` — the boolean result (`Stock ∩ Outlines − Processings`) reconstructed directly from those stored BTLx tags as watertight analytic NURBS `BRep`s (exploded on multi-part joints so internal mating surfaces are visible, with wooden connector `<Part>`s in warm brown).

### Elements & Reference Processings

| Stored in BTLx (`Stock + Processings`) | Machined Solid (`Stock − Processings`) | Element Class, File & Stored Tags |
|---|---|---|
| ![](btl/btl_beam_cut_drill_stored.png) | ![](btl/btl_beam_cut_drill.png) | **`EdgeStraightElement` (Rectangular)** + `JointCutPlaneElement` + `JointElement::drill`<br>[btl_beam_cut_drill.btlx](btl_beam_cut_drill.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>1 `<Part>` (`120 × 120` section): compound `<JackRafterCut>` end plane and inclined through `<Drilling DepthLimited="no">`. |
| ![](btl/btl_edge_round_stored.png) | ![](btl/btl_edge_round.png) | **`EdgeStraightElement` (Round)**<br>[btl_edge_round.btlx](btl_edge_round.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>1 `<Part>` (Ø170 mm round log inside `170 × 170` reference box): 2-`<Arc>` circular `<Outline ReferencePlaneID="5" Process="yes">`, compound `<JackRafterCut>` end bevel, and 2 orthogonal cross `<Drilling>` bores. |
| ![](btl/btl_edge_profile_stored.png) | ![](btl/btl_edge_profile.png) | **`EdgeStraightElement` (Profile)**<br>[btl_edge_profile.btlx](btl_edge_profile.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>1 `<Part>` (`profile_t` `220 × 200` section): 8-`<Line>` `<Outline ReferencePlaneID="5" Process="yes"><Contour>`, angled `<JackRafterCut>` end cut, and web `<Drilling>` bore. |
| ![](btl/btl_edge_variable_stored.png) | ![](btl/btl_edge_variable.png) | **`EdgeVariableElement` (Tapered Beam)**<br>[btl_edge_variable.btlx](btl_edge_variable.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>1 `<Part>` (`160 × 260` tapering to `115 × 155`): `<Outline ReferencePlaneID="5" Process="yes"><DualContour>` (`<PrincipalContour>` + `<AssociatedContour>`), end `<JackRafterCut>`, and cross `<Drilling>`. |
| ![](btl/btl_edge_curved_stored.png) | ![](btl/btl_edge_curved.png) | **`EdgeCurvedElement` (Curved Glulam Arch)**<br>[btl_edge_curved.btlx](btl_edge_curved.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>2 `<Part>`s (`110 × 160` curved glulam ribs): `<FreeSurface>` NURBS boundary patches, crown `<JackRafterCut>` trims, blind `centred_pins` `<Drilling DepthLimited="yes">` bores, and `<Shape>`. |
| ![](btl/btl_edge_raw_stored.png) | ![](btl/btl_edge_raw.png) | **`EdgeRawElement` (Scanned Tree Fork)**<br>[btl_edge_raw.btlx](btl_edge_raw.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>`<Rawparts><Rawpart PartType="blank"><Shape><PartRefs>` linking the scanned spruce fork mesh (`raw_fork_1`) to `<Part>`, trimmed by 3 butt/stem/branch `<JackRafterCut>`s and a cross `<Drilling>`. |
| ![](btl/btl_beveled_plate_stored.png) | ![](btl/btl_beveled_plate.png) | **`FacePlanarElement` (Beveled Plate)**<br>[btl_beveled_plate.btlx](btl_beveled_plate.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>1 `<Part>` (`300 × 40 × 400`): continuous `<Outline ReferencePlaneID="3"><DualContour>` beveled outer perimeter, `<Apertures><Aperture><Contour>` window cutout with Ø10 mm `<Arc>` corner reliefs, and through `<Drilling>`. |
| ![](btl/btl_face_curved_stored.png) | ![](btl/btl_face_curved.png) | **`FaceCurvedElement` (Curved Shell / Barrel Vault)**<br>[btl_face_curved.btlx](btl_face_curved.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>2 `<Part>`s (`120 mm` thick curved vault strips): `<FreeSurface>` NURBS patches, oblique edge `<JackRafterCut>` on `<UserReferencePlane>`, blind seam `<Drilling DepthLimited="yes">` pin bores, and `<Shape>`. |
| ![](btl/btl_node_block_stored.png) | ![](btl/btl_node_block.png) | **`NodeBlockElement` (3D Timber Block)**<br>[btl_node_block.btlx](btl_node_block.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>1 `<Part>` (`300 × 200 × 300` block): `<Outline ReferencePlaneID="3" Process="yes"><DualContour>` frustum taper + oblique corner `<JackRafterCut>`, blind `<MillContour DepthBounded="yes">` seat pocket with Ø16 mm `<Arc>` reliefs, and through `<Drilling>`. |
| ![](btl/btl_column_support_stored.png) | ![](btl/btl_column_support.png) | **`NodeSupportElement` + `JointElement::support`**<br>[btl_column_support.btlx](btl_column_support.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>1 timber `<Part>` (`NodeSupportElement` steel hardware omitted): blind circular `<Drilling DepthLimited="yes">` counterbore on `RS 5` + 3 blind inclined pin `<Drilling>` bores. |
| ![](btl/btl_joint_pin_stored.png) | ![](btl/btl_joint_pin.png) | **`JointPinElement` (`headed_pins` Tee Connection)**<br>[btl_joint_pin.btlx](btl_joint_pin.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>2 `<Part>`s (`JointPinElement` steel fasteners omitted): 4 blind counterbore `<Drilling>` seats + 4 through shank `<Drilling>`s on `carrier_beam`, and 4 blind end-grain `<Drilling>`s on `tee_joist`. |
| ![](btl/btl_connector_wedge_stored.png) | ![](btl/btl_connector_wedge.png) | **`JointConnectorPartElement` (Wooden Wedge Connector)**<br>[btl_connector_wedge.btlx](btl_connector_wedge.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>3 `<Part>`s: `left_beam` and `right_beam` with tapered `<MillContour>` housings (Ø16 mm `<Arc>` reliefs) and pin `<Drilling>`s, plus `wedge_part` with `<Outline ReferencePlaneID="5" Process="yes"><Contour>` and cross `<Drilling>`. |

### Plate & Gusset Joinery

| Stored in BTLx (`Stock + Processings`) | Machined Solid (`Stock − Processings`) | File & Stored Tags |
|---|---|---|
| ![](btl/btl_plate_top_side_90_stored.png) | ![](btl/btl_plate_top_side_90.png) | **Orthogonal Plate Tenons (90°)**<br>[btl_plate_top_side_90.btlx](btl_plate_top_side_90.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>2 `<Part>`s: continuous sharp 16-`<Line>` `<Outline><Contour>` on `upright` (`0` `<Arc>`s) and `<Outline><Contour>` + 3 `<Apertures><Aperture><Contour>` mortises on `base` (`12` Ø10 mm dogbones = `24` `<Arc>`s). |
| ![](btl/btl_plate_top_side_60_stored.png) | ![](btl/btl_plate_top_side_60.png) | **Inclined Plate Tenons (60°)**<br>[btl_plate_top_side_60.btlx](btl_plate_top_side_60.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>2 `<Part>`s: single continuous 16-`<Line>` `<Outline><DualContour>` on `upright` (all 3 tenons + 60° shoulder/top bevels), and `<Outline><Contour>` + 3 ruled `<Apertures><Aperture><DualContour>` mortises (`PrincipalContour` + `AssociatedContour` with tilted Ø10 mm `<Arc>`s) on `base`. |
| ![](btl/btl_plate_inplane_butterfly_stored.png) | ![](btl/btl_plate_inplane_butterfly.png) | **In-Plane Plate Butterfly Keys**<br>[btl_plate_inplane_butterfly.btlx](btl_plate_inplane_butterfly.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>4 `<Part>`s: 2 plates with continuous `<Outline><Contour>` half-butterfly edge housings (tangent-flank Ø10 mm `<Arc>` reliefs) + 2 tight-oriented wooden double-dovetail key `<Part>`s each cut as one continuous `<Outline><Contour>`. |
| ![](btl/btl_plate_outplane_fingers_stored.png) | ![](btl/btl_plate_outplane_fingers.png) | **Out-of-Plane Plate Fingers**<br>[btl_plate_outplane_fingers.btlx](btl_plate_outplane_fingers.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>2 `<Part>`s: continuous merged `<Outline><Contour>` and `<Outline><DualContour>` finger perimeters with Ø10 mm `<Arc>` corner reliefs on both plates along the 90° folded seam. |
| ![](btl/btl_slotted_truss_node_stored.png) | ![](btl/btl_slotted_truss_node.png) | **Slotted Gusset Plate Truss Node**<br>[btl_slotted_truss_node.btlx](btl_slotted_truss_node.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>3 `<Part>`s: axial `<Slot>` kerfs and dowel `<Drilling>` bores on `chord` and `web`, plus tight-oriented `connector_gusset` plate `<Part>` with continuous `<Outline>` and matching `<Drilling>` pattern. |

### Beam Joinery Compendium

| Stored in BTLx (`Stock + Processings`) | Machined Solid (`Stock − Processings`) | File & Stored Tags |
|---|---|---|
| ![](btl/btl_half_lap_splice_stored.png) | ![](btl/btl_half_lap_splice.png) | **Half-Lap Splice**<br>[btl_half_lap_splice.btlx](btl_half_lap_splice.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>2 `<Part>`s: parametric `<Lap>` steps across full beam width on `RS 1` and `RS 3` with `<MachiningLimits>`. |
| ![](btl/btl_dovetail_half_lap_stored.png) | ![](btl/btl_dovetail_half_lap.png) | **Stopped Dovetail Half-Lap**<br>[btl_dovetail_half_lap.btlx](btl_dovetail_half_lap.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>2 `<Part>`s: `<Lap>` + symmetric `Depth="60"` `<MillContour>` shoulder cuts on the male dovetail beam, and a blind `<MillContour>` (`DepthBounded="yes"`, `Depth="60"`) with Ø16 mm tangent-flank `<Arc>` reliefs on the carrier beam. |
| ![](btl/btl_notched_oblique_thrust_stored.png) | ![](btl/btl_notched_oblique_thrust.png) | **Notched Oblique Thrust Joint**<br>[btl_notched_oblique_thrust.btlx](btl_notched_oblique_thrust.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>2 `<Part>`s: angled `<JackRafterCut>` heel/toe planes on the tight-bounded inclined strut and an open two-plane V-notch `<MillContour>` across the carrier beam. |
| ![](btl/btl_chidori_puzzle_stored.png) | ![](btl/btl_chidori_puzzle.png) | **Chidori Three-Way Interlocking Node**<br>[btl_chidori_puzzle.btlx](btl_chidori_puzzle.btlx) · [Open in BTL Web Viewer](https://btlwebviewer.lignocam.com/)<br>3 `<Part>`s: `<Lap>` + `<MillContour>` housings on the horizontal beams and `<FreeContour ReferencePlaneID="4" Recess="manual">` paired with `<Shape><IndexedFaceSet>` for the preserved cylindrical post on `chidori_puzzle_c`. |

## Element & Joinery BTLx 2.2 Mapping {#fab_mapping}

### Timber Elements

| Element Class | Stored BTLx 2.2 Tags |
|---|---|
| `EdgeStraightElement` (rectangular) | `<Part Length Height Width>` + `<JackRafterCut>` + hosted `<Processings>` |
| `EdgeStraightElement` (round) | `<Part>` + 2-`<Arc>` circular `<Outline ReferencePlaneID="5" Process="yes">` + `<Processings>` |
| `EdgeStraightElement` (profile) | `<Part>` + `<Outline ReferencePlaneID="5" Process="yes"><Contour>` |
| `EdgeVariableElement` | `<Part>` + `<Outline ReferencePlaneID="5" Process="yes"><DualContour>` |
| `EdgeCurvedElement` | `<Part>` + `<FreeSurface>` NURBS patches + hosted `<Processings>` |
| `EdgeRawElement` | `<Rawparts><Rawpart PartType="blank"><Shape><PartRefs>` + `<Part>` |
| `FacePlanarElement` | `<Part Height=thickness>` + `<Outline ReferencePlaneID="3">` (`<Contour>` / `<DualContour>`) + `<Apertures>` |
| `FaceCurvedElement` | `<Part>` + `<FreeSurface>` NURBS patches + boundary `<Processings>` |
| `NodeBlockElement` | `<Part>` + `<JackRafterCut>` / `<MillContour>` / `<FreeContour>` (+ `<Shape>` when `Recess="manual"`) |
| `NodeSupportElement` | Non-timber hardware (omitted from `<Parts>`); its `JointElement::support` emits `<Drilling>` counterbore + pin bores on the hosted column |
| `JointPinElement` | Fastener hardware (omitted from `<Parts>`); emits blind/through `<Drilling>` bores and counterbores on target `<Part>`s |
| `JointConnectorPartElement` | Separate `<Part>` per wooden wedge, spline, butterfly key, or gusset plate + housings/slots/bores on target `<Part>`s |

### Plate & Beam Joinery

| Joint Family | Representative Constructors | Stored BTLx 2.2 Geometry |
|---|---|---|
| Plate Top-to-Side (`90°`) | `top_side_three_tenons`, `top_side_tenons`, `top_side_dense_tenons`, `top_side_snap_fit` | Sharp male `<Outline><Contour>` (`0` `<Arc>`s) + female `<Aperture><Contour>` with Ø10 mm `<Arc>` reliefs |
| Plate Top-to-Side (`≠ 90°`, Annen) | `top_side_three_tenons` (`θ ≠ 90°`), `top_side_annen_tenons`, `top_side_milled_wedge` | `<Outline><DualContour>` + `<Aperture><DualContour>` / `<MillContour><DualContour>` (`PrincipalContour` + `AssociatedContour`) with tilted Ø10 mm `<Arc>`s |
| Plate Side-to-Side In-Plane | `side_side_inplane_three_fingers`, `dovetails`, `butterfly_keys`, `tooth_keys` | `<Outline><Contour>` (+ `<MillContour>` blind pockets) with Ø10 mm `<Arc>` reliefs + separate wooden key `<Part>`s (`<Outline><Contour>`) |
| Plate Side-to-Side Out-of-Plane | `side_side_outplane_fingers`, `graded_fingers`, `miter_tenon`, `annen_fingers` | `<Outline><Contour>` / `<Outline><DualContour>` (+ `<MillContour><DualContour>`) mitered finger perimeters |
| Plate Rotated, Cross & Top-to-Top | `side_side_rotated_*`, `JointVidyElement::folded_double_layer_node`, `cross_*`, `top_top_*`, `border` | `<JackRafterCut>`, `<SawContour>` / `<Outline>`, spline key `<Part>`s, and `<Drilling>` bore arrays |
| Beam Butts & Laps | `butt*`, `half_lap_splice`, `cross_half_lap` | `<JackRafterCut>` and `<Lap>` with `<MachiningLimits>` |
| Beam Gussets, Keys & Pins | `node_plate` + `slotted_plate`, `let_in_plate` + `rectangle_plate`, `butterfly_key`, `wedge`, `keyed_lierne`, `*_pins` | `<Slot>`, `<Drilling>`, dogboned `<MillContour>` housings, and connector `<Part>`s |
| 407-Design Beam Compendium (`data/joints/*.yaml`) | `JointBeamElement::from_library(...)` | All 407 records validated against `BTLx_2_2_0.xsd` (`<JackRafterCut>`, `<Lap>`, `<Slot>`, `<Drilling>`, `<MillContour>` with Ø16 mm `<Arc>` reliefs, and `<FreeContour Recess="manual">` + `<Shape>` where blind undercuts or internal posts exist) |
