# Delorme {#templates_delorme}

[TOC]

Philibert de l'Orme's roofs of short boards, after *Nouvelles inventions pour bien bastir et à petits fraiz* (Paris, 1561), folio numbers from the 1561 text (Morel edition, CESR Tours). One class, `Delorme(DelormeGuide)` in `src/templates/delorme/delorme.h`, builds every roof from its guide; the guide's presets are the cases below, all made by one example side by side. The guide's `curved` switch turns any roof's curved boards into flat-edged ones, every board a straight chord between its ends on the arch: each case shows both, curved on the left, flat on the right.

<div class="wood-card-grid cols-3">
  <a class="wood-card" href="#delorme_semicircular">
    <img src="templates_delorme_1_roofs_semicircular.webp" alt="Semicircular Roof">
    <span class="wood-card-title">Semicircular Roof</span>
  </a>
  <a class="wood-card" href="#delorme_pointed">
    <img src="templates_delorme_1_roofs_pointed.webp" alt="Pointed Roof">
    <span class="wood-card-title">Pointed Roof</span>
  </a>
  <a class="wood-card" href="#delorme_basket_handle">
    <img src="templates_delorme_1_roofs_basket_handle.webp" alt="Basket-Handle Ceiling">
    <span class="wood-card-title">Basket-Handle Ceiling</span>
  </a>
  <a class="wood-card" href="#delorme_composite">
    <img src="templates_delorme_1_roofs_composite.webp" alt="Composite Section">
    <span class="wood-card-title">Composite Section</span>
  </a>
  <a class="wood-card" href="#delorme_barrel_vault">
    <img src="templates_delorme_1_roofs_barrel_vault.webp" alt="Barrel Vault">
    <span class="wood-card-title">Barrel Vault</span>
  </a>
  <a class="wood-card" href="#delorme_dome">
    <img src="templates_delorme_1_roofs_dome.webp" alt="Dome">
    <span class="wood-card-title">Dome</span>
  </a>
</div>

## The system

- **Arches**: every arch is `plies` side-by-side plies of short flat boards with their joints staggered (*en liaison*), each ply starting with a part board one share longer than the ply before (f. 7v), every end cut towards the arch's centre (f. 9v). A curved board is a `FaceCurvedElement` between its outer and inner arcs on both faces, exact rational circles, so its cheeks are flat and its edges exact cylinders; a straight board is a `FacePlanarElement`, one chord. An arch's middle line is an `ArchLine` of circular arcs: `semicircle`, `pointed`, `basket_handle` or `meridian`.
- **Wall plates**: every arch stands on a straight wall plate (*plate-forme*, 1 *pied* × 9 *pouces*, f. 6v) along its springing, or on a ring of straight plates under a dome; each foot is pinned on the plate through their face contact.
- **Liernes**: straight, 4 × 1 *pouce* (108 × 27 mm), through a mortise in every board they cross, one at every joint of a ply, so every `board_length / plies` along the arch (f. 8v). A lierne crosses `lierne_bays` bays; the next row along the arch takes the bays between, a checkerboard.
- **Keyed crossings**: where a lierne crosses an arch, `JointBeamElement::keyed_lierne` makes the mortise through every board there, a key (*clef*, 2½ × 1 *pouce*, as long as the arch is deep) through a slot in the lierne against each face of the arch, and two pegs (*chevilles*) through all the plies beside the lierne that hold the plies together (f. 8v, 10).

```cpp
explicit Delorme(const DelormeGuide& guide = DelormeGuide(), const std::string& name = "delorme");

static DelormeGuide DelormeGuide::semicircular();
static DelormeGuide DelormeGuide::pointed();
static DelormeGuide DelormeGuide::basket_handle();
static DelormeGuide DelormeGuide::composite();
static DelormeGuide DelormeGuide::barrel_vault();
static DelormeGuide DelormeGuide::dome();
```

| Parameter | Default | Description |
| --- | --- | --- |
| `lines` | `{ArchLine::semicircle(6000)}` | Every arch's middle line; a composite roof has two |
| `plan`, `arches`, `spacing` | `PARALLEL`, `9`, `650` | Arches side by side along y, or `RADIAL` meridians of a dome; how many; 2 *pieds* between them |
| `curved`, `plies` | `true`, `2` | Boards sawn to the curve or straight chords; plies side by side |
| `board_length`, `board_depth`, `board_thickness` | `1299`, `217`, `27` | 4 *pieds*, 8 *pouces*, 1 *pouce* |
| `lierne_bays`, `lierne_section`, `lierne_overhang` | `1`, `{108, 27}`, `40` | Bays a lierne crosses, its section along the arch and through its depth, beyond its last keys |
| `key`, `pin_radius` | `{217, 68, 27}`, `7` | A key along the arch's depth, along the arch and along the lierne; the pegs |
| `plate_section`, `plate_overhang` | `{325, 244}`, `300` | The wall plate across and up, beyond the last arches |

---

## Semicircular Roof {#delorme_semicircular}

His ordinary roof (f. 6v–10): a semicircle of 6 m on arches 2 *pieds* (650 mm) apart, nine in his roof and a bay of four here, two plies of boards 4 *pieds* × 8 *pouces* × 1 *pouce* (1299 × 217 × 27 mm) sawn to the curve, the plies' joints half a board apart, every end cut towards the arch's centre.

<div class="wood-pair-grid">
  <img src="templates_delorme_1_roofs_semicircular.webp" alt="semicircular, curved boards">
  <img src="templates_delorme_1_roofs_semicircular_flat.webp" alt="semicircular, flat boards">
</div>

---

## Pointed Roof {#delorme_pointed}

The *tiers-point* (f. 21): two arcs of 4.5 m, three quarters of the span, from centres on the springing line, meeting at the apex; three plies, each half laid from its own springing, every apex board sawn to end on the plumb plane through the apex: each of its arcs stops where it meets that plane, so the board needs no cut after.

<div class="wood-pair-grid">
  <img src="templates_delorme_1_roofs_pointed.webp" alt="pointed, curved boards">
  <img src="templates_delorme_1_roofs_pointed_flat.webp" alt="pointed, flat boards">
</div>

---

## Basket-Handle Ceiling {#delorme_basket_handle}

The *anse de panier* (f. 23v), after the hall ceiling at Limours: three arcs, the side ones turning 60°, a span of 6 m rising 2 m; boards cross from one arc to the next without a break.

<div class="wood-pair-grid">
  <img src="templates_delorme_1_roofs_basket_handle.webp" alt="basket handle, curved boards">
  <img src="templates_delorme_1_roofs_basket_handle_flat.webp" alt="basket handle, flat boards">
</div>

---

## Composite Section {#delorme_composite}

The composite section (f. 21v–23v): a semicircle inside an equilateral pointed roof, both on one wide wall plate, the attic floor (*galetas*) between them; each arch its own plies, liernes and keys.

<div class="wood-pair-grid">
  <img src="templates_delorme_1_roofs_composite.webp" alt="composite, curved boards">
  <img src="templates_delorme_1_roofs_composite_flat.webp" alt="composite, flat boards">
</div>

---

## Barrel Vault {#delorme_barrel_vault}

The semicircle of 6 m as a long barrel (f. 6v–10), ten arches 2 *pieds* apart in three plies of boards, the joints of each ply a third of a board from the next's, the liernes crossing one bay each in the checkerboard along the whole barrel.

<div class="wood-pair-grid">
  <img src="templates_delorme_1_roofs_barrel_vault.webp" alt="Barrel vault, curved boards">
  <img src="templates_delorme_1_roofs_barrel_vault_flat.webp" alt="Barrel vault, flat boards">
</div>

---

## Dome {#delorme_dome}

The dome (f. 32–33v): meridians of 4 m radius up to an open crown of 1.2 m, sixteen in the preset and eight here, each foot on a straight plate of a ring; the liernes are chords between neighbouring meridians, keyed on both, every other bay in a row and the bays between in the next.

<div class="wood-pair-grid">
  <img src="templates_delorme_1_roofs_dome.webp" alt="dome, curved boards">
  <img src="templates_delorme_1_roofs_dome_flat.webp" alt="dome, flat boards">
</div>

---

## Example {#delorme_example}

Every roof is shown twice, curved and with `curved` off, as a short bay of four arches, the barrel vault with ten and the dome with eight meridians, so every board, lierne, key and pin reads; the presets keep Delorme's own counts.


\include{lineno} templates_delorme_1_roofs.cpp
