#include "tests/template_checks.h"
#include "src/templates/developable_folding/crease_quadrants.h"
#include "src/templates/developable_folding/curved_crease_tube.h"
#include "src/templates/developable_folding/curved_crease_unfolding.h"
#include "src/templates/developable_folding/curved_fold.h"
#include "src/templates/developable_folding/curved_miura.h"
#include "src/templates/developable_folding/space_curve_fold.h"

/// The assemblies of the developable folding template: every piece goes in without a clash, nothing locked, every solid closed.
int main() {

    // curved-crease unfolding: target mitered vault, closed flat-packed stack (w = 0), level crown and four crease quadrants
    wood_developable_folding::CurvedCreaseUnfoldingGuide ccu = wood_developable_folding::CurvedCreaseUnfoldingGuide::monoclastic();
    ccu.planes = wood_developable_folding::CurvedCreaseUnfoldingGuide::vault(Point(0.0, 0.0, 0.0), Vector(0.0, 1.0, 0.0), Vector(1.0, 0.0, 0.0), 8, 450.0, 60.0);
    const wood_developable_folding::CurvedCreaseUnfolding unfolded(ccu);
    check(unfolded.distortion() < 1e-4 && unfolded.drift() < 1e-3, "ccu: zero distortion and floor drift on synclastic vault");
    check(unfolded.get_contacts().size() == 7, "ccu: 7 shared miter contacts across 8 plates");
    const std::shared_ptr<FaceCurvedElement> folded_plate = unfolded.get_element_by_name<FaceCurvedElement>("plate_4");
    const Development flat_dev(*folded_plate, 48);
    check(flat_dev.piece && flat_dev.piece->element_geometry_brep().is_solid(), "ccu unfold: flat piece is a closed 6-patch BRep solid");
    check(std::abs(flat_dev.thickness - 30.0) < 1e-3, "ccu unfold: flat piece preserves 30 mm thickness");
    check(std::abs(flat_dev.bevel_a - 30.0 / std::tan(55.0 * Tolerance::TO_RADIANS)) < 0.1, "ccu unfold: flat piece preserves t * cot(alpha) miter bevel");
    check(flat_dev.distortion < 1e-4, "ccu unfold: sector-angle unfolding has zero distortion");
    check_template(unfolded, 4);

    wood_developable_folding::CurvedCreaseUnfoldingGuide stack = ccu;
    stack.deployments = {0.0};
    const wood_developable_folding::CurvedCreaseUnfolding closed_stack(stack, "closed_stack");
    check(closed_stack.distortion() < 1e-4, "ccu closed: planar strips remain developable");
    double min_stack_y = std::numeric_limits<double>::infinity();
    double max_stack_y = -std::numeric_limits<double>::infinity();
    for (size_t i = 0; i < 8; i++) {
        const std::shared_ptr<FaceCurvedElement> plate = closed_stack.get_element_by_name<FaceCurvedElement>(fmt::format("plate_{}", i));
        check(plate && plate->element_geometry_brep().is_solid(), "ccu closed: every flat-packed plate is a closed solid");
        for (const Point& corner : plate->aabb().corners()) {
            min_stack_y = std::min(min_stack_y, corner[1]);
            max_stack_y = std::max(max_stack_y, corner[1]);
        }
    }
    check(std::abs((max_stack_y - min_stack_y) - 8.0 * 30.0) < 1.0, "ccu closed: flat-folded stack thickness equals n * t (240 mm)");
    check_template(closed_stack, 8);

    // without thickness: the strips, creases and crease pattern alone, no plate, the same development
    wood_developable_folding::CurvedCreaseUnfoldingGuide bare = ccu;
    bare.thickness = 0.0;
    const wood_developable_folding::CurvedCreaseUnfolding surfaces(bare, "surfaces");
    check(surfaces.elements().size() == 0 && surfaces.assemblies.empty(), "ccu thickness 0: no plate is made");
    check(surfaces.distortion() == unfolded.distortion() && surfaces.drift() == unfolded.drift(), "ccu thickness 0: the same strips as with plates");

    const wood_developable_folding::CurvedCreaseUnfolding leaned(wood_developable_folding::CurvedCreaseUnfoldingGuide::level_crown());
    check(leaned.distortion() < 1e-4 && leaned.get_contacts().size() == 5, "ccu leaning: developable with 5 miter contacts");

    const wood_developable_folding::CreaseQuadrants quadrants(wood_developable_folding::CreaseQuadrantsGuide::arc_crease());
    const std::array<double, 4>& sums = quadrants.sector_sums();
    check(std::abs(sums[0] - 2.0 * Tolerance::PI) < 1e-6 && std::abs(sums[2] - 2.0 * Tolerance::PI) < 1e-6, "quadrants: Q1 and Q3 sum to 2*pi");
    check(sums[1] < 2.0 * Tolerance::PI - 1e-3 && sums[3] > 2.0 * Tolerance::PI + 1e-3, "quadrants: Q2 synclastic (< 2*pi) and Q4 anticlastic (> 2*pi)");

    wood_developable_folding::CurvedCreaseTubeGuide tubes = wood_developable_folding::CurvedCreaseTubeGuide::cellular_vault();
    tubes.tubes = 4;
    check_template(wood_developable_folding::CurvedCreaseTube(tubes), 4);
    wood_developable_folding::CurvedCreaseTubeGuide deployed = tubes;
    deployed.tubes = 2;
    deployed.deployments = {0.45};
    const wood_developable_folding::CurvedCreaseTube tube_check(deployed, "tube_check");
    check(tube_check.distortion() < 1e-3 && tube_check.min_speed() > 0.1, "tachi tube: rigid 1-DOF space-curve deployment stays developable");

    check_template(wood_developable_folding::CurvedFold(), 12);

    // a fold along a space curve: planar quads, flat-foldable vertices, one opening along the crease, its plates put in one by one
    wood_developable_folding::SpaceCurveFoldGuide arc = wood_developable_folding::SpaceCurveFoldGuide::helix_fold();
    arc.curve = wood_developable_folding::SpaceCurveFoldGuide::helix(2000.0, 3000.0, 0.4, 8);
    const wood_developable_folding::SpaceCurveFold fold(arc);
    const wood_developable_folding::FoldMeasures& folded = fold.measures();
    check(folded.planarity < 1e-9 && folded.kawasaki < 1e-9 && folded.developability < 1e-9, "space curve fold: planar quads, developable and flat-foldable vertices");
    check(std::abs(folded.openings[0] - arc.angle) < 1e-9 && std::abs(folded.openings[1] - arc.angle) < 1e-9, "space curve fold: one opening along the crease");
    check_template(fold, 16);
    const wood_developable_folding::SpaceCurveFold zigzag(wood_developable_folding::SpaceCurveFoldGuide::zigzag_fold(), "zigzag");
    check(zigzag.measures().openings[0] < 0.021 * arc.angle && zigzag.measures().crossings == 0 && zigzag.measures().stretch < 1e-6, "space curve fold: the zig-zag folds flat, every edge kept, no quads crossing");

    // the smooth fold: every arm one curved plate, its development exact, both put in one after the other
    wood_developable_folding::SpaceCurveFoldGuide smooth = wood_developable_folding::SpaceCurveFoldGuide::smooth_helix_fold();
    smooth.curve = wood_developable_folding::SpaceCurveFoldGuide::helix(2000.0, 3000.0, 0.4, 48);
    smooth.deployments = {1.0};
    const wood_developable_folding::SpaceCurveFold curved(smooth, "smooth_fold");
    check(curved.measures().distortion < 1e-3 && curved.get_elements<FaceCurvedElement>().size() == 2, "smooth space curve fold: two curved plates that develop flat");
    check_template(curved, 2);
    check(wood_developable_folding::SpaceCurveFold(wood_developable_folding::SpaceCurveFoldGuide::smooth_helix_fold(), "smooth_stages").measures().crossings == 0, "smooth space curve fold: no quads crossing down to 6 degrees");

    // a Miura-ori along the curve: the same checks over four strips, its plates put in one by one
    wood_developable_folding::CurvedMiuraGuide strips = wood_developable_folding::CurvedMiuraGuide::helix_miura();
    strips.curve = arc.curve;
    strips.strips = 4;
    strips.deployments = {1.0, 0.5};
    const wood_developable_folding::CurvedMiura miura(strips);
    const wood_developable_folding::FoldMeasures& tessellated = miura.measures();
    check(tessellated.planarity < 1e-9 && tessellated.kawasaki < 1e-9 && tessellated.developability < 1e-9 && tessellated.stretch < 1e-6, "curved miura: planar quads, flat-foldable vertices, every edge kept");
    check(std::abs(tessellated.openings[0] - 0.5 * strips.angle) < 1e-9 && std::abs(tessellated.openings[1] - strips.angle) < 1e-9, "curved miura: every crease at the stage's opening");
    check_template(miura, 32);

    // the other presets as bare quads: planar, flat-foldable and crossing nowhere
    wood_developable_folding::SpaceCurveFoldGuide wave = wood_developable_folding::SpaceCurveFoldGuide::wave_fold();
    wave.thickness = 0.0;
    wood_developable_folding::CurvedMiuraGuide wavy = wood_developable_folding::CurvedMiuraGuide::wave_miura();
    wavy.thickness = 0.0;
    for (const wood_developable_folding::FoldMeasures& preset : {wood_developable_folding::SpaceCurveFold(wave).measures(), wood_developable_folding::CurvedMiura(wavy).measures(), wood_developable_folding::CurvedMiura(wood_developable_folding::CurvedMiuraGuide::zigzag_miura()).measures()})
        check(preset.planarity < 1e-9 && preset.kawasaki < 1e-9 && preset.crossings == 0, "space curve presets: planar, flat-foldable, no quads crossing");

    std::cout << "developable_folding_assembly: passed" << std::endl;
    return 0;
}
