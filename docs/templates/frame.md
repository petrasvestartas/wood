# Frame {#templates_frame}

[TOC]

Section-active portal, tiered, multi-panel Vierendeel, cellular slab box-frame (`Plattenrahmen`), and Japanese post-and-beam / cantilevered *engawa* frame generator: the inputs and 20 structural presets in `src/templates/frame/frame_guide.h`, the builders `Frame` and `Frames` in `src/templates/frame/frame.h`. Built on the `WoodSession` guide-and-model pattern, `wood_frame::FrameGuide` computes exact knee miters, crown hinges, sloped half-lap Gerber seats, shear-gradated Vierendeel chords/posts, cellular CLT box tubes, and traditional Japanese *wagoya* stepped roof trusses, *hanegi* lever eaves, *kumimono* corbel brackets, and *igeta* crossed-beam grillages, while `wood_frame::Frame` materializes non-overlapping timber elements, face contacts, and bottom-up `ModuleSequence` assemblies.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="#frame_example_1">
    <img src="templates_frame_1_portal_frames_three_hinged_gable.webp" alt="Portal, Gable and Articulated T-Frames">
    <span class="wood-card-title">1 Portal &amp; Gable Frames</span>
  </a>
  <a class="wood-card" href="#frame_example_2">
    <img src="templates_frame_2_tiered_frames_tiered_clerestory_hall.webp" alt="Multi-Storey Coupled and Tiered Frames">
    <span class="wood-card-title">2 Coupled &amp; Tiered Frames</span>
  </a>
  <a class="wood-card" href="#frame_example_3">
    <img src="templates_frame_3_vierendeel_frames_concentric_vierendeel_grid.webp" alt="Shear-Gradated and Concentric Vierendeel Frames">
    <span class="wood-card-title">3 Vierendeel Frames</span>
  </a>
  <a class="wood-card" href="#frame_example_4">
    <img src="templates_frame_4_box_frames_crosswise_stacked_boxes.webp" alt="Cellular Slab Box Frames">
    <span class="wood-card-title">4 Slab Box Frames</span>
  </a>
  <a class="wood-card" href="#frame_example_5">
    <img src="templates_frame_5_japanese_frames_wagoya_roof_frame.webp" alt="Japanese Timber Frame Archetypes">
    <span class="wood-card-title">5 Japanese Timber Frames</span>
  </a>
  <a class="wood-card" href="#frame_example_6">
    <img src="templates_frame_6_engawa_variations_mitesaki_cruciform_kumimono.webp" alt="Parametric Engawa Timber Frame Variations">
    <span class="wood-card-title">6 Engawa Variations</span>
  </a>
  <a class="wood-card" href="#frame_assembly_sequence">
    <img src="assembly_templates_frame_1_portal_frames_two_hinged_portal.gif" alt="Assembly Sequence">
    <span class="wood-card-title">Assembly Sequence</span>
  </a>
</div>

---

## Code Structure {#frame_architecture}

```mermaid
flowchart LR
  Design["Typed Preset (TwoHingedPortal / WagoyaRoofFrame / KumimonoBracketFrame / IgetaCrossedFrame / ...)"] --> Guide["FrameGuide (WoodSession: axes, miters, half-laps, masu blocks, box plates)"]
  Guide --> Frame["Frame (WoodSession: Supports, Columns, Masu Blocks, Beams, Levers, Rafters, Slabs + Contacts)"]
  Guide --> Row["Frames (Side-by-Side Row Session)"]
```

1. **`FrameGuide`** (`src/templates/frame/frame_guide.h`) computes all geometric construction tables from typed parameter structs:
   - **Exact portal &amp; gable knee miters**: intersects the tapered leg's inner cheek line with the flat or pitched rafter's haunched soffit line so both `EdgeVariableElement` solids share one coplanar diagonal miter quad (`0.000 mm³` clash) whose normal points upward-inward (`+Z > 0`), allowing every rafter to lower straight down like a keystone.
   - **Articulated T-frame &amp; three-hinged joints**: builds vertical ridge/corridor crown hinges (`Dreigelenkrahmen`) and sloped complementary half-lap seats (`InteractionFeatureSolid`) where outer L-frame rafters bear on double-cantilever `T-Rahmen` crossheads.
   - **Multi-panel Vierendeel &amp; cellular box-frame (`Plattenrahmen`) tables**: generates continuous chords (`chord_bottom`, `chord_top`), shear-gradated vertical posts (`post`), biaxial `#`-grid intersections, and tubular `FacePlanarElement` box cells (`slab_bottom`, perforated `wall` piers, skylit `slab_top`).
   - **Japanese *wagoya*, *hanegi*, *kumimono* &amp; *igeta* joinery tables**: generates roof-beveled *nokigeta* / *moya* purlins and pentagonal *munagi* ridgepoles under plumb-mitered *taruki* rafters (`WagoyaRoofFrame`), fulcrum *hanegi-makura* and upper *hanegi-osae* counterweight girders for tapered lever beams (`HanegiLeverFrame`), flared *daito* / *makito* `BlockSpec` cushions under boat-chamfered *sashi-hijiki* arms (`KumimonoBracketFrame`), and continuous-ratio *ai-kaki* / *watari-ago* crossed-beam housings (`IgetaCrossedFrame`).
2. **`Frame` &amp; `Frames`** (`src/templates/frame/frame.h`) populate `NodeSupportElement`, `NodeBlockElement`, `EdgeStraightElement`, `EdgeVariableElement`, and `FacePlanarElement` solids, compute exact `InteractionContactFace` graphs, and record stage-ordered `AssemblyModule` sequences verified by `ModuleSequence`.

---

## Engel Section-Active Frame Taxonomy and Element Library {#frame_engel_taxonomy}

While @ref templates_grid covers planar beam layouts (§3.1), grillages (§3.3), and slab plates (§3.4), **`wood_frame`** realizes the spatial **frame-action systems** of Heino Engel (*Structure Systems / Tragsysteme*, Chapter 3, §§3.2 &amp; 3.4), where columns and horizontal beams or slabs act monolithically through moment-resisting knees to reduce midspan positive moments and resist lateral drift without diagonal bracing:

| Engel Frame Family | Structural Mechanics | Wood Elements &amp; Joinery Realization |
|---|---|---|
| **Two- &amp; Three-Hinged Portal Halls** (Engel §3.2, pp. 187–190) | Pinned bases (`M = 0`) eliminate foundation bending; bending moment peaks at the rigid knee (`M_k`) and drops toward base pins and optional crown hinge (`Dreigelenk`). | `NodeSupportElement` base pins, 2-station tapered `EdgeVariableElement` legs, exact coplanar knee miter `cuts`, haunched/pitched `EdgeVariableElement` rafters, and `EdgeStraightElement` roof purlins. |
| **Cantilevered, Doubled-Column &amp; Articulated T-Frames** (Engel §3.2, pp. 174, 188, 191) | Balanced overhangs and interior T-cantilevers shift inflection points inward, allowing shorter suspended/L-frame spans connected at zero-moment pins. | Symmetric double-cantilever `EdgeVariableElement` crossheads on centered tapered columns, paired with sloped half-lap `InteractionFeatureSolid` corbel seats (`ArticulatedTFrame`, `DoubledColumnCantilever`). |
| **Coupled Multi-Storey &amp; Tiered Clerestory Frames** (Engel §3.2, pp. 188, 192–193) | Coupled frames share horizontal thrust across corridor pins; tiered frames seat an upper two-hinged hall directly on the inward or outward cantilevers of lower frames. | Multi-stage `FrameGuide` assemblies (`CoupledTwoHinged`, `CoupledThreeHinged`, `TieredClerestoryHall`, `TieredOutwardHall`) with flush between-bent floor ties (`purlin`). |
| **Multi-Panel Vierendeel Frames** (Engel §3.2, pp. 194–199) | Quadrangular truss without diagonals: chords carry global axial couple + local panel shear bending; transverse shear peaks near supports and vanishes at midspan. | Continuous `EdgeStraightElement` chords + **column-width gradated posts** (`ColumnGradatedVierendeel`), **bay-width gradated posts** (`BayGradatedVierendeel`), open `#` biaxial grids (`ConcentricVierendeelGrid`), and crosswise stacks (`CrosswiseStackedVierendeel`). |
| **Cellular Slab Box Frames (`Plattenrahmen`)** (Engel §3.4, p. 209) | Extending uniaxial portal frame action into 3D planar plates: floor, ceiling, and side walls form rigid hollow rectangular tubes capable of dramatic two-way cantilevers. | `FacePlanarElement` bottom slabs, perforated side-wall shear piers, and skylit top slabs (`holes_bottom` / `holes_top`) arranged as open portals, pilotis grids, and crosswise-stacked tubes. |

---

## Japanese Timber Frame Lexicon and Cantilever Mechanics {#frame_japanese_taxonomy}

Complementing Heino Engel's *Tragsysteme* (1967) with his earlier structural-carpentry monograph *The Japanese House: A Tradition for Contemporary Architecture* (1964), Klaus Zwerger (*Wood and Wood Joints*, 1997), Sascha Bauer &amp; Daniel Pauli (*The Joinery Compendium*, 2024), and the *Engawa Tyrol* parametric framework (Jesús Medina &amp; Hannes Mayer, cAT University of Innsbruck), **`wood_frame`** models four indigenous Japanese timber systems built from seven recurring carpentry elements—*hashira* (柱, column), *keta* (桁, longitudinal girder), *taruki* (垂木, rafter), *hanegi* (桔木, lever beam), *wagoya* (和小屋, stepped roof frame), *kumimono* (組物 / 斗組, bracket complex), and *igeta* (井桁, crossed beams):

| Japanese Frame System | Structural &amp; Tectonic Principle | Wood Elements &amp; Joinery Realization |
|---|---|---|
| **Wagoya Roof Frame (`和小屋`)** (Engel 1964; Zwerger 1997) | Unbraced post-and-beam attic hierarchy (*hari* tie beams + *koyazuka* purlin struts) transfers roof gravity loads vertically independent of interior room partitions while projecting deep *engawa* eaves. | `EdgeStraightElement` *hashira* posts, stepped *hari* / *naka-bari* beams, *koyazuka* / *munazuka* struts, slope-beveled *nokigeta* and *moya* purlins, pentagonal *munagi* ridgepole, and plumb-mitered *taruki* rafters (`WagoyaRoofFrame`). |
| **Hanegi Lever-Beam Eaves (`桔木`)** (Kataoka et al., WCTE 2000; Engel 1964) | Seesaw lever mechanism (*teko*): heavy tapered beams pivot over outer *keta* fulcrum girders (*hanegi-makura*) while inner tails balance across the spine or beneath an upper *hanegi-osae* counterweight girder to lift deep unbraced eaves. | Spine `EdgeStraightElement` *hashira* columns, flat or slope-beveled *keta* fulcrum girders, multi-station tapered `EdgeVariableElement` *hanegi* levers, optional upper *hanegi-osae* anchor beam, and roof battens (`HanegiLeverFrame`). |
| **Kumimono Bracket Complex (`組物 / 斗組`)** (Fujita et al., WCEE 2000; Kusunoki et al., AIJ 2005; Bauer &amp; Pauli 2024) | Interlocking *masu* cushions and stepped *hijiki* corbel arms (*hitotesaki*, *futatesaki*, *mitesaki*) spread column point loads outward into inverted pyramids and dissipate seismic energy through cross-grain bearing and friction. | Flared `NodeBlockElement` *daito* and *makito* blocks (`BlockSpec`), boat-chamfered `EdgeStraightElement` *hijiki* arms joined by complementary 50% *sashi-hijiki-shikuchi* cross-laps, and cruciform double *keta* eaves rings (`KumimonoBracketFrame`). |
| **Igeta Crossed-Beam Grillage (`井桁`)** (Engel 1964; Bauer &amp; Pauli 2024, pp. 646–659) | Two-way `#` well-crib lattice with four-sided cantilevers distributes bending biaxially and develops semi-rigid rotational stiffness at cogged orthogonal intersections without metal fasteners. | Grid or perimeter *hashira* posts supporting `layers >= 2` orthogonal `igeta_beam` tiers (`z_k = z_0 + k(1 - \lambda)D`), continuously parameterized from stacked bearing (`\lambda = 0`), cogged *watari-ago* (`\lambda \approx 0.32`), to flush *ai-kaki* half-laps (`\lambda = 1`, `IgetaCrossedFrame`). |

---

<!-- assembly:begin -->
## Assembly Sequence {#frame_assembly_sequence}

Stage by stage from the foundation up: steel base shoes, tapered legs and central piers, haunched and pitched rafters down their knee miters and half-lap seats, Vierendeel bottom chords, shear posts and top chords, floor and roof purlins, cellular box-frame slabs and walls, and Japanese *hashira* columns, *masu* bearing blocks, half-lapped *hijiki* arms, *keta* girders, *wagoya* struts, *hanegi* lever beams, *taruki* rafters, and *igeta* crossed beams. Every move is a `ModuleSequence` move: the module taken apart piece by piece, each piece swept as a solid against every piece still in, the moving ones drawn brown, a GIF per kind of module and one of the whole.

| assembly | | |
|---|---|---|
| **Portal, gable and articulated T-frames**, 132 elements, 128 moves | | |
| ![cantilever t frame, 45 pieces](assembly/assembly_templates_frame_1_portal_frames_cantilever_t_frame.gif) cantilever t frame, 45 pieces | ![doubled column cantilever, 28 pieces](assembly/assembly_templates_frame_1_portal_frames_doubled_column_cantilever.gif) doubled column cantilever, 28 pieces | ![three hinged gable, 32 pieces](assembly/assembly_templates_frame_1_portal_frames_three_hinged_gable.gif) three hinged gable, 32 pieces |
| ![two hinged portal, 27 pieces](assembly/assembly_templates_frame_1_portal_frames_two_hinged_portal.gif) two hinged portal, 27 pieces |  |  |
| **Coupled and tiered hinged frames**, 309 elements, 305 moves | | |
| ![coupled three hinged, 97 pieces](assembly/assembly_templates_frame_2_tiered_frames_coupled_three_hinged.gif) coupled three hinged, 97 pieces | ![coupled two hinged, 95 pieces](assembly/assembly_templates_frame_2_tiered_frames_coupled_two_hinged.gif) coupled two hinged, 95 pieces | ![tiered clerestory hall, 65 pieces](assembly/assembly_templates_frame_2_tiered_frames_tiered_clerestory_hall.gif) tiered clerestory hall, 65 pieces |
| ![tiered outward hall, 52 pieces](assembly/assembly_templates_frame_2_tiered_frames_tiered_outward_hall.gif) tiered outward hall, 52 pieces |  |  |
| **Shear-gradated and concentric Vierendeel frames**, 292 elements, 288 moves | | |
| ![bay gradated vierendeel, 44 pieces](assembly/assembly_templates_frame_3_vierendeel_frames_bay_gradated_vierendeel.gif) bay gradated vierendeel, 44 pieces | ![column gradated vierendeel, 74 pieces](assembly/assembly_templates_frame_3_vierendeel_frames_column_gradated_vierendeel.gif) column gradated vierendeel, 74 pieces | ![concentric vierendeel grid, 80 pieces](assembly/assembly_templates_frame_3_vierendeel_frames_concentric_vierendeel_grid.gif) concentric vierendeel grid, 80 pieces |
| ![crosswise stacked vierendeel, 94 pieces](assembly/assembly_templates_frame_3_vierendeel_frames_crosswise_stacked_vierendeel.gif) crosswise stacked vierendeel, 94 pieces |  |  |
| **Cellular slab box frames**, 164 elements, 160 moves | | |
| ![cantilevered multi box, 44 pieces](assembly/assembly_templates_frame_4_box_frames_cantilevered_multi_box.gif) cantilevered multi box, 44 pieces | ![closed pilotis box, 30 pieces](assembly/assembly_templates_frame_4_box_frames_closed_pilotis_box.gif) closed pilotis box, 30 pieces | ![crosswise stacked boxes, 60 pieces](assembly/assembly_templates_frame_4_box_frames_crosswise_stacked_boxes.gif) crosswise stacked boxes, 60 pieces |
| ![open box frames, 30 pieces](assembly/assembly_templates_frame_4_box_frames_open_box_frames.gif) open box frames, 30 pieces |  |  |
| **Japanese timber frames: wagoya, hanegi, kumimono and igeta**, 224 elements, 220 moves | | |
| ![hanegi lever frame, 27 pieces](assembly/assembly_templates_frame_5_japanese_frames_hanegi_lever_frame.gif) hanegi lever frame, 27 pieces | ![igeta crossed frame, 28 pieces](assembly/assembly_templates_frame_5_japanese_frames_igeta_crossed_frame.gif) igeta crossed frame, 28 pieces | ![kumimono bracket frame, 84 pieces](assembly/assembly_templates_frame_5_japanese_frames_kumimono_bracket_frame.gif) kumimono bracket frame, 84 pieces |
| ![wagoya roof frame, 85 pieces](assembly/assembly_templates_frame_5_japanese_frames_wagoya_roof_frame.gif) wagoya roof frame, 85 pieces |  |  |
| **Parametric Engawa timber frame variations**, 356 elements, 352 moves | | |
| ![engawa asymmetric wagoya, 112 pieces](assembly/assembly_templates_frame_6_engawa_variations_engawa_asymmetric_wagoya.gif) engawa asymmetric wagoya, 112 pieces | ![mitesaki cruciform kumimono, 176 pieces](assembly/assembly_templates_frame_6_engawa_variations_mitesaki_cruciform_kumimono.gif) mitesaki cruciform kumimono, 176 pieces | ![noyane pitched hanegi, 32 pieces](assembly/assembly_templates_frame_6_engawa_variations_noyane_pitched_hanegi.gif) noyane pitched hanegi, 32 pieces |
| ![watari ago layered igeta, 36 pieces](assembly/assembly_templates_frame_6_engawa_variations_watari_ago_layered_igeta.gif) watari ago layered igeta, 36 pieces |  |  |

<!-- assembly:end -->

## Examples {#frame_examples}

### 1 Hinged, Gable, Articulated T-Frame and Doubled-Column Portal Halls {#frame_example_1}

Four single-storey section-active portal halls after Engel (§3.2, pp. 174, 187–191): **(1)** a four-bent **two-hinged portal hall** (`Zweigelenkrahmen`) with `NodeSupportElement` base shoes, tapered legs, exact `45°` knee miters, and haunched rafters; **(2)** a pitched **three-hinged gable hall** (`Dreigelenk-Giebelrahmen`) tapering down to base pins and a central ridge crown hinge; **(3)** a two-bay **articulated T-frame hall** (`Gelenkrahmen mit T-Rahmen`, Engel p. 174-15) coupling outer L-frames onto the sloped half-lap corbel seats of a central double-cantilever T-frame; and **(4)** a wide-overhang hall on **doubled interior columns** carrying `7.6 m` symmetric tapered cantilevers (Engel p. 191-04).

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_1_portal_frames_two_hinged_portal.webp">
    <img src="templates_frame_1_portal_frames_two_hinged_portal.webp" alt="Two-Hinged Portal Hall">
    <span class="wood-card-title">Two-Hinged Portal</span>
  </a>
  <a class="wood-card" href="templates_frame_1_portal_frames_three_hinged_gable.webp">
    <img src="templates_frame_1_portal_frames_three_hinged_gable.webp" alt="Three-Hinged Gable Hall">
    <span class="wood-card-title">Three-Hinged Gable</span>
  </a>
  <a class="wood-card" href="templates_frame_1_portal_frames_cantilever_t_frame.webp">
    <img src="templates_frame_1_portal_frames_cantilever_t_frame.webp" alt="Articulated L and T-Frame Hall">
    <span class="wood-card-title">Articulated T-Frame</span>
  </a>
  <a class="wood-card" href="templates_frame_1_portal_frames_doubled_column_cantilever.webp">
    <img src="templates_frame_1_portal_frames_doubled_column_cantilever.webp" alt="Doubled-Column Cantilever Hall">
    <span class="wood-card-title">Doubled-Column Cantilever</span>
  </a>
</div>

\include{lineno} templates_frame_1_portal_frames.cpp

---

### 2 Multi-Storey Coupled and Tiered Hinged Frames {#frame_example_2}

Four multi-storey and stepped hall systems after Engel (§3.2, pp. 188, 192–193): **(1)** a three-storey **coupled two-hinged portal** building whose inward corridor cantilevers meet at central pins; **(2)** a three-storey stacked **three-hinged T-frame** building (`Dreigelenk-Stockwerkrahmen`); **(3)** a **tiered clerestory basilica hall** (Engel p. 193-03) where an upper two-hinged portal stands directly on the inward cantilevers of two lower side portals; and **(4)** a **tiered outward-cantilever hall** (Engel p. 193-05/06) where an upper wide portal stands on the outward cantilevers of a lower three-hinged portal.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_2_tiered_frames_coupled_two_hinged.webp">
    <img src="templates_frame_2_tiered_frames_coupled_two_hinged.webp" alt="Coupled Multi-Storey Two-Hinged Frames">
    <span class="wood-card-title">Coupled Two-Hinged</span>
  </a>
  <a class="wood-card" href="templates_frame_2_tiered_frames_coupled_three_hinged.webp">
    <img src="templates_frame_2_tiered_frames_coupled_three_hinged.webp" alt="Stacked Three-Hinged T-Frames">
    <span class="wood-card-title">Stacked Three-Hinged</span>
  </a>
  <a class="wood-card" href="templates_frame_2_tiered_frames_tiered_clerestory_hall.webp">
    <img src="templates_frame_2_tiered_frames_tiered_clerestory_hall.webp" alt="Tiered Inward-Cantilever Clerestory Hall">
    <span class="wood-card-title">Tiered Clerestory Hall</span>
  </a>
  <a class="wood-card" href="templates_frame_2_tiered_frames_tiered_outward_hall.webp">
    <img src="templates_frame_2_tiered_frames_tiered_outward_hall.webp" alt="Tiered Outward-Cantilever Hall">
    <span class="wood-card-title">Tiered Outward Hall</span>
  </a>
</div>

\include{lineno} templates_frame_2_tiered_frames.cpp

---

### 3 Shear-Gradated, Concentric and Crosswise-Stacked Vierendeel Frames {#frame_example_3}

Four open multi-panel Vierendeel systems after Engel (§3.2, pp. 194–199): **(1)** a seven-panel Vierendeel hall with **column-width shear gradation** (`560 mm` end posts down to `220 mm` midspan posts, Engel p. 195-07); **(2)** a double-cantilevered eight-panel Vierendeel bridge on central tapered piers with **bay-width shear gradation** (Engel p. 195-10); **(3)** an open biaxial **`#`-concentric Vierendeel space grid** spanning a `24 x 24 m` column-free hall on eight perimeter fin columns (Engel p. 197-01 top); and **(4)** three storeys of open six-panel Vierendeel frames **stacked crosswise** with two-way cantilevers (Engel p. 197-01 bottom).

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_3_vierendeel_frames_column_gradated_vierendeel.webp">
    <img src="templates_frame_3_vierendeel_frames_column_gradated_vierendeel.webp" alt="Column-Width Shear-Gradated Vierendeel">
    <span class="wood-card-title">Post-Gradated Vierendeel</span>
  </a>
  <a class="wood-card" href="templates_frame_3_vierendeel_frames_bay_gradated_vierendeel.webp">
    <img src="templates_frame_3_vierendeel_frames_bay_gradated_vierendeel.webp" alt="Bay-Width Shear-Gradated Vierendeel">
    <span class="wood-card-title">Bay-Gradated Vierendeel</span>
  </a>
  <a class="wood-card" href="templates_frame_3_vierendeel_frames_concentric_vierendeel_grid.webp">
    <img src="templates_frame_3_vierendeel_frames_concentric_vierendeel_grid.webp" alt="Biaxial Concentric Vierendeel Grid">
    <span class="wood-card-title">Concentric Vierendeel Grid</span>
  </a>
  <a class="wood-card" href="templates_frame_3_vierendeel_frames_crosswise_stacked_vierendeel.webp">
    <img src="templates_frame_3_vierendeel_frames_crosswise_stacked_vierendeel.webp" alt="Crosswise-Stacked Vierendeel Frames">
    <span class="wood-card-title">Crosswise Vierendeel</span>
  </a>
</div>

\include{lineno} templates_frame_3_vierendeel_frames.cpp

---

### 4 Cellular CLT Slab Box Frames (`Plattenrahmen`) {#frame_example_4}

Four spatial plate box-frame systems after Engel (§3.4, p. 209): **(1)** **open box-frame portals** (`Offene Plattenrahmen`) surmounted by a raised central cross-box; **(2)** an elevated cellular **closed box-frame grid on pilotis** (`Geschlossene Plattenrahmen`) with perforated side-wall piers and roof skylight cutouts; **(3)** **multi-storey cantilevered box frames** (`Mehrgeschoss-Plattenrahmen`); and **(4)** three upper levels of long tubular CLT box frames **stacked crosswise** (`Kreuzweise gestapelte Plattenrahmen`) over twin portal box piers.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_4_box_frames_open_box_frames.webp">
    <img src="templates_frame_4_box_frames_open_box_frames.webp" alt="Open Box-Frame Portals">
    <span class="wood-card-title">Open Box Frames</span>
  </a>
  <a class="wood-card" href="templates_frame_4_box_frames_closed_pilotis_box.webp">
    <img src="templates_frame_4_box_frames_closed_pilotis_box.webp" alt="Closed Box Frames on Pilotis">
    <span class="wood-card-title">Pilotis Box Grid</span>
  </a>
  <a class="wood-card" href="templates_frame_4_box_frames_cantilevered_multi_box.webp">
    <img src="templates_frame_4_box_frames_cantilevered_multi_box.webp" alt="Multi-Storey Cantilevered Box Frames">
    <span class="wood-card-title">Multi-Storey Box Frames</span>
  </a>
  <a class="wood-card" href="templates_frame_4_box_frames_crosswise_stacked_boxes.webp">
    <img src="templates_frame_4_box_frames_crosswise_stacked_boxes.webp" alt="Crosswise-Stacked Box Frames">
    <span class="wood-card-title">Crosswise Box Frames</span>
  </a>
</div>

\include{lineno} templates_frame_4_box_frames.cpp

---

### 5 Japanese Timber Frame Archetypes: Wagoya, Hanegi, Kumimono and Igeta {#frame_example_5}

Four traditional Japanese timber frame systems: **(1)** a two-tier **wagoya stepped roof frame** (`和小屋`) carrying slope-beveled *nokigeta* eave girders, *moya* purlins, a pentagonal *munagi* ridgepole, and closely spaced *taruki* rafters; **(2)** a balanced **hanegi lever-beam canopy** (`桔木`) projecting `3.2 m` double-cantilevered eaves across continuous longitudinal *keta* fulcrum girders; **(3)** a two-step (*futatesaki*) **kumimono bracket pavilion** (`組物`) stacking flared *daito* and *makito* bearing blocks with boat-chamfered, half-lapped *hijiki* arms beneath cruciform *keta* eaves rings; and **(4)** a coffered **igeta crossed-beam canopy** (`井桁`) with four-sided *engawa* cantilevers and flush *ai-kaki* (`50%`) half-lap housings.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_5_japanese_frames_wagoya_roof_frame.webp">
    <img src="templates_frame_5_japanese_frames_wagoya_roof_frame.webp" alt="Wagoya Stepped Roof Frame">
    <span class="wood-card-title">Wagoya Roof Frame</span>
  </a>
  <a class="wood-card" href="templates_frame_5_japanese_frames_hanegi_lever_frame.webp">
    <img src="templates_frame_5_japanese_frames_hanegi_lever_frame.webp" alt="Hanegi Lever-Beam Canopy">
    <span class="wood-card-title">Hanegi Lever Canopy</span>
  </a>
  <a class="wood-card" href="templates_frame_5_japanese_frames_kumimono_bracket_frame.webp">
    <img src="templates_frame_5_japanese_frames_kumimono_bracket_frame.webp" alt="Kumimono Bracket Pavilion">
    <span class="wood-card-title">Kumimono Bracket Set</span>
  </a>
  <a class="wood-card" href="templates_frame_5_japanese_frames_igeta_crossed_frame.webp">
    <img src="templates_frame_5_japanese_frames_igeta_crossed_frame.webp" alt="Igeta Crossed-Beam Grillage">
    <span class="wood-card-title">Igeta Crossed Grillage</span>
  </a>
</div>

\include{lineno} templates_frame_5_japanese_frames.cpp

---

### 6 Parametric Engawa Timber Frame Variations {#frame_example_6}

Four parametric variations built from the same four Japanese frame structs by varying aisle geometry, lever slope, corbel tier count, and cross-lap housing depth: **(1)** an **asymmetric *engawa* veranda wagoya** (`engawa_aisle = 2.4 m`, `tiers = 3`) extending one roof pitch over an outer veranda colonnade; **(2)** an inclined **noyane pitched hanegi** (`lever_pitch = 0.22`) anchoring slanted `4.4 m` eave levers beneath an upper *hanegi-osae* counterweight girder; **(3)** a three-step (**mitesaki**) **cruciform kumimono pavilion** (`steps = 3`) expanding four corner columns into `176`-piece stepped corbel capitals; and **(4)** a three-layer (`X–Y–X`) **watari-ago layered igeta** (`lap_ratio = 0.32`, `perimeter_columns_only = true`) spanning an open hall via partial cogged housings.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_6_engawa_variations_engawa_asymmetric_wagoya.webp">
    <img src="templates_frame_6_engawa_variations_engawa_asymmetric_wagoya.webp" alt="Asymmetric Engawa Veranda Wagoya">
    <span class="wood-card-title">Asymmetric Engawa Wagoya</span>
  </a>
  <a class="wood-card" href="templates_frame_6_engawa_variations_noyane_pitched_hanegi.webp">
    <img src="templates_frame_6_engawa_variations_noyane_pitched_hanegi.webp" alt="Noyane Pitched Hanegi Lever Eaves">
    <span class="wood-card-title">Noyane Pitched Hanegi</span>
  </a>
  <a class="wood-card" href="templates_frame_6_engawa_variations_mitesaki_cruciform_kumimono.webp">
    <img src="templates_frame_6_engawa_variations_mitesaki_cruciform_kumimono.webp" alt="Three-Step Mitesaki Cruciform Kumimono">
    <span class="wood-card-title">Mitesaki Kumimono</span>
  </a>
  <a class="wood-card" href="templates_frame_6_engawa_variations_watari_ago_layered_igeta.webp">
    <img src="templates_frame_6_engawa_variations_watari_ago_layered_igeta.webp" alt="Three-Layer Watari-Ago Igeta Canopy">
    <span class="wood-card-title">Watari-Ago Layered Igeta</span>
  </a>
</div>

\include{lineno} templates_frame_6_engawa_variations.cpp
