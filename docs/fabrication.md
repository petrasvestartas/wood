# CNC Fabrication (BTLx 2.2) {#fabrication}

<div class="wood-article"></div>

[TOC]

## What BTLx is {#fab_overview}

**BTLx** (*Building Transfer Language, XML*) is the open file format that timber CAD programs use to send parts to timber CNC machines (Hundegger, Weinmann, SCM, Krüsi, Essetre and others). It is maintained by [design2machine](https://www.design2machine.com/btlx/index.html), founded by SEMA and Dietrich's, and is the XML successor of the older text format BTL.

A `.btlx` file does **not** contain tool paths or G-code. It describes, for every timber part:

1. **the blank** — a rectangular box `Length × Height × Width` (`<Part>`), or a scanned blank (`<Rawpart>`);
2. **where the box sits** in the project (`<Transformation>`);
3. **what to cut on it** — named features such as a plane cut, a hole, a lap or a pocket (`<Processings>`), and the outer shape of shaped parts and plates (`<Outlines>`).

The machine's own software (its CAM) reads those features, chooses saw, drill, slot cutter or mill, decides how to clamp and turn the part, and writes the G-code. The finished part is always

```text
finished part = (box ∩ outlines) − (apertures ∪ processings)
```

```mermaid
flowchart LR
    A["wood: WoodSession"] --> B["WoodBtl: stock boxes + features"]
    B --> C[".btlx file"]
    C --> D["machine CAM: picks tools, clamping, G-code"]
    D --> E["cut timber"]
```

A complete file has this shape; everything below explains one piece of it.

```xml
<BTLx xmlns="https://www.design2machine.com" Version="2.2.0">
  <FileHistory> ... </FileHistory>
  <Project Name="project">
    <Rawparts> ... </Rawparts>                        <!-- optional: scanned or curved blanks -->
    <Parts>
      <Part Designation="beam" Length="570" Height="120" Width="120">
        <Transformations> ... </Transformations>      <!-- 1. where the box sits -->
        <UserReferencePlanes> ... </UserReferencePlanes> <!-- 3. extra faces, ID 100 and up -->
        <Outlines> ... </Outlines>                    <!-- 4. the outer shape -->
        <Processings> ... </Processings>              <!-- 5. the features to cut -->
        <Shape> ... </Shape>                          <!-- optional: the finished part as a mesh -->
      </Part>
    </Parts>
  </Project>
</BTLx>
```

## Original documentation {#fab_references}

Everything on this page follows the official design2machine manual for BTLx 2.2. The page numbers link straight into the PDF.

| Document | What it covers | Link |
|---|---|---|
| **BTLx manual 2.2** (PDF, 112 pages) | Part frame, reference sides, every processing with drawings and parameter tables | [BTLx_2_2_0.pdf](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf) |
| Part frame and reference sides | `Length / Height / Width`, `ReferencePoint`, `XVector`, `YVector`, RS 1 to 6, reference edges | [manual p. 5](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=5) |
| User reference planes | Planes ID 100 and up, given in the part frame | [manual p. 6](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=6) |
| Raw parts | A blank that holds one or more parts | [manual p. 7](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=7) |
| List of processings | Every processing type with its page number | [manual p. 9](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=9) |
| XML schema | The rules every file must follow; every file `wood` writes is checked against it | [BTLx_2_2_0.xsd](https://www.design2machine.com/btlx/BTLx_2_2_0.xsd) |
| Schema reference (HTML) | Every element and attribute of the schema | [BTLx_2_2_0.html](https://www.design2machine.com/btlx/documentation22/BTLx_2_2_0.html) |
| Example files | Small `.btlx` files for laps, tenons, step joints, contours | [design2machine examples](https://www.design2machine.com/example-btlx/index.html) |
| Lignocam BTL Web Viewer | Drop a `.btlx` into the browser; switch *Raw beam* / *Cut model* | [btlwebviewer.lignocam.com](https://btlwebviewer.lignocam.com/) |
| design2machine BTL-Viewer | Desktop viewer and checker (Windows) | [GitHub releases](https://github.com/design2machine/BtlViewer/releases) |

## 1. The part: a box with its own frame {#fab_part}

![](btl/btl_explain_part.png)

Every part starts as a box. The box has its **own coordinate frame**, the *part frame*, and in that frame the box always fills `[0, Length] × [0, Height] × [0, Width]`:

- **X** (red) runs along **Length** — for a beam this is the beam axis and the grain.
- **Y** (green) runs along **Height**. For a plate, Height is the **thickness**.
- **Z** (blue) runs along **Width** and is not stored: it is always `Z = X × Y` (right-handed).

The `<Transformation>` puts this box into the project. It stores three things, all in project coordinates: the `<ReferencePoint>`, which is the box corner `(0, 0, 0)`, and the two unit vectors `<XVector>` and `<YVector>`. That is all — the box is never rotated or scaled in any other way.

```xml
<Part Designation="beam" Length="570.1176" Height="120" Width="120">
  <Transformations>
    <Transformation GUID="{F8AD37B2-...}">
      <Position>
        <ReferencePoint X="0" Y="60" Z="-60"/>   <!-- corner (0, 0, 0) of the box, in the project -->
        <XVector X="1" Y="0" Z="0"/>             <!-- part X (Length) points along project +X -->
        <YVector X="0" Y="0" Z="1"/>             <!-- part Y (Height) points along project +Z (up) -->
      </Position>                                <!-- so part Z (Width) = X × Y = project -Y -->
    </Transformation>
  </Transformations>
  ...
</Part>
```

> [!NOTE]
> The part frame is **not** the project frame. In `wood` the project is Z-up, but inside a `<Part>` the "up" of a lying beam is **Y** (Height). Every number inside `<Outlines>` and `<Processings>` is measured in the part, never in the project.

## 2. The six reference sides {#fab_frames}

![](btl/btl_explain_sides.png)

No feature is written in the part frame directly. Every outline and processing names **one face of the box** with `ReferencePlaneID="1"` … `"6"`, and all its numbers are measured **on that face**. Each face, a *reference side* (RS), has its own small frame:

- the **origin** is one corner of the face;
- **+X** and **+Y** lie on the face;
- **+Z** points **out of the wood**, so every `Depth` goes **into** the wood along **−Z**;
- the edge from the origin along +X is the face's **reference edge** (RE). `StartX` is measured along it, `StartY` across the face along +Y.

The easiest way to read a face: **stand outside the part and look at the face**. Then the origin is at the bottom left, X goes to the right, Y goes up, and Z points at you — exactly like a 2D drawing of that face (the small inset in each picture above).

| Side | Face | Origin in the part frame | +X | +Y | +Z (out of the wood) |
|---|---|---|---|---|---|
| RS 1 | bottom, `y = 0` | `(0, 0, 0)` | `+X` (Length) | `+Z` | `−Y` |
| RS 2 | back, `z = 0` | `(0, H, 0)` | `+X` (Length) | `−Y` | `−Z` |
| RS 3 | top, `y = H` | `(0, H, W)` | `+X` (Length) | `−Z` | `+Y` |
| RS 4 | front, `z = W` | `(0, 0, W)` | `+X` (Length) | `+Y` | `+Z` |
| RS 5 | start end, `x = 0` | `(0, 0, 0)` | `+Z` (Width) | `+Y` | `−X` |
| RS 6 | far end, `x = L` | `(L, H, 0)` | `+Z` (Width) | `−Y` | `+X` |

Three things to remember:

1. **RS 1 to 4 wrap around the beam**, and on all four X runs along the Length, so `StartX` is always "how far along the beam". RS 1 is opposite RS 3, RS 2 is opposite RS 4.
2. **RS 5 and RS 6 are the two end-grain faces.** Their X runs across the Width.
3. The origin is always the corner that makes `(X, Y, out)` right-handed. That is why on the top face RS 3 the origin is at the **front** top corner `(0, H, W)` and +Y runs towards the **back**.

```xml
<!-- a hole entered from the top face: all numbers are measured on RS 3 -->
<Drilling ReferencePlaneID="3">
  <StartX>235</StartX>          <!-- 235 mm along the reference edge RE 3 (front top edge) -->
  <StartY>35</StartY>           <!-- 35 mm across the top, from the front edge towards the back -->
  <Angle>146.3099</Angle>
  <Inclination>58.9973</Inclination>
  <DepthLimited>no</DepthLimited>
  <Depth>120</Depth>
  <Diameter>28</Diameter>
</Drilling>
```

See the [manual, page 5](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=5), for the official drawing of the same six frames.

## 3. User reference planes: a seventh face anywhere {#fab_urp}

![](btl/btl_face_curved_stored.png)

When a cut sits on no face of the box — a mitre across a curved shell strip, a hole that starts inside the part — the part declares an extra face, a **user reference plane**, with `ID="100"` and up. It is stored like a `<Position>`, but **in the part frame**: an origin and two unit vectors, with `+Z = X × Y` out of the wood. A processing then names it exactly like RS 1 to 6.

```xml
<UserReferencePlanes>
  <UserReferencePlane ID="100">
    <Position>
      <ReferencePoint X="0" Y="55" Z="400"/>   <!-- in the part frame, not the project -->
      <XVector X="0" Y="0.963" Z="0.2696"/>
      <YVector X="0" Y="-0.2696" Z="0.963"/>
    </Position>
  </UserReferencePlane>
</UserReferencePlanes>
...
<JackRafterCut ReferencePlaneID="100">        <!-- a square cut on plane 100 -->
  <Orientation>start</Orientation>
  <StartX>0</StartX> <StartY>0</StartY> <StartDepth>0</StartDepth>
  <Angle>90</Angle> <Inclination>90</Inclination>
</JackRafterCut>
```

See the [manual, page 6](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=6).

## 4. The types of geometry in a part {#fab_types}

A part's shape can be described in four ways. Knowing which one is used tells you how the machine will cut it.

```mermaid
flowchart TD
    P["Part: box Length × Height × Width"] --> O["Outlines: the outer shape"]
    P --> R["Processings: features cut into the box"]
    P --> U["UserReferencePlanes: extra faces"]
    P --> S["Shape: finished mesh, optional"]
    O --> O1["Outline: one closed contour, cut all the way through"]
    O --> O2["Aperture: a closed hole inside an outline"]
    R --> R1["parametric: JackRafterCut, Drilling, Lap, Slot, Text ..."]
    R --> R2["contour: MillContour, SawContour, FreeContour"]
    R --> R3["surface: FreeSurface"]
```

| Type | What it means | Typical use in `wood` | Manual |
|---|---|---|---|
| `<Outline>` | The whole outside of the part, one closed contour on one face, cut through. `Process="yes"`: cut it from the box. `"no"`: the blank already has this shape. | Plate perimeters with their tenons and fingers (RS 3), round logs and profiles (RS 5) | [p. 104](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=104) |
| `<Aperture>` | A closed hole inside an outline, also cut through | Mortises and windows in plates | [p. 104](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=104) |
| Parametric processing | A named feature with a few numbers; the machine knows the best tool | Plane cuts, holes, laps, slots, labels | [p. 9](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=9) |
| Contour processing | Any closed or open contour milled or sawn to a depth | Pockets and housings in beams | [p. 104](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=104) |
| `<FreeSurface>` | A NURBS surface the machine mills down to | Curved glulam and curved shells | [p. 107](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=107) |

### Contours: Line, Arc, Contour and DualContour

![](btl/btl_explain_contours.png)

Outlines, apertures and contour processings are all made of the same pieces, written in the reference side's frame:

- `<StartPoint>` — where the contour begins.
- `<Line>` with an `<EndPoint>` — a straight segment.
- `<Arc>` with an `<EndPoint>` and a `<PointOnArc>` — a circular arc through three points (start, middle, end). A full circle is **two half arcs**, as in the round log below.
- `<Contour>` — one contour on the face (`Z = 0`), cut square to the face.
- `<DualContour>` — two contours with the same number of segments: `<PrincipalContour>` on the face and `<AssociatedContour>` deeper in the part. The machine cuts the ruled surface between them, which gives **bevelled** edges (a 60° plate joint, a tapered beam).

For a plate (RS 3) the face is the top of the plate, so `Z = 0` is the top and `Z = −Height` the bottom. A plate is cut **in one continuous pass** along its outline: tenons and fingers are just part of the outline, not separate cuts.

```xml
<!-- a round log: a circle on the end face RS 5, made of two half arcs -->
<Outline ReferencePlaneID="5" Process="yes">
  <Contour>
    <StartPoint X="170" Y="85" Z="0"/>
    <Arc><EndPoint X="0" Y="85" Z="0"/>   <PointOnArc X="85" Y="170" Z="0"/></Arc>
    <Arc><EndPoint X="170" Y="85" Z="0"/> <PointOnArc X="85" Y="0" Z="0"/></Arc>
  </Contour>
</Outline>
```

```xml
<!-- a bevelled plate edge: the face contour and the contour one thickness lower -->
<Outline ReferencePlaneID="3" Process="yes">
  <DualContour>
    <PrincipalContour>
      <StartPoint X="66.188" Y="214.2857" Z="0"/>
      <Line><EndPoint X="20" Y="214.2857" Z="0"/></Line>
      ...
    </PrincipalContour>
    <AssociatedContour>
      <StartPoint X="46.188" Y="214.2857" Z="-34.641"/>   <!-- 20 mm further at the bottom: a 60° bevel -->
      <Line><EndPoint X="0" Y="214.2857" Z="-34.641"/></Line>
      ...
    </AssociatedContour>
  </DualContour>
</Outline>
```

## 5. Processings and their parameters {#fab_processings}

Every processing names its face (`ReferencePlaneID`), a start point on it (`StartX`, `StartY`, sometimes `StartDepth`), and then its own numbers. Angles are in degrees, lengths in millimetres.

### Plane cut and drilling

![](btl/btl_explain_cut_drill.png)

**`<JackRafterCut>`** cuts the part with one infinite plane ([manual p. 10–11](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=10)).

| Parameter | Meaning | Range |
|---|---|---|
| `Orientation` | Which end is cut away: `start` removes the part towards `x = 0`, `end` removes the part towards `x = L` | `start`, `end` |
| `StartX`, `StartY`, `StartDepth` | The point where the plane crosses the reference edge (usually `StartY = StartDepth = 0`) | mm |
| `Angle` | On the face: the angle between the reference edge and the cut line, measured in the wood that stays | 0.1 … 179.9, **90 = square** |
| `Inclination` | Through the part: the angle between the face and the cut plane, measured in the wood that stays | 0.1 … 179.9, **90 = plumb** |

**`<Drilling>`** is a cylinder ([manual p. 48–49](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=48)).

| Parameter | Meaning | Range |
|---|---|---|
| `StartX`, `StartY` | Where the hole enters the face | mm |
| `Angle` | Direction of the hole seen from above the face, measured from **−X** (back along the reference edge) turning towards **+Y** | 0 … 360 |
| `Inclination` | Angle between the face and the hole axis; 90 is square to the face | 0.1 … 179.9 |
| `DepthLimited` | `yes`: a blind hole; `no`: through the part | |
| `Depth` | How deep the hole goes, measured **square to the face**, not along a tilted axis | mm |
| `Diameter` | Hole diameter | mm |

```xml
<!-- a counterbore and its through shank on the same axis: two Drillings, both on RS 4 -->
<Drilling ReferencePlaneID="4">
  <StartX>224</StartX> <StartY>34</StartY> <Angle>0</Angle> <Inclination>90</Inclination>
  <DepthLimited>yes</DepthLimited> <Depth>24</Depth> <Diameter>32</Diameter>
</Drilling>
<Drilling ReferencePlaneID="4">
  <StartX>224</StartX> <StartY>34</StartY> <Angle>0</Angle> <Inclination>90</Inclination>
  <DepthLimited>no</DepthLimited> <Depth>120</Depth> <Diameter>14</Diameter>
</Drilling>
```

### Lap and slot

![](btl/btl_explain_lap_slot.png)

**`<Lap>`** removes a rectangular step `Length × Width × Depth` ([manual p. 31–34](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=31)). Its `<MachiningLimits>` lists which of the step's six sides are wood (`FaceLimited…="yes"`) and which are open air. **`<Slot>`** is a thin kerf of `Length × Depth × Thickness` for a steel or timber gusset plate ([manual p. 20–23](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=20)).

```xml
<Lap ReferencePlaneID="1">
  <Orientation>start</Orientation>
  <StartX>0</StartX> <StartY>0</StartY>
  <Angle>90</Angle> <Inclination>90</Inclination> <Slope>0</Slope>
  <Length>120</Length> <Width>120</Width> <Depth>60</Depth>   <!-- half the height, full width -->
  <MachiningLimits FaceLimitedStart="no" FaceLimitedEnd="yes" FaceLimitedFront="no"
                   FaceLimitedBack="no" FaceLimitedTop="no" FaceLimitedBottom="yes"/>
</Lap>
```

```xml
<Slot ReferencePlaneID="2">
  <Orientation>start</Orientation>
  <StartX>270</StartX> <StartY>80</StartY> <StartDepth>0</StartDepth>
  <Angle>0</Angle> <Inclination>90</Inclination>
  <Length>360</Length> <Depth>160</Depth> <Thickness>14</Thickness>
  <AngleRefPoint>90</AngleRefPoint> <AngleOppPoint>90</AngleOppPoint>
</Slot>
```

### Pockets: MillContour and FreeContour

A pocket of any shape is a `<Contour>` milled to `Depth` (`DepthBounded="yes"` for a blind pocket). A round tool cannot make a sharp inside corner, so `wood` writes the corner as an `<Arc>` of the tool radius (see [corner reliefs](#fab_reliefs)). When no standard feature can describe a cavity, `wood` writes a roughing `<FreeContour Recess="manual">` and adds the finished part as a `<Shape>` mesh.

```xml
<MillContour ReferencePlaneID="3" ToolPosition="left">
  <Contour DepthBounded="yes" Depth="60" Inclination="0">
    <StartPoint X="65" Y="163.5454" Z="0"/>
    <Line Recess="noPassOver"><EndPoint X="65" Y="76.4546" Z="0"/></Line>
    <Arc Recess="noPassOver">                                  <!-- relief for a Ø16 tool -->
      <EndPoint X="64.9434" Y="64.9434" Z="0"/> <PointOnArc X="62.5711" Y="70.7108" Z="0"/>
    </Arc>
    ...
  </Contour>
</MillContour>
```

### Free surfaces and raw parts

![](btl/btl_explain_surface_raw.png)

**`<FreeSurface>`** is a NURBS patch written on RS 3 ([manual p. 107](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=107)): `DegreeU`, `DegreeV`, `CountU × CountV` control points (listed row by row, `u` inside `v`), and the two knot vectors. Points below the face have `Z < 0`. A curved glulam beam is its straight box plus the free surfaces that bound it.

**`<Rawpart>`** is a blank that is not a box — for example a scanned tree fork. It stores its own `<Shape>` mesh and refers to the `<Part>` that is cut from it with a `<PartRef>` ([manual p. 7](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=7)).

```xml
<FreeSurface ReferencePlaneID="3">
  <Surface DegreeU="3" DegreeV="1" CountU="34" CountV="2">
    <ControlPoints>
      <ControlPoint X="0"       Y="0" Z="-83.7672" W="1"/>
      <ControlPoint X="40.5505" Y="0" Z="-69.7387" W="1"/>
      ...
    </ControlPoints>
    <KnotsU> ... </KnotsU> <KnotsV> ... </KnotsV>
  </Surface>
</FreeSurface>
```

### Which processings wood writes

| Processing | Written by `wood` for | Manual |
|---|---|---|
| `JackRafterCut` | End cuts, mitres, any plane trim | [p. 10](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=10) |
| `Slot` | Gusset kerfs | [p. 20](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=20) |
| `Lap` | Half laps, steps | [p. 31](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=31) |
| `Drilling` | Pins, dowels, bolts, counterbores | [p. 48](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=48) |
| `Text` | Part numbers on RS 3 | [p. 68](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=68) |
| `MillContour`, `SawContour`, `FreeContour` | Pockets, housings, dovetails | [p. 104](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=104) |
| `FreeSurface` | Curved members | [p. 107](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=107) |
| `Outline`, `Aperture` | Plates, profiles, round logs, windows | [p. 104](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=104) |

The manual defines many more (tenon, mortise, birdsmouth, step joint, dovetail …, [list on p. 9](https://www.design2machine.com/btlx/BTLx_2_2_0.pdf#page=9)); `wood` describes those joints with the general types above, which every machine accepts.

## 6. Corner reliefs {#fab_reliefs}

A rotating tool always leaves a radius in an inside corner. A `.btlx` file does not say which part is the male and which the female of a joint, so `wood` bakes the relief into the stored contours:

- **male** tenons, fingers, dovetail tails, wedges and keys keep **sharp** corners (only `<Line>`s);
- **female** apertures and pockets get an `<Arc>` of radius `tool diameter / 2 + margin` in every inside corner, so the male part fits.

```cpp
BtlOptions opts;
opts.plate_tool_diameter = 10.0; // R = 5.1 relief arcs in plate housings, 0 = sharp corners
opts.beam_tool_diameter  = 16.0; // R = 8.1 relief arcs in beam housings, 0 = sharp corners
opts.relief_margin       = 0.1;  // added to half the tool diameter
opts.emit_markings       = true; // <Text> part numbers on RS 3
opts.emit_x3d_shape      = false;// <Shape> mesh on every part
```

## 7. Writing a file from C++ {#fab_format}

```cpp
#include "wood_session.h"
#include "wood_btl.h"

scene.btlx_dump(btlx_path("project"));          // write project.btlx

const WoodBtl btl(scene, BtlOptions{});
for (const BtlCheck& chk : btl.checks(scene))   // schema and solid checks
    assert(chk.ok);
WoodSession stored   = btl.stored_session();    // boxes + features, exactly as in the file
WoodSession machined = btl.machined_session();  // (box ∩ outlines) − (apertures ∪ processings)
```

## 8. Showcase {#fab_showcase}

Each row: on the left, the `.btlx` file drawn as it is stored (the part box in grey, the part frame as red X / green Y / blue Z at the `ReferencePoint`, outlines and cuts in brown, free surfaces in blue); in the middle, the solid the machine cuts from it. Download a file and drop it into the [Lignocam BTL Web Viewer](https://btlwebviewer.lignocam.com/) to check it yourself.

### Elements

| Stored in the file | Machined | File and stored features |
|---|---|---|
| ![](btl/btl_beam_cut_drill_stored.png) | ![](btl/btl_beam_cut_drill.png) | **Beam with plane cut and hole**<br>[btl_beam_cut_drill.btlx](btl_beam_cut_drill.btlx)<br>`JackRafterCut`, `Drilling` |
| ![](btl/btl_edge_round_stored.png) | ![](btl/btl_edge_round.png) | **Round log**<br>[btl_edge_round.btlx](btl_edge_round.btlx)<br>`Outline` on RS 5 (2 arcs), `JackRafterCut`, `Drilling` |
| ![](btl/btl_edge_profile_stored.png) | ![](btl/btl_edge_profile.png) | **Profile**<br>[btl_edge_profile.btlx](btl_edge_profile.btlx)<br>`Outline` on RS 5 (8 lines), `JackRafterCut`, `Drilling` |
| ![](btl/btl_edge_variable_stored.png) | ![](btl/btl_edge_variable.png) | **Tapered beam**<br>[btl_edge_variable.btlx](btl_edge_variable.btlx)<br>`Outline` `DualContour` on RS 5, `JackRafterCut`, `Drilling` |
| ![](btl/btl_edge_curved_stored.png) | ![](btl/btl_edge_curved.png) | **Curved glulam**<br>[btl_edge_curved.btlx](btl_edge_curved.btlx)<br>`FreeSurface`, `JackRafterCut`, blind `Drilling`, `Shape` |
| ![](btl/btl_edge_raw_stored.png) | ![](btl/btl_edge_raw.png) | **Scanned fork**<br>[btl_edge_raw.btlx](btl_edge_raw.btlx)<br>`Rawpart` mesh, 3 `JackRafterCut`, `Drilling` |
| ![](btl/btl_beveled_plate_stored.png) | ![](btl/btl_beveled_plate.png) | **Bevelled plate**<br>[btl_beveled_plate.btlx](btl_beveled_plate.btlx)<br>`Outline` `DualContour`, `Aperture` with arcs, `Drilling` |
| ![](btl/btl_face_curved_stored.png) | ![](btl/btl_face_curved.png) | **Curved shell**<br>[btl_face_curved.btlx](btl_face_curved.btlx)<br>`FreeSurface`, `JackRafterCut` on plane 100, blind `Drilling` |
| ![](btl/btl_node_block_stored.png) | ![](btl/btl_node_block.png) | **Block**<br>[btl_node_block.btlx](btl_node_block.btlx)<br>`Outline` `DualContour`, `JackRafterCut`, `MillContour`, `Drilling` |
| ![](btl/btl_column_support_stored.png) | ![](btl/btl_column_support.png) | **Column on a support**<br>[btl_column_support.btlx](btl_column_support.btlx)<br>blind `Drilling` counterbore on RS 5, 3 pin `Drilling` |
| ![](btl/btl_joint_pin_stored.png) | ![](btl/btl_joint_pin.png) | **Headed pins**<br>[btl_joint_pin.btlx](btl_joint_pin.btlx)<br>4 counterbores + 4 shanks, 4 blind end-grain `Drilling` |
| ![](btl/btl_connector_wedge_stored.png) | ![](btl/btl_connector_wedge.png) | **Wooden wedge**<br>[btl_connector_wedge.btlx](btl_connector_wedge.btlx)<br>2 beams with `MillContour` housings, wedge `Part` with `Outline` |

### Plates

| Stored in the file | Machined | File and stored features |
|---|---|---|
| ![](btl/btl_plate_top_side_90_stored.png) | ![](btl/btl_plate_top_side_90.png) | **Tenons, 90°**<br>[btl_plate_top_side_90.btlx](btl_plate_top_side_90.btlx)<br>sharp `Outline` on the upright, 3 `Aperture` with arcs on the base |
| ![](btl/btl_plate_top_side_60_stored.png) | ![](btl/btl_plate_top_side_60.png) | **Tenons, 60°**<br>[btl_plate_top_side_60.btlx](btl_plate_top_side_60.btlx)<br>`Outline` `DualContour` on the upright, 3 tilted `Aperture` `DualContour` |
| ![](btl/btl_plate_inplane_butterfly_stored.png) | ![](btl/btl_plate_inplane_butterfly.png) | **Butterfly keys**<br>[btl_plate_inplane_butterfly.btlx](btl_plate_inplane_butterfly.btlx)<br>2 plates with housings in the `Outline`, 2 key `Part`s |
| ![](btl/btl_plate_outplane_fingers_stored.png) | ![](btl/btl_plate_outplane_fingers.png) | **Fingers, 90° fold**<br>[btl_plate_outplane_fingers.btlx](btl_plate_outplane_fingers.btlx)<br>`Outline` and `Outline` `DualContour` with arcs |
| ![](btl/btl_slotted_truss_node_stored.png) | ![](btl/btl_slotted_truss_node.png) | **Slotted gusset**<br>[btl_slotted_truss_node.btlx](btl_slotted_truss_node.btlx)<br>`Slot` + `Drilling` on chord and web, gusset `Part` |

### Beams

| Stored in the file | Machined | File and stored features |
|---|---|---|
| ![](btl/btl_half_lap_splice_stored.png) | ![](btl/btl_half_lap_splice.png) | **Half-lap splice**<br>[btl_half_lap_splice.btlx](btl_half_lap_splice.btlx)<br>`Lap` on RS 1 and RS 3 |
| ![](btl/btl_dovetail_half_lap_stored.png) | ![](btl/btl_dovetail_half_lap.png) | **Dovetail half-lap**<br>[btl_dovetail_half_lap.btlx](btl_dovetail_half_lap.btlx)<br>`Lap` + `MillContour` on the tail, blind `MillContour` on the carrier |
| ![](btl/btl_notched_oblique_thrust_stored.png) | ![](btl/btl_notched_oblique_thrust.png) | **Oblique thrust notch**<br>[btl_notched_oblique_thrust.btlx](btl_notched_oblique_thrust.btlx)<br>`JackRafterCut` on the strut, V-notch `MillContour` on the beam |
| ![](btl/btl_chidori_puzzle_stored.png) | ![](btl/btl_chidori_puzzle.png) | **Chidori**<br>[btl_chidori_puzzle.btlx](btl_chidori_puzzle.btlx)<br>`Lap` + `MillContour`, `FreeContour` manual + `Shape` on the post |

## Questions and answers {#fab_qa}

**Why does a lying beam have its "up" along Y and not Z?**
Because the part frame is fixed by BTLx: X is the Length, Y the Height, Z the Width. The `<Transformation>` turns this frame into the project, where `wood` uses Z-up. For the beam in section 1, `<YVector>` is project `(0, 0, 1)`: the part's Height points up.

**On the top face RS 3, why does +Y point to the back of the beam?**
Because +Z of every face must point out of the wood. On the top face "out" is up (`+Y` of the part), and with X along the beam the only right-handed choice for the face's Y is towards the back (`−Z` of the part). Looking down on the top face from outside, the origin is at the front left — just like reading a drawing.

**A hole on the bottom face has `Inclination = 90`. Does it go down?**
No. Every face measures depth **into the wood**, along its own −Z. On RS 1 the face's +Z points down (out of the bottom), so the hole goes **up** into the beam.

**Why are a counterbore and its shank two separate `<Drilling>`s?**
A `<Drilling>` has one diameter. A stepped hole is two holes on the same axis: a short blind one (`DepthLimited="yes"`) with the large diameter, and a through one with the small diameter.

**My plate is cut in one continuous contour. Does BTLx store it as many small cuts?**
No. A plate's whole perimeter, tenons and fingers included, is **one** `<Outline>`; mortises and windows are `<Aperture>`s. The machine follows each contour in one pass.
