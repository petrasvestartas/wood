#include "tests/template_checks.h"
#include "src/templates/frame/frame.h"

/// The assemblies of the frame template: every piece goes in without a clash, nothing locked, every solid closed.
int main() {

    // section-active frame systems: gable 3-hinged portal, articulated T-frame, tiered clerestory, concentric Vierendeel, and crosswise box frames
    const wood_frame::Frame gable_frame(wood_frame::FrameGuide(wood_frame::ThreeHingedGable{}), "three_hinged_gable");
    check_template(gable_frame, gable_frame.elements().size());
    const wood_frame::Frame t_frame(wood_frame::FrameGuide(wood_frame::ArticulatedTFrame{}), "cantilever_t_frame");
    check_template(t_frame, t_frame.elements().size());
    const wood_frame::Frame tiered_frame(wood_frame::FrameGuide(wood_frame::TieredClerestoryHall{}), "tiered_clerestory_hall");
    check_template(tiered_frame, tiered_frame.elements().size());
    const wood_frame::Frame vierendeel_frame(wood_frame::FrameGuide(wood_frame::ConcentricVierendeelGrid{}), "concentric_vierendeel_grid");
    check_template(vierendeel_frame, vierendeel_frame.elements().size());
    const wood_frame::Frame box_frame(wood_frame::FrameGuide(wood_frame::CrosswiseStackedBoxes{}), "crosswise_stacked_boxes");
    check_template(box_frame, box_frame.elements().size());

    std::cout << "frame_assembly: passed" << std::endl;
    return 0;
}
