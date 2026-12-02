# Frame {#templates_frame}

[TOC]

Section-active portal, tiered, multi-panel Vierendeel, cellular slab box-frame (`Plattenrahmen`), traditional Japanese *wagoya* / *hanegi* / *kumimono* / *igeta*, Takenaka Carpentry Tools Museum masterworks, historic European &amp; Alpine roof/barn, vernacular wall-and-roof, East Asian monumental, and contemporary CNC multi-storey skeleton generator: the inputs and 36 structural presets (40 example configurations across 10 suites) in `src/templates/frame/frame_guide.h`, the builders `Frame` and `Frames` in `src/templates/frame/frame.h`. Built on the `WoodSession` guide-and-model pattern, `wood_frame::FrameGuide` computes exact knee miters, crown hinges, sloped half-lap Gerber seats, shear-gradated Vierendeel chords/posts, cellular CLT box tubes, Japanese *kyōro-gumi wagoya*, *noyane hanegi*, *kiwari kumimono*, and *igeta* frames, Tōshōdai-ji *Kondō* *odaruki* eaves, Chōgen's *Daibutsuyō* penetrating *sashi-hijiki*, Hōryū-ji's decoupled *shinbashira* five-storey pagoda, *Sa-an* *sukiya* teahouse skeletons, medieval English hammerbeam, cruck, and aisled tithe barns, Baroque *liegender Dachstuhl* reclining trusses, jettied *Fachwerk* cages, Alpine *Strickbau* log chalets, Norwegian *stavkirke* mast churches, Shirakawa-go *gasshō-zukuri* A-frames, Chinese *Tailiang* + *Juzhe* palace halls, *kakezukuri* cliff stages, and Josef Kolb's contemporary biaxial cruciform and forked-column (*Gabelstütze*) skeletons, while `wood_frame::Frame` materializes clash-free timber elements, face contacts, and bottom-up `ModuleSequence` assemblies.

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
  <a class="wood-card" href="#frame_example_7">
    <img src="templates_frame_7_historic_roof_frames_hammerbeam_hall_frame.webp" alt="Historic European and Alpine Roof and Barn Frames">
    <span class="wood-card-title">7 Historic Roof &amp; Barn Frames</span>
  </a>
  <a class="wood-card" href="#frame_example_8">
    <img src="templates_frame_8_vernacular_wall_frames_nordic_stavkirke_frame.webp" alt="Vernacular Wall-and-Roof Timber Framing Systems">
    <span class="wood-card-title">8 Vernacular Wall Frames</span>
  </a>
  <a class="wood-card" href="#frame_example_9">
    <img src="templates_frame_9_asian_and_skeleton_frames_cruciform_cluster_skeleton.webp" alt="East Asian Monumental and Contemporary CNC Skeleton Systems">
    <span class="wood-card-title">9 Asian &amp; CNC Skeletons</span>
  </a>
  <a class="wood-card" href="#frame_example_10">
    <img src="templates_frame_10_takenaka_museum_frames_horyuji_shinbashira_pagoda.webp" alt="Takenaka Carpentry Tools Museum Masterworks">
    <span class="wood-card-title">10 Takenaka Museum Frames</span>
  </a>
  <a class="wood-card" href="#frame_assembly_sequence">
    <img src="assembly_templates_frame_10_takenaka_museum_frames_horyuji_shinbashira_pagoda.gif" alt="Assembly Sequence">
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
   - **Historic European, regional vernacular, East Asian monumental &amp; contemporary CNC skeleton tables**: generates medieval English hammerbeam brackets and curved cruck blades (`EdgeVariableElement`), Baroque *liegender Dachstuhl* raking *Stuhlsäulen* clasped by twin *Zangen* collars, flush skewed half-lapped *Andreaskreuz* crosses (`FachwerkFrame`, `StavkirkeFrame`), 50% *Gwätt* corner-notched Alpine *Strickbau* log courses (`AlpineBlockbauFrame`), Shirakawa-go ~58° *sasu* A-frames (`GasshoZukuriFrame`), Chinese *Tailiang* stepped beam pyramids under three-segment *Juzhe* concave rafters (`TailiangPalaceFrame`), multi-storey cliff *kakezukuri* stilt scaffolds (`KakezukuriStageFrame`), and continuous biaxial cruciform (`CruciformSkeletonFrame`) or forked *Gabelstütze* (`ForkedColumnFrame`) CNC skeleton systems.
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
| **Tōshōdai-ji Kondō Section (`唐招提寺金堂`, Takenaka Museum Atrium)** (Nishioka; Azby Brown 2013) | 7 m full-scale Tempyō Buddhist hall cutaway in Kobe's Takenaka Carpentry Tools Museum: diagonal *odaruki* (`尾垂木`) tail rafters shoot through three-step *Wayō mitesaki* brackets to cantilever *fukudaruki* eaves, tied inward by *tsunagi-kōryō* and *daikōryō* (`大虹梁`) rainbow beams. | Barrel-entasis (*dōbari*) `EdgeVariableElement` *gawa-bashira* &amp; *moya-bashira*, 3-step *mitesaki* + sloped *odaruki* levers, *tsunagi-kōryō* &amp; *daikōryō* rainbow beams, solid Tempyō *ita-kaerumata* (`板蟇股`) struts, and two-tier *ji-daruki* / *hien-daruki* eaves (`ToshodaijiKondoFrame`). |
| **Daibutsuyō Penetrating-Arm Hall (`大仏様`, Takenaka *KIGUMI* Exhibit)** (Chōgen, *Jōdo-ji Jōdodō* 1192 &amp; *Tōdai-ji Nandaimon* 1199) | Eliminates column-top-only brackets and suspended ceilings (*keshō-yaneura*): giant unbroken column trunks are mortised straight through by five stacked tiers of *sashi-hijiki* (`挿肘木`) stepping outward like structural tree branches. | Full-height *hashira* trunks, multi-horizon orthogonal *nuki* (`ways`), 5 stacked through-mortised *sashi-hijiki* tiers (`ways = {X, -X}`) interleaved with *makito* cushions &amp; continuous *tōri-hijiki* (`通し肘木`), *taiko-dzuka* bottle struts, and *kōryō* rainbow beams (`DaibutsuyoFrame`). |
| **Hōryū-ji Five-Storey Pagoda (`法隆寺五重塔`, Takenaka Zone 1)** (Mitsuo Ogawa / Ikaruga Kōsha; Nishioka) | World's oldest wooden tower (c. 680 CE): a central *shinbashira* (`心柱`) mast rises on a *shinso* stone completely decoupled from five ~50%-diminishing (*teigen*) stacked storeys (`tsumiage`) to dissipate earthquake motion out of phase. | Central tapering `EdgeVariableElement` *shinbashira* + *roban* &amp; 5 *kurin* finial rings, ground *mokoshi* (`裳階`) pentice skirt, 5 diminishing 12-column rings on `#`-well platforms, *kumohijiki* (`雲肘木`) brackets, and 4-sided compound-mitered *sumigi* (`隅木`) hip roofs (`FiveStoreyPagodaFrame`). |
| **Daitoku-ji 'Sa-an' Sukiya Teahouse Skeleton (`蓑庵`, Takenaka Zone 6)** (Masao Nakamura &amp; Mitsuyoshi Saitō; 1742) | Full-scale unplastered *sukiya-zukuri* skeleton exposing delicate *maruta* joinery, an S-curved red-pine *nakabashira* (`中柱`), *take-komai* (`竹小舞`) bamboo wall-lath matrices, and a three-part *shin-gyō-sō* ceiling. | Spaced *tatami-doko* &amp; *nakaita* around a sunken *ro* hearth, S-curved `EdgeVariableElement` *nakabashira* + hanging *sodekabe*, low *nijiriguchi* (`躙口`), orthogonal `18 mm` *take-komai* grids (`ways` normal to wall), *hira*/*ochi*/*kakekomi* ceiling zones, and cambered *matsu-maruta* beam (`SukiyaTeahouseFrame`). |

---

## Historic European, Vernacular, East Asian Monumental and Contemporary CNC Skeleton Systems {#frame_world_taxonomy}

Expanding across historical European hall carpentry (Cecil Hewett, *English Historic Carpentry*, 1980; Josef Kolb, *Holzbau mit System / Timber Construction with System*, 4th ed., Birkhäuser / Lignum, 2024, Chapters B4 &amp; B10), Nordic stave construction (Bugge &amp; Norberg-Schulz, 1969), classical Chinese palace carpentry (Li Jie, *Yingzao Fashi* `营造法式`, 1103 CE; Liang Sicheng, 1984), Japanese rural/cliff vernacular, and contemporary Swiss multi-storey CNC glulam skeletons (Kolb 2024, Chapter B6, pp. 166–207), **`wood_frame`** provides twelve additional structural framing algorithms:

| Timber Framing System | Primary Reference &amp; Structural Mechanics | Wood Elements &amp; Joinery Realization |
|---|---|---|
| **Medieval English Hammerbeam Hall** (`HammerbeamFrame`) | Hewett (1980); Westminster Hall (Hugh Herland, 1395). Eliminates the low tie-beam to clear monumental halls: wall posts, curved lower arch braces, projecting hammerbeams, hammer posts, and upper collar arch braces step roof thrust down into buttressed walls. | Masonry plinths, outer aisle posts &amp; wall posts, projecting hammerbeams, tapered curved `EdgeVariableElement` arch braces (`ways` clear), hammer posts, upper collar &amp; king strut, wind-braced purlins, and common rafters. |
| **Medieval Curved Cruck Barn** (`CruckFrame`) | Hewett (1980). Paired curved cruck blades spring directly from ground plinths to the ridgepole, transferring both roof gravity and wind loads directly to the foundations independent of non-loadbearing outer walls. | Multi-station curved `EdgeVariableElement` cruck blades, twin clasping collar &amp; yoke beams, outward-projecting cruck spurs supporting low wall plates, wedged back-purlins, and full-slope common rafters. |
| **German / Alpine Liegender Dachstuhl** (`LiegenderStuhlFrame`) | Kolb (2024), Chapter B10.31, pp. 298–299, Figs. 33–34. Inclined *Stuhlsäulen* leaning just inside the rafters keep the entire central attic column-free while transferring purlin loads directly over the outer wall bearings via twin *Zangen* clamping collars. | Tie-beam *Dachbalken* floor deck, raking `EdgeStraightElement` *Stuhlsäulen*, *Spannriegel* straining beam, twin *Zangen* clamping collars, longitudinal *Stuhlpfetten* with *Kopfbänder* knee braces, and *Sparren* rafters. |
| **Three-Aisle Medieval Tithe Barn** (`AisledBarnFrame`) | Hewett (1980); Great Coxwell &amp; Harmondsworth barns. Tall interior arcade posts divide a wide barn span into a high central nave and flanking side aisles beneath one continuous sweeping pitched roof. | Arcade posts &amp; low aisle wall posts, longitudinal arcade plates with knee braces, aisle tie-beams, nave tie-beams crowned by *crown posts* and four-way braces, collar purlin, clasped side purlins, and continuous rafters. |
| **Jettied Half-Timbered Fachwerkbau** (`FachwerkFrame`) | Kolb (2024), Chapter B4.2, pp. 138–140, Fig. 10 &amp; B10.30, p. 297. Storey-by-storey *Stockwerkbau* wall cages braced by corner *Streben* and skewed half-lapped *Andreaskreuz* panels, with cantilevered *Balkenlage* floor joists projecting an overhanging upper storey. | Half-lapped *Schwellen* &amp; *Rähm* rings, *Pfosten* posts, *Riegel* rails, exact skewed half-lapped *Andreaskreuze* (`ways` perpendicular to wall), cantilevered floor joists, and steep *Kehlbalkendach* collar-rafter roof. |
| **Alpine Blockbau / Strickbau Chalet** (`AlpineBlockbauFrame`) | Kolb (2024), Chapter B4.1, pp. 134–137, Figs. 1–7. Horizontally stacked squared timbers locked at corners by 50% half-lap *Gwätt* notches with projecting *Vorholz* heads act simultaneously as loadbearing wall, shear diaphragm, and thermal enclosure. | Alternating X/Y `EdgeStraightElement` log courses with *Gwätt* cross-laps, *Blockfutter* vertical door/window jambs (`ways` normal to wall), outward-corbeling gable log courses, cantilevered *Pfetten*, and wide-eave Alpine rafters. |
| **Norwegian Type-B Mast Stavkirke** (`StavkirkeFrame`) | Bugge &amp; Norberg-Schulz (1969); Borgund &amp; Hopperstad. Half-lapped *grunnstokker* ground-sill raft supports tall continuous *staver* masts framing a lofty clerestory nave surrounded by a lower *svalgang* ambulatory and steep scissor-truss roof. | Cross-lapped *grunnstokker* sill raft, continuous *staver* masts &amp; ambulatory posts, lean-to *svalgang* pentice rafters, clerestory twin *tang* ties &amp; *andreaskors* X-braces, *stavlegje* crown ring, and *saksesperrer* scissor trusses. |
| **Shirakawa-go Gasshō-zukuri Minka** (`GasshoZukuriFrame`) | Kawashima (1986). Rigid *ishibadate* ground post-and-*nuki* frame crowned by heavy *chōna-bari* beams from which ~58° *sasu* (`叉首`) A-frame rafters rise to shed heavy Hida snowfall while housing multi-level sericulture lofts. | *Soseki* plinths, outer &amp; central *daikoku-bashira* columns laced by *chigai-nuki*, *nokigeta* eave girders, projecting *chōna-bari* tie beams, steep *sasu* A-frame blades, multi-tier twin *yanaka-bari* collars, loft planks, and rafters. |
| **Chinese Tailiang Hall with Juzhe Concave Roof** (`TailiangPalaceFrame`) | Li Jie (*Yingzao Fashi*, 1103); Liang Sicheng (1984). Tiered *liang* beams stacked on *tuofeng* (`驼峰`) cushions step inward without long diagonal truss webs, producing the classical *Juzhe* (`举折`) concave upward roof curve via segmented *chuan* rafters. | Outer *yan-zhu* &amp; taller inner *jin-zhu* columns laced by *lan'e* ties, *rufu* aisle ties, *sichuan-fu* &amp; *pingliang* beams on *tuofeng* blocks, *zhuru-zhu* &amp; *chashou* (`叉手`) struts, stepped purlins, and 3-segment *Juzhe* rafters. |
| **Kakezukuri Cliff-Side Stage Scaffold** (`KakezukuriStageFrame`) | Kiyomizu-dera *Hondo* Stage (Kyoto, 1633). Tall *tsuka-bashira* stilt pillars stepped down a steep hillside are unified into a ductile 3D space frame without nails by multi-horizon orthogonal *nuki* tie-rails threading straight through all column intersections. | Stepped slope *soseki* plinths, graduated *tsuka-bashira* stilts, multi-horizon X/Y through-mortised *nuki* grid (`ways`), longitudinal *keta* girders, cantilevered *butai-bari* stage beams, spaced floorboards, and *kōran* cliff balustrade. |
| **Four-Part Cruciform Column &amp; Two-Way Continuous Skeleton** (`CruciformSkeletonFrame`) | Kolb (2024), Chapter B6.43, pp. 182–183, Fig. 41 (*Swatch / Cité du Temps* lineage). Splitting each column into four corner stems creates open orthogonal `+` channels through which continuous X-beams and staggered continuous Y-beams pass unbroken across multi-bay cantilevers. | Four-stem cruciform column clusters, horizontal-insertion central bearing blocks (`ways = {X, -X}`), continuous X-beams (`ways = {X, -X}`), staggered continuous Y-beams (`ways = {Y, -Y}`), and secondary floor ribs. |
| **Twin / Forked Column (Gabelstütze) Multi-Storey Skeleton** (`ForkedColumnFrame`) | Kolb (2024), Chapters B6.42 &amp; B6.47, pp. 180–181, 190–191 (*Omega Factory* &amp; *Kantonsschule Wil*). Continuous twin column cheeks clasp continuous single-piece primary floor girders, while storey-by-storey *Füllholz* blocks carry vertical reactions in pure parallel-to-grain compression. | Twin continuous column cheeks, storey-by-storey *Füllholz* spacer blocks (`ways = {X, -X}`), diagonal timber wind braces (`ways` normal to portal), continuous primary girders (`ways = {X, -X}`), and secondary floor joists. |

---

<!-- assembly:begin -->
## Assembly Sequence {#frame_assembly_sequence}

Stage by stage from the foundation up: steel base shoes, tapered legs and central piers, haunched and pitched rafters down their knee miters and half-lap seats, Vierendeel bottom chords, shear posts and top chords, floor and roof purlins, cellular box-frame slabs and walls, Japanese *hashira* columns, *masu* bearing blocks, half-lapped *hijiki* arms, *keta* girders, *wagoya* struts, *hanegi* lever beams, *taruki* rafters, and *igeta* crossed beams, historic hammerbeam, cruck, *liegender Dachstuhl*, and aisled barn bents, vernacular *Fachwerk*, Alpine *Strickbau*, Nordic *stavkirke*, and *gasshō-zukuri* frames, Chinese *Tailiang* halls, *kakezukuri* cliff stages, contemporary cruciform and forked-column timber skeletons, and Takenaka Carpentry Tools Museum masterworks: Tōshōdai-ji *Kondō* *odaruki* eaves, *Daibutsuyō* penetrating *sashi-hijiki*, Hōryū-ji's decoupled *shinbashira* five-storey pagoda, and *Sa-an* *sukiya* teahouse skeletons. Every move is a `ModuleSequence` move: the module taken apart piece by piece, each piece swept as a solid against every piece still in, the moving ones drawn brown, a GIF per kind of module and one of the whole.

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
| **Historic European and Alpine roof and barn frames**, 557 elements, 553 moves | | |
| ![aisled tithe barn, 145 pieces](assembly/assembly_templates_frame_7_historic_roof_frames_aisled_tithe_barn.gif) aisled tithe barn, 145 pieces | ![cruck blade barn, 123 pieces](assembly/assembly_templates_frame_7_historic_roof_frames_cruck_blade_barn.gif) cruck blade barn, 123 pieces | ![hammerbeam hall frame, 145 pieces](assembly/assembly_templates_frame_7_historic_roof_frames_hammerbeam_hall_frame.gif) hammerbeam hall frame, 145 pieces |
| ![liegender dachstuhl frame, 144 pieces](assembly/assembly_templates_frame_7_historic_roof_frames_liegender_dachstuhl_frame.gif) liegender dachstuhl frame, 144 pieces |  |  |
| **Vernacular wall-and-roof timber framing systems**, 679 elements, 675 moves | | |
| ![alpine strickbau chalet, 136 pieces](assembly/assembly_templates_frame_8_vernacular_wall_frames_alpine_strickbau_chalet.gif) alpine strickbau chalet, 136 pieces | ![gassho zukuri minka, 138 pieces](assembly/assembly_templates_frame_8_vernacular_wall_frames_gassho_zukuri_minka.gif) gassho zukuri minka, 138 pieces | ![jettied fachwerk frame, 271 pieces](assembly/assembly_templates_frame_8_vernacular_wall_frames_jettied_fachwerk_frame.gif) jettied fachwerk frame, 271 pieces |
| ![nordic stavkirke frame, 134 pieces](assembly/assembly_templates_frame_8_vernacular_wall_frames_nordic_stavkirke_frame.gif) nordic stavkirke frame, 134 pieces |  |  |
| **East Asian monumental and contemporary CNC skeleton systems**, 643 elements, 639 moves | | |
| ![chinese tailiang hall, 259 pieces](assembly/assembly_templates_frame_9_asian_and_skeleton_frames_chinese_tailiang_hall.gif) chinese tailiang hall, 259 pieces | ![cruciform cluster skeleton, 108 pieces](assembly/assembly_templates_frame_9_asian_and_skeleton_frames_cruciform_cluster_skeleton.gif) cruciform cluster skeleton, 108 pieces | ![forked column skeleton, 132 pieces](assembly/assembly_templates_frame_9_asian_and_skeleton_frames_forked_column_skeleton.gif) forked column skeleton, 132 pieces |
| ![kakezukuri cliff stage, 144 pieces](assembly/assembly_templates_frame_9_asian_and_skeleton_frames_kakezukuri_cliff_stage.gif) kakezukuri cliff stage, 144 pieces |  |  |
| **Takenaka Carpentry Tools Museum structural masterworks**, 1256 elements, 1252 moves | | |
| ![daibutsuyo sashihijiki hall, 207 pieces](assembly/assembly_templates_frame_10_takenaka_museum_frames_daibutsuyo_sashihijiki_hall.gif) daibutsuyo sashihijiki hall, 207 pieces | ![horyuji shinbashira pagoda, 630 pieces](assembly/assembly_templates_frame_10_takenaka_museum_frames_horyuji_shinbashira_pagoda.gif) horyuji shinbashira pagoda, 630 pieces | ![saan sukiya teahouse, 157 pieces](assembly/assembly_templates_frame_10_takenaka_museum_frames_saan_sukiya_teahouse.gif) saan sukiya teahouse, 157 pieces |
| ![toshodaiji kondo section, 262 pieces](assembly/assembly_templates_frame_10_takenaka_museum_frames_toshodaiji_kondo_section.gif) toshodaiji kondo section, 262 pieces |  |  |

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

---

### 7 Historic European and Alpine Roof and Barn Frames {#frame_example_7}

Four classic European hall, roof, and barn framing systems after Cecil Hewett (*English Historic Carpentry*, 1980) and Josef Kolb (*Holzbau mit System*, 2024, Chapter B10.31): **(1)** a medieval **English hammerbeam hall** (`HammerbeamFrame`) stepping roof thrust down from curved collar arch braces, hammer posts, and projecting hammerbeams through lower curved wall-post brackets; **(2)** a **full curved cruck barn** (`CruckFrame`) whose multi-station curved `EdgeVariableElement` cruck blades spring directly from stone plinths to the ridge, clasped by twin collars and yokes with outward cruck spurs; **(3)** a Baroque **liegender Dachstuhl reclining roof truss** (`LiegenderStuhlFrame`, Kolb pp. 298–299) leaning raking *Stuhlsäulen* beneath *Stuhlpfetten* and *Spannriegel* straining beams clasped by twin *Zangen* collars for an unobstructed central attic; and **(4)** a **three-aisle medieval tithe barn** (`AisledBarnFrame`) uniting tall arcade posts, knee-braced arcade plates, tie-beams, crown posts, and low side aisles beneath one sweeping roof.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_7_historic_roof_frames_hammerbeam_hall_frame.webp">
    <img src="templates_frame_7_historic_roof_frames_hammerbeam_hall_frame.webp" alt="Medieval English Hammerbeam Hall">
    <span class="wood-card-title">Hammerbeam Hall</span>
  </a>
  <a class="wood-card" href="templates_frame_7_historic_roof_frames_cruck_blade_barn.webp">
    <img src="templates_frame_7_historic_roof_frames_cruck_blade_barn.webp" alt="Medieval Curved Cruck Blade Barn">
    <span class="wood-card-title">Curved Cruck Barn</span>
  </a>
  <a class="wood-card" href="templates_frame_7_historic_roof_frames_liegender_dachstuhl_frame.webp">
    <img src="templates_frame_7_historic_roof_frames_liegender_dachstuhl_frame.webp" alt="German and Alpine Liegender Dachstuhl">
    <span class="wood-card-title">Liegender Dachstuhl</span>
  </a>
  <a class="wood-card" href="templates_frame_7_historic_roof_frames_aisled_tithe_barn.webp">
    <img src="templates_frame_7_historic_roof_frames_aisled_tithe_barn.webp" alt="Three-Aisle Medieval Tithe Barn">
    <span class="wood-card-title">Aisled Tithe Barn</span>
  </a>
</div>

\include{lineno} templates_frame_7_historic_roof_frames.cpp

---

### 8 Vernacular Wall-and-Roof Timber Framing Systems {#frame_example_8}

Four regional wall-and-roof timber construction traditions across Central Europe, the Alps, Scandinavia, and rural Japan (Kolb 2024, Chapter B4, pp. 134–140): **(1)** a two-storey **jettied Fachwerkbau** (`FachwerkFrame`) with *Schwelle*/*Rähm* rings, corner *Streben*, flush skewed half-lapped *Andreaskreuze* (`St. Andrew's crosses`), cantilevered *Balkenlage* jetty joists, and a steep *Kehlbalkendach* collar-rafter roof; **(2)** an **Alpine Strickbau / Blockbau log chalet** (`AlpineBlockbauFrame`) stacking 50% *Gwätt* corner-notched squared logs with *Vorholz* projections, *Blockfutter* window/door jambs, corbeled gable courses, and cantilevered *Pfetten*; **(3)** a **Norwegian Type-B raised-aisle stavkirke** (`StavkirkeFrame`) on a crossed *grunnstokker* sill raft with tall continuous *staver* masts, *svalgang* pentice rafters, clerestory *tang* ties and *andreaskors* X-braces, and *saksesperrer* scissor trusses; and **(4)** a **Shirakawa-go gasshō-zukuri minka** (`GasshoZukuriFrame`) pairing a *nuki*-laced ground *jikugumi* with monumental ~58° *sasu* (`叉首`) A-frame blades and multi-tier sericulture attic lofts.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_8_vernacular_wall_frames_jettied_fachwerk_frame.webp">
    <img src="templates_frame_8_vernacular_wall_frames_jettied_fachwerk_frame.webp" alt="Jettied Two-Storey Fachwerkbau">
    <span class="wood-card-title">Jettied Fachwerkbau</span>
  </a>
  <a class="wood-card" href="templates_frame_8_vernacular_wall_frames_alpine_strickbau_chalet.webp">
    <img src="templates_frame_8_vernacular_wall_frames_alpine_strickbau_chalet.webp" alt="Alpine Strickbau Log Chalet">
    <span class="wood-card-title">Alpine Strickbau Chalet</span>
  </a>
  <a class="wood-card" href="templates_frame_8_vernacular_wall_frames_nordic_stavkirke_frame.webp">
    <img src="templates_frame_8_vernacular_wall_frames_nordic_stavkirke_frame.webp" alt="Norwegian Type-B Mast Stavkirke">
    <span class="wood-card-title">Nordic Mast Stavkirke</span>
  </a>
  <a class="wood-card" href="templates_frame_8_vernacular_wall_frames_gassho_zukuri_minka.webp">
    <img src="templates_frame_8_vernacular_wall_frames_gassho_zukuri_minka.webp" alt="Shirakawa-go Gassho-zukuri Minka">
    <span class="wood-card-title">Gasshō-zukuri Minka</span>
  </a>
</div>

\include{lineno} templates_frame_8_vernacular_wall_frames.cpp

---

### 9 East Asian Monumental and Contemporary CNC Skeleton Systems {#frame_example_9}

Two monumental East Asian spatial frames and two contemporary Swiss multi-storey CNC glulam skeletons after Liang Sicheng (1984) and Josef Kolb (*Holzbau mit System*, 2024, Chapter B6, pp. 180–191): **(1)** a **Chinese Tailiang hall** (`TailiangPalaceFrame`) stacking *sichuan-fu* and *pingliang* beams on *tuofeng* (`驼峰`) camel's-hump cushions with *zhuru-zhu* and *chashou* (`叉手`) struts beneath a progressive three-segment *Juzhe* (`举折`) concave roof; **(2)** a **kakezukuri cliff-side stage** (`KakezukuriStageFrame`) lacing stepped *tsuka-bashira* hillside stilts with multi-horizon orthogonal *nuki* tie-rails under a cantilevered *butai* deck and *kōran* balustrade; **(3)** a **four-part cruciform column skeleton** (`CruciformSkeletonFrame`, Kolb B6.43 Fig. 41) threading continuous X-beams and staggered continuous Y-beams unbroken through open `+` column channels; and **(4)** a **forked-column multi-storey skeleton** (`ForkedColumnFrame`, Kolb B6.42/B6.47) clasping continuous single-piece primary girders between twin *Gabelstützen* cheeks over storey-by-storey *Füllholz* bearing blocks and diagonal wind braces.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_9_asian_and_skeleton_frames_chinese_tailiang_hall.webp">
    <img src="templates_frame_9_asian_and_skeleton_frames_chinese_tailiang_hall.webp" alt="Chinese Tailiang Hall with Juzhe Roof">
    <span class="wood-card-title">Chinese Tailiang Hall</span>
  </a>
  <a class="wood-card" href="templates_frame_9_asian_and_skeleton_frames_kakezukuri_cliff_stage.webp">
    <img src="templates_frame_9_asian_and_skeleton_frames_kakezukuri_cliff_stage.webp" alt="Kakezukuri Cliff-Side Stage">
    <span class="wood-card-title">Kakezukuri Cliff Stage</span>
  </a>
  <a class="wood-card" href="templates_frame_9_asian_and_skeleton_frames_cruciform_cluster_skeleton.webp">
    <img src="templates_frame_9_asian_and_skeleton_frames_cruciform_cluster_skeleton.webp" alt="Four-Part Cruciform Column Skeleton">
    <span class="wood-card-title">Cruciform Column Skeleton</span>
  </a>
  <a class="wood-card" href="templates_frame_9_asian_and_skeleton_frames_forked_column_skeleton.webp">
    <img src="templates_frame_9_asian_and_skeleton_frames_forked_column_skeleton.webp" alt="Forked-Column Gabelstuetze Skeleton">
    <span class="wood-card-title">Forked-Column Skeleton</span>
  </a>
</div>

\include{lineno} templates_frame_9_asian_and_skeleton_frames.cpp

---

### 10 Takenaka Carpentry Tools Museum Structural Masterworks {#frame_example_10}

Four canonical Japanese architectural carpentry models from the permanent and *KIGUMI* exhibitions of the **Takenaka Carpentry Tools Museum** (`竹中大工道具館`, Kobe — Tsunekazu Nishioka, Mitsuo Ogawa, Masao Nakamura &amp; Mitsuyoshi Saitō): **(1)** the 7 m atrium cutaway section of Nara's **Tōshōdai-ji Kondō** (`ToshodaijiKondoFrame`, c. 781 CE) pairing barrel-entasis (*dōbari*) pillars, three-step *Wayō mitesaki* brackets pierced by diagonal *odaruki* (`尾垂木`) tail rafters, *tsunagi-kōryō* and *daikōryō* (`大虹梁`) rainbow beams, solid Tempyō *ita-kaerumata* (`板蟇股`) frog-leg struts, and two-tier *fukudaruki* eaves; **(2)** Chōgen's Kamakura **Daibutsuyō penetrating-arm hall** (`DaibutsuyoFrame`, *Jōdo-ji Jōdodō* 1192 / *Tōdai-ji Nandaimon* 1199) threading five stacked tiers of *sashi-hijiki* (`挿肘木`) straight through uninterrupted column trunks interleaved with *makito* cushions and continuous *tōri-hijiki* (`通し肘木`); **(3)** Master Mitsuo Ogawa's **Hōryū-ji Five-Storey Pagoda** (`FiveStoreyPagodaFrame`, c. 680 CE) surrounding a mechanically decoupled central *shinbashira* (`心柱`) seismic mast and *sōrin* spire with a ground *mokoshi* (`裳階`) pentice skirt and five ~50%-diminishing (*teigen*) stacked storeys under compound-mitered *sumigi* (`隅木`) hip roofs; and **(4)** the Zone 6 walkthrough *sukiya-zukuri* skeleton of Daitoku-ji Gyokurin-in **Sa-an** (`SukiyaTeahouseFrame`, 1742) exposing slender *maruta* posts, an S-curved red-pine *nakabashira* (`中柱`) with hanging *sodekabe*, a low *nijiriguchi* (`躙口`), unplastered *take-komai* (`竹小舞`) bamboo wall-lath grids, and a three-zone *shin-gyō-sō* ceiling under a cambered *matsu-maruta* log beam.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_frame_10_takenaka_museum_frames_toshodaiji_kondo_section.webp">
    <img src="templates_frame_10_takenaka_museum_frames_toshodaiji_kondo_section.webp" alt="Toshodai-ji Kondo Section Model">
    <span class="wood-card-title">Tōshōdai-ji Kondō Section</span>
  </a>
  <a class="wood-card" href="templates_frame_10_takenaka_museum_frames_daibutsuyo_sashihijiki_hall.webp">
    <img src="templates_frame_10_takenaka_museum_frames_daibutsuyo_sashihijiki_hall.webp" alt="Daibutsuyo Penetrating Sashihijiki Hall">
    <span class="wood-card-title">Daibutsuyō Sashi-hijiki Hall</span>
  </a>
  <a class="wood-card" href="templates_frame_10_takenaka_museum_frames_horyuji_shinbashira_pagoda.webp">
    <img src="templates_frame_10_takenaka_museum_frames_horyuji_shinbashira_pagoda.webp" alt="Horyu-ji Five-Storey Shinbashira Pagoda">
    <span class="wood-card-title">Hōryū-ji Shinbashira Pagoda</span>
  </a>
  <a class="wood-card" href="templates_frame_10_takenaka_museum_frames_saan_sukiya_teahouse.webp">
    <img src="templates_frame_10_takenaka_museum_frames_saan_sukiya_teahouse.webp" alt="Sa-an Sukiya Teahouse Skeleton">
    <span class="wood-card-title">Sa-an Sukiya Skeleton</span>
  </a>
</div>

\include{lineno} templates_frame_10_takenaka_museum_frames.cpp
