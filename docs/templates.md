# Templates {#templates}

Each family is a repository of its own, [template_&lt;name&gt;](https://github.com/petrasvestartas?tab=repositories&q=template_),
held by wood as a submodule under `templates/`: its code, examples and tests live there, its page here.

<div class="wood-card-grid cols-4">
  <a class="wood-card" href="templates_shells.html" data-repo="template_translation_shells">
    <img src="card_shells.gif" alt="Shells">
    <span class="wood-card-title">Shells</span>
  </a>
  <a class="wood-card" href="templates_loft_panels.html" data-repo="template_loft_panels">
    <img src="card_loft_panels.gif" alt="Loft Panels">
    <span class="wood-card-title">Loft Panels</span>
  </a>
  <a class="wood-card" href="templates_folding.html" data-repo="template_folding_flat">
    <img src="card_folding.gif" alt="Folding Flat">
    <span class="wood-card-title">Folding Flat</span>
  </a>
  <a class="wood-card" href="templates_cylindrical_folding.html" data-repo="template_folding_cylindrical">
    <img src="card_cylindrical_folding.gif" alt="Folding Cylindrical">
    <span class="wood-card-title">Folding Cylindrical</span>
  </a>
  <a class="wood-card" href="templates_developable_folding.html" data-repo="template_folding_developable">
    <img src="card_developable_folding.gif" alt="Folding Developable">
    <span class="wood-card-title">Folding Developable</span>
  </a>
  <a class="wood-card" href="templates_chevron.html" data-repo="template_chevron">
    <img src="card_chevron.gif" alt="Chevron">
    <span class="wood-card-title">Chevron</span>
  </a>
  <a class="wood-card" href="templates_cross.html" data-repo="template_cross">
    <img src="card_cross.gif" alt="Cross">
    <span class="wood-card-title">Cross</span>
  </a>
  <a class="wood-card" href="templates_module.html" data-repo="template_module">
    <img src="card_module.gif" alt="Module">
    <span class="wood-card-title">Module</span>
  </a>
  <a class="wood-card" href="templates_reciprocal.html" data-repo="template_reciprocal">
    <img src="card_reciprocal.gif" alt="Reciprocal">
    <span class="wood-card-title">Reciprocal</span>
  </a>
  <a class="wood-card" href="templates_grid.html" data-repo="template_grid">
    <img src="card_grid.gif" alt="Grid">
    <span class="wood-card-title">Grid</span>
  </a>
  <a class="wood-card" href="templates_frame.html" data-repo="template_frame">
    <img src="card_frame.gif" alt="Frame">
    <span class="wood-card-title">Frame</span>
  </a>
  <a class="wood-card" href="templates_floor.html" data-repo="template_floor">
    <img src="card_floor.gif" alt="Vaulted Floor">
    <span class="wood-card-title">Vaulted Floor</span>
  </a>
  <a class="wood-card" href="templates_timber_floor.html" data-repo="template_floor">
    <img src="card_timber_floor.gif" alt="Flat Floors">
    <span class="wood-card-title">Flat Floors</span>
  </a>
  <a class="wood-card" href="templates_truss.html" data-repo="template_truss">
    <img src="card_truss.gif" alt="Truss">
    <span class="wood-card-title">Truss</span>
  </a>
  <a class="wood-card" href="templates_vault.html" data-repo="template_vault">
    <img src="card_vault.gif" alt="Vault">
    <span class="wood-card-title">Vault</span>
  </a>
  <a class="wood-card" href="templates_tiling.html" data-repo="template_tiling">
    <img src="card_tiling.gif" alt="Tiling">
    <span class="wood-card-title">Tiling</span>
  </a>
  <a class="wood-card" href="templates_plaited.html" data-repo="template_plaited">
    <img src="card_plaited.gif" alt="Plaited">
    <span class="wood-card-title">Plaited</span>
  </a>
  <a class="wood-card" href="templates_vidy.html" data-repo="template_vidy">
    <img src="card_vidy.gif" alt="Vidy">
    <span class="wood-card-title">Vidy</span>
  </a>
  <a class="wood-card" href="templates_delorme.html" data-repo="template_delorme">
    <img src="card_delorme.gif" alt="Delorme">
    <span class="wood-card-title">Delorme</span>
  </a>
</div>

## How the Templates Depend on wood {#templates_dependencies}

Each template is a repository of its own, `template_<name>`, built on wood the way wood is built on laika. The arrows point
from what a library builds on to what builds on it:

```mermaid
flowchart LR
  laika["laika_cpp<br/>geometry kernel"] --> wood["wood<br/>joinery and elements"]
  wood --> chevron["template_chevron"]
  chevron --> reciprocal["template_reciprocal"]
  reciprocal --> plaited["template_plaited"]
  wood --> cross["template_cross"]
  cross --> module["template_module"]
  wood --> folding_flat["template_folding_flat"]
  folding_flat --> vidy["template_vidy"]
  wood --> others["the other twelve templates<br/>each on wood alone"]
```

- **A template builds on wood.** Its `CMakeLists.txt` takes wood from `WOOD_LOCAL`, else from `../wood` beside the template,
  else a clone of wood main (without wood's own template submodules), and builds only `wood_core` from it. wood takes laika the
  same way (`LAIKA_CPP_LOCAL`, a checkout beside it, or laika main). A template therefore always builds against the newest wood.
- **A template can build on another template.** Plaited builds on reciprocal, which builds on chevron; module builds on cross;
  vidy builds on folding_flat. Each is taken from `../template_<name>` beside it, else from its main, and brings the
  templates it needs itself.
- **Code two templates share stays in wood**, never copied: `src/templates/` holds `template_chamfer`, `development`,
  `fold_unfolding`, `cavity_border`, `module_contact` and `vidy_joint_kernel`, and `tests/template_checks.h` the checks
  every template's assembly test runs.
- **wood holds the templates the other way, pinned.** wood keeps every template as a submodule under `templates/<name>`, at
  one commit, so these pages show code that was built and run. wood builds every checked-out template with its examples and
  tests, after the ones it builds on. Its workflow `update-templates.yml` moves each pointer, daily or on request, to the
  newest commit on that template's main whose CI passed, never backwards and never onto a failed commit.
- **Each side is checked.** A template's CI builds it, runs its tests and every example on Linux, macOS and Windows against
  wood main. wood's CI runs the tests of the templates it pins. The light beside each card above is the template's last CI
  run on main: green when it passed, red otherwise.

| Template | Builds on |
| --- | --- |
| [template_chevron](https://github.com/petrasvestartas/template_chevron) | wood |
| [template_reciprocal](https://github.com/petrasvestartas/template_reciprocal) | template_chevron |
| [template_plaited](https://github.com/petrasvestartas/template_plaited) | template_reciprocal |
| [template_cross](https://github.com/petrasvestartas/template_cross) | wood |
| [template_module](https://github.com/petrasvestartas/template_module) | template_cross |
| [template_folding_flat](https://github.com/petrasvestartas/template_folding_flat) | wood |
| [template_vidy](https://github.com/petrasvestartas/template_vidy) | template_folding_flat |
| [template_folding_cylindrical](https://github.com/petrasvestartas/template_folding_cylindrical), [template_folding_developable](https://github.com/petrasvestartas/template_folding_developable), [template_floor](https://github.com/petrasvestartas/template_floor), [template_frame](https://github.com/petrasvestartas/template_frame), [template_grid](https://github.com/petrasvestartas/template_grid), [template_truss](https://github.com/petrasvestartas/template_truss), [template_vault](https://github.com/petrasvestartas/template_vault), [template_tiling](https://github.com/petrasvestartas/template_tiling), [template_loft_panels](https://github.com/petrasvestartas/template_loft_panels), [template_translation_shells](https://github.com/petrasvestartas/template_translation_shells), [template_delorme](https://github.com/petrasvestartas/template_delorme) | wood |

To work on one template alone:

```bash
git clone https://github.com/petrasvestartas/template_floor.git
cd template_floor
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 6
ctest --test-dir build --output-on-failure
```

<div style="display:none">
- @subpage templates_shells
- @subpage templates_loft_panels
- @subpage templates_folding
- @subpage templates_cylindrical_folding
- @subpage templates_developable_folding
- @subpage templates_chevron
- @subpage templates_cross
- @subpage templates_module
- @subpage templates_reciprocal
- @subpage templates_grid
- @subpage templates_frame
- @subpage templates_floor
- @subpage templates_timber_floor
- @subpage templates_truss
- @subpage templates_vault
- @subpage templates_tiling
- @subpage templates_plaited
- @subpage templates_vidy
- @subpage templates_delorme
</div>
