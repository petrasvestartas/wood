#include "tests/template_checks.h"
#include "src/templates/cross/vda_mesh.h"

/// The assemblies of the cross template: every piece goes in without a clash, nothing locked, every solid closed.
int main() {

    // the connectors turned along the slides: every plate, its connectors to the plates after it on it, onto all of its own at once
    check_template(wood_cross::VdaMesh(wood_cross::VdaMeshGuide::dome_assembly()), 15);

    std::cout << "cross_assembly: passed" << std::endl;
    return 0;
}
