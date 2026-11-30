#include "tests/template_checks.h"
#include "src/templates/plaited/plaited.h"

/// The assemblies of the plaited template: every piece goes in without a clash, nothing locked, every solid closed.
int main() {

    check_template(wood_plaited::PlaitedStereotomy(wood_plaited::flat_quad_mesh(3600.0, 3600.0, 6, 6, 0.0, 220.0), wood_plaited::PlaitedPattern::Abeille, 220.0, 0.48), 36);

    std::cout << "plaited_assembly: passed" << std::endl;
    return 0;
}
