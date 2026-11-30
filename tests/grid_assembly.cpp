#include "tests/template_checks.h"
#include "src/templates/grid/grid.h"

/// The assemblies of the grid template: every piece goes in without a clash, nothing locked, every solid closed.
int main() {

    // section-active grid systems: haunched cantilevers, Gerber step-hinges, concentric grillage, mushroom & waffle drop-panel slabs, and umbrella slabs
    const wood_grid::Grid haunched_grid(wood_grid::Plan::cantilever_hall(), wood_grid::Framing::haunched_cantilever(), "haunched_cantilever");
    check_template(haunched_grid, haunched_grid.elements().size());
    const wood_grid::Grid gerber_grid(wood_grid::Plan::gerber_hall(), wood_grid::Framing::gerber_hall(), "gerber_hall");
    check_template(gerber_grid, gerber_grid.elements().size());
    const wood_grid::Grid concentric_grid(wood_grid::Plan::concentric_floor(), wood_grid::Framing::concentric_floor(), "concentric_lantern");
    check_template(concentric_grid, concentric_grid.elements().size());
    const wood_grid::Grid mushroom_grid(wood_grid::Plan::mushroom_floor(), wood_grid::Framing::mushroom_drop_slab(), "mushroom_drop_slab");
    check_template(mushroom_grid, mushroom_grid.elements().size());
    const wood_grid::Grid waffle_grid(wood_grid::Plan::waffle_floor(), wood_grid::Framing::waffle_coffered_slab(), "waffle_coffered_slab");
    check_template(waffle_grid, waffle_grid.elements().size());
    const wood_grid::Grid diag_waffle_grid(wood_grid::Plan::diagonal_waffle_floor(), wood_grid::Framing::diagonal_waffle_slab(), "diagonal_waffle_slab");
    check_template(diag_waffle_grid, diag_waffle_grid.elements().size());
    const wood_grid::Grid umbrella_grid(wood_grid::Stack::umbrella_canopies(), "umbrella_canopies");
    check_template(umbrella_grid, umbrella_grid.elements().size());

    std::cout << "grid_assembly: passed" << std::endl;
    return 0;
}
