#include "tests/template_checks.h"
#include "src/templates/vidy/vidy.h"

/// The assemblies of the vidy template: every piece goes in without a clash, nothing locked, every solid closed.
int main() {

    // a pavilion of two rows: a row's two walls of plates, its roof lowered on them, then the next row's
    const wood_vidy::VidyPavilion pavilion(wood_vidy::VidyGuide(2));
    check_template(pavilion, 6);
    const std::vector<ModuleMove> rows = ModuleSequence(pavilion, pavilion.assemblies[0]).modules().back().moves;
    check(rows[2].piece == "roof_0" && rows[5].piece == "roof_1", "vidy: a row's roof goes on after its walls, before the next row's");
    check(rows[2].insertion.dot(Vector::z_axis()) < -0.999, "vidy: the roof is lowered on the walls");

    std::cout << "vidy_assembly: passed" << std::endl;
    return 0;
}
