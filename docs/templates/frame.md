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
    <img src="templates_frame_6_engawa_variations_zenshuyo_tsumegumi_kumimono.webp" alt="Parametric Engawa Timber Frame Variations">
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
  Design["Typed Preset (TwoHingedPortal / WagoyaRoofFrame / HanegiLeverFrame / KumimonoBracketFrame / IgetaCrossedFrame / ...)"] --> Guide["FrameGuide (WoodSession: axes, miters, half-laps, nuki mortises, soseki & masu blocks, box plates)"]
  Guide --> Frame["Frame (WoodSession: Supports, Soseki, Hashira, Nuki, Masu,Hijiki, Hanegi, Rafters, Slabs + Contacts)"]
  Guide --> Row["Frames (Side-by-Side Row Session)"]
```

1. **`FrameGuide`** (`src/templates/frame/frame_guide.h`) computes all geometric construction tables from typed parameter structs:
   - **Exact portal &amp; gable knee miters**: intersects the tapered leg's inner cheek line with the flat or pitched rafter's haunched soffit line so both `EdgeVariableElement` solids share one coplanar diagonal miter quad (`0.000 mm³` clash) whose normal points upward-inward (`+Z > 0`), allowing every rafter to lower straight down like a keystone.
   - **Articulated T-frame &amp; three-hinged joints**: builds vertical ridge/corridor crown hinges (`Dreigelenkrahmen`) and sloped complementary half-lap seats (`InteractionFeatureSolid`) where outer L-frame rafters bear on double-cantilever `T-Rahmen` crossheads.
   - **Multi-panel Vierendeel &amp; cellular box-frame (`Plattenrahmen`) tables**: generates continuous chords (`chord_bottom`, `chord_top`), shear-gradated vertical posts (`post`), biaxial `#`-grid intersections, and tubular `FacePlanarElement` box cells (`slab_bottom`, perforated `wall` piers, skylit `slab_top`).
   - **Japanese *wagoya*, *noyane hanegi*, *kumimono* &amp; *igeta* carpentry tables**: generates dressed *soseki* stone plinths (`BlockSpec`), *chigai-nuki* through-mortises with horizontal threading vectors (`MemberSpec::ways`), *kyōro-gumi* *watari-ago* eave seats and *koya-nuki* attic lattices (`WagoyaRoofFrame`), two-tier *futatsu-daruki* (*ji-daruki* + *kioi* + *hien-daruki* + *kayaoi*) eaves lifted by concealed *hanegi* levers beneath *noyane* double roofs (`HanegiLeverFrame`), *kiwari*-proportioned *kashiranuki* / *daiwa* rings and outward-stepping *Wayō* / *Zenshūyō tsume-gumi* brackets (`KumimonoBracketFrame`), and four-pronged *igeta-shikuchi* castle joints or twin-cheek *hasami-bari* lattices (`IgetaCrossedFrame`).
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

Complementing Heino Engel's *Tragsysteme* (1967) with his earlier structural-carpentry monograph *The Japanese House: A Tradition for Contemporary Architecture* (1964), Klaus Zwerger (*Wood and Wood Joints*, 1997), Sascha Bauer &amp; Daniel Pauli (*The Joinery Compendium*, 2024), JAANUS (*Japanese Architecture and Art Net Users System*), and the *Engawa Tyrol* parametric framework (Jesús Medina &amp; Hannes Mayer, cAT University of Innsbruck), **`wood_frame`** models four traditional Japanese timber systems standing on dressed stone *soseki* plinths (`ishibadate` 石場建て) and laterally stiffened by penetrating *nuki* (`貫` / *chigai-nuki* `違い貫`) tie-rails:

| Japanese Frame System | Structural &amp; Tectonic Principle | Wood Elements &amp; Joinery Realization |
|---|---|---|
| **Kyōro-gumi Wagoya (`京呂組和小屋`)** (Engel 1964; Zwerger 1997) | Unbraced post-and-beam wall frame (*jikugumi*) crowned by longitudinal *nokigeta* eave girders and cambered *kyōro-bari* tie beams carrying an orthogonal *koyagumi* attic lattice and optional *engawa* veranda. | `NodeBlockElement` *soseki* plinths, `EdgeStraightElement` *hashira* posts pierced by X/Y *nuki* (`ways`), *watari-ago* notched *nokigeta*, arched-soffit `EdgeVariableElement` *kyōro-bari*, *koyazuka* / *munazuka* struts pierced by *koya-nuki*, beveled *moya* / *munagi*, *kayaoi* eave battens, and *taruki* rafters (`WagoyaRoofFrame`). |
| **Noyane Double-Roof Hanegi (`野屋根・桔木`)** (Kataoka et al., WCTE 2000; JAANUS) | Concealed inside a double roof (*noyane*), heavy tapered *hanegi* levers pivot over *hanegi-makura* fulcrum girders while inner tails are weighted down by *hanegi-osae* girders and upper roof struts to lift upward-swept *futatsu-daruki* eaves. | Inner *moya-bashira* and outer *gawa-bashira* columns, exposed two-tier *ji-daruki* (`0.24`) + *kioi* + gentler *hien-daruki* (`0.13`) + *kayaoi* fascia, *hanegi-makura* fulcrum, tapered `EdgeVariableElement` *hanegi* levers, *hanegi-osae* counterweight, and steeper *noyane* upper roof (`HanegiLeverFrame`). |
| **Kumimono / Tokyō Bracket Complex (`組物・斗組`)** (Fujita et al., WCEE 2000; Bauer &amp; Pauli 2024, pp. 650–651) | *Kiwari*-proportioned *daito* and *makito* cushions and outward-stepping *tesaki* / *mitsudo* corbel arms (*degumi*, *futatesaki*, *mitesaki*, and *Zenshūyō tsume-gumi*) transfer deep eaves loads to column heads while dissipating seismic energy. | Open-top slotted *hashira* pillars, half-lapped *kashiranuki* (`kibana` noses), continuous *daiwa* architrave, outward-stepping `NodeBlockElement` *daito* / *makito* cushions, boat-beveled *sashi-hijiki* arms, and double *gawa-geta* / *marugeta* eaves rings (`KumimonoBracketFrame`). |
| **Igeta-gumi Crossed Beams (`井桁組`)** (Bauer &amp; Pauli 2024, pp. 716–717; Kuma &amp; Sato) | Either single-beam coffered `#` grillages locked into four-pronged *igeta-shikuchi* castle-joint column crowns, or multi-level twin *hasami-bari* (`挟み梁`) cheek beams clasping all four faces of continuous columns into rigid `井` spatial rings. | *Soseki* plinths, *ashigatame-nuki* foot ties, cruciform-slotted *igeta-shikuchi* column crowns with *ai-kaki* / *watari-ago* coffer beams (`paired_beams = false`), or multi-level *ukegi* bolster keys and twin *hasami-bari* rings (`paired_beams = true`, `IgetaCrossedFrame`). |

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
| **Japanese timber frames: wagoya, hanegi, kumimono and igeta**, 460 elements, 456 moves | | |
| ![hanegi lever frame, 219 pieces](assembly/assembly_templates_frame_5_japanese_frames_hanegi_lever_frame.gif) hanegi lever frame, 219 pieces | ![igeta crossed frame, 34 pieces](assembly/assembly_templates_frame_5_japanese_frames_igeta_crossed_frame.gif) igeta crossed frame, 34 pieces | ![kumimono bracket frame, 84 pieces](assembly/assembly_templates_frame_5_japanese_frames_kumimono_bracket_frame.gif) kumimono bracket frame, 84 pieces |
| ![wagoya roof frame, 123 pieces](assembly/assembly_templates_frame_5_japanese_frames_wagoya_roof_frame.gif) wagoya roof frame, 123 pieces |  |  |
| **Parametric Engawa timber frame variations**, 687 elements, 683 moves | | |
| ![engawa veranda wagoya, 156 pieces](assembly/assembly_templates_frame_6_engawa_variations_engawa_veranda_wagoya.gif) engawa veranda wagoya, 156 pieces | ![hasami kigumi igeta, 104 pieces](assembly/assembly_templates_frame_6_engawa_variations_hasami_kigumi_igeta.gif) hasami kigumi igeta, 104 pieces | ![single engawa hanegi, 211 pieces](assembly/assembly_templates_frame_6_engawa_variations_single_engawa_hanegi.gif) single engawa hanegi, 211 pieces |
| ![zenshuyo tsumegumi kumimono, 216 pieces](assembly/assembly_templates_frame_6_engawa_variations_zenshuyo_tsumegumi_kumimono.gif) zenshuyo tsumegumi kumimono, 216 pieces |  |  |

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

Four traditional Japanese timber frame systems on stone *soseki* plinths (`ishibadate`) braced by horizontally threaded *chigai-nuki* tie-rails: **(1)** a **kyōro-gumi wagoya roof frame** (`京呂組和小屋`) seating cambered *kyōro-bari* tie beams via *watari-ago* notches over *nokigeta* eave girders, topped by *koya-nuki*-laced *koyazuka* and *munazuka* struts, beveled *moya* purlins, a pentagonal *munagi* ridgepole, *kayaoi* eave battens, and *taruki* rafters; **(2)** a **noyane double-roof hanegi hall** (`野屋根・桔木`) whose concealed tapered *hanegi* levers pivot over *hanegi-makura* fulcrum girders beneath *hanegi-osae* counterweight girders to lift two-tier upward-swept *futatsu-daruki* (*ji-daruki* + *kioi* + *hien-daruki* + *kayaoi*) eaves; **(3)** a *kiwari*-proportioned **Wayō futatesaki kumimono hall** (`和様二手先組物`) crowning *hashira* pillars with *kashiranuki* (`kibana` noses), a continuous *daiwa* architrave, outward-stepping *daito* / *makito* blocks, and half-lapped *hijiki* arms under *gawa-geta* and *marugeta* eaves rings; and **(4)** an **igeta-shikuchi castle-jointed grillage** (`井桁仕口`) whose four-pronged column heads embrace flush *ai-kaki* coffered *igeta* beams.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_5_japanese_frames_wagoya_roof_frame.webp">
    <img src="templates_frame_5_japanese_frames_wagoya_roof_frame.webp" alt="Kyoro-gumi Wagoya Roof Frame">
    <span class="wood-card-title">Kyōro-gumi Wagoya</span>
  </a>
  <a class="wood-card" href="templates_frame_5_japanese_frames_hanegi_lever_frame.webp">
    <img src="templates_frame_5_japanese_frames_hanegi_lever_frame.webp" alt="Noyane Double-Roof Hanegi Hall">
    <span class="wood-card-title">Noyane Hanegi Hall</span>
  </a>
  <a class="wood-card" href="templates_frame_5_japanese_frames_kumimono_bracket_frame.webp">
    <img src="templates_frame_5_japanese_frames_kumimono_bracket_frame.webp" alt="Wayo Futatesaki Kumimono Hall">
    <span class="wood-card-title">Wayō Kumimono Hall</span>
  </a>
  <a class="wood-card" href="templates_frame_5_japanese_frames_igeta_crossed_frame.webp">
    <img src="templates_frame_5_japanese_frames_igeta_crossed_frame.webp" alt="Igeta-Shikuchi Castle-Jointed Grillage">
    <span class="wood-card-title">Igeta Castle-Joint Grillage</span>
  </a>
</div>

\include{lineno} templates_frame_5_japanese_frames.cpp

---

### 6 Parametric Engawa Timber Frame Variations {#frame_example_6}

Four parametric *Engawa* variations generated from the same four Japanese frame structs: **(1)** an **engawa veranda wagoya** (`engawa_aisle = 2.1 m`) extending its right *hisashi* roof slope across outer *en-bashira* posts and a raised wooden *engawa* deck (`en-biki` joists, `en-gamachi` fascia, and spaced floorboards); **(2)** a **single-sided engawa hanegi shelter** (`double_sided = false`, `eave_overhang = 3.5 m`) projecting an upward-swept *futatsu-daruki* and *noyane* lever-beam eave over a veranda walkway; **(3)** a three-step (*mitesaki*) **Zenshūyō tsume-gumi kumimono pavilion** (`steps = 3`, `intercolumnar_sets = 1`) packing intercolumnar bracket complexes along the *daiwa* architrave; and **(4)** a two-level **hasami-bari kigumi igeta lattice** (`paired_beams = true`, `levels = 2`, `lap_ratio = 0.35`) clasping all four cheeks of continuous *hashira* columns over *ukegi* bolster keys.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_6_engawa_variations_engawa_veranda_wagoya.webp">
    <img src="templates_frame_6_engawa_variations_engawa_veranda_wagoya.webp" alt="Engawa Veranda Wagoya">
    <span class="wood-card-title">Engawa Veranda Wagoya</span>
  </a>
  <a class="wood-card" href="templates_frame_6_engawa_variations_single_engawa_hanegi.webp">
    <img src="templates_frame_6_engawa_variations_single_engawa_hanegi.webp" alt="Single-Sided Engawa Hanegi Shelter">
    <span class="wood-card-title">Single-Sided Engawa Hanegi</span>
  </a>
  <a class="wood-card" href="templates_frame_6_engawa_variations_zenshuyo_tsumegumi_kumimono.webp">
    <img src="templates_frame_6_engawa_variations_zenshuyo_tsumegumi_kumimono.webp" alt="Zenshuyo Tsume-gumi Mitesaki Kumimono">
    <span class="wood-card-title">Zenshūyō Tsume-gumi Kumimono</span>
  </a>
  <a class="wood-card" href="templates_frame_6_engawa_variations_hasami_kigumi_igeta.webp">
    <img src="templates_frame_6_engawa_variations_hasami_kigumi_igeta.webp" alt="Two-Level Hasami-Bari Kigumi Igeta">
    <span class="wood-card-title">Hasami-Bari Kigumi Igeta</span>
  </a>
</div>

\include{lineno} templates_frame_6_engawa_variations.cpp
