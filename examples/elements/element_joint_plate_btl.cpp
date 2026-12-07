#include "wood_session.h"
#include "wood_btl.h"

using namespace laika_cpp;
using namespace wood_session;

/// BTLx 2.2 and BTL 10.6 CNC export of orthogonal (3-axis) and 60-degree (5-axis) plate tenon joints, drawn as exact machined BReps with cylindrical female dogbone reliefs and 3D CNC toolpaths.
int main() {

    WoodSession scene("element_joint_plate_btl");

    for (const double angle : {90.0, 60.0}) {
        const std::shared_ptr<TreeNode> group = scene.add_group(fmt::format("angle_{:g}", angle));
        const std::array<std::shared_ptr<FacePlanarElement>, 2> pair =
            FacePlanarElement::pair_top_side(angle);
        const std::shared_ptr<FacePlanarElement> base = pair[0];
        const std::shared_ptr<FacePlanarElement> upright = pair[1];
        for (const std::shared_ptr<FacePlanarElement>& plate : pair) {
            plate->place(Xform::translation(0.0, angle == 90.0 ? 0.0 : 500.0, 0.0));
            plate->name = fmt::format("{}_{:g}", plate->name, angle);
            scene.add(plate, group);
        }

        const std::shared_ptr<InteractionContactFace> contact =
            scene.compute_face_contact(base, upright);
        const std::shared_ptr<JointPlateElement> joint = JointPlateElement::top_side_three_tenons();
        joint->orient(contact, {base, upright});
        joint->name = fmt::format("{}_{:g}", joint->name, angle);
        scene.add(joint, group);
        scene.add_interaction(joint, upright, joint->interaction(0));
        scene.add_interaction(joint, base, joint->interaction(1));
    }

    scene.btlx_dump(btlx_path("element_joint_plate_btl"));
    scene.btl_dump(btl_path("element_joint_plate_btl"));

    const WoodBtl btl(scene);
    WoodSession machined = btl.machined_session();
    if (const std::shared_ptr<Element> up90 = machined.get_element_by_name<Element>("upright_90")) {
        up90->place(Xform::translation(0.0, 0.0, 140.0));
    }
    if (const std::shared_ptr<Element> up60 = machined.get_element_by_name<Element>("upright_60")) {
        const double tilt = 30.0 * Tolerance::PI / 180.0;
        up60->place(Xform::translation(140.0 * std::tan(tilt), 0.0, 140.0));
    }
    btl.add_toolpaths_to_session(machined, true);
    std::cout << machined << std::endl;
    machined.pb_dump(pb_path("live"));
    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
element_joint_plate_btl: exports orthogonal (3-axis) and 60-degree leaning (5-axis DualContour) plate tenon joints to BTLx 2.2 (.btlx) and BTL 10.6 (.btl), then reconstructs the post-CNC exact BReps with sharp male tenons, smooth Ø10 mm cylindrical female dogbone reliefs, and 3D CNC toolpaths.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_joint_plate_btl --parallel 6 && ./build/element_joint_plate_btl && ../bash/publish-scene.sh --target element_joint_plate_btl

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
