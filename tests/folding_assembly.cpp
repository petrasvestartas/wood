#include "tests/template_checks.h"
#include "src/templates/folding/counter_fold.h"
#include "src/templates/folding/folded_frame.h"

/// The assemblies of the folding template: every piece goes in without a clash, nothing locked, every solid closed.
int main() {

    check_template(wood_folding::CounterFold(wood_folding::CounterFoldGuide::elevated_fold()), 4);

    // a folded frame: four rows along its bays, one after another from one foot over the crown to the other
    const wood_folding::FoldedFrame frame;
    check_template(frame, 4);
    const std::vector<ModuleMove> along = ModuleSequence(frame, frame.assemblies[0]).modules().back().moves;
    for (size_t i = 0; i < along.size(); i++)
        check(along[i].piece == fmt::format("row_{}", i) && along[i].wave == i, "folded frame: the rows go in one by one from foot to foot");

    std::cout << "folding_assembly: passed" << std::endl;
    return 0;
}
