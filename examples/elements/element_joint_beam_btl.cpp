#include "wood_session.h"
#include "wood_btl.h"
#include "wood_joint_library.h"

using namespace laika_cpp;
using namespace wood_session;

/// BTLx 2.2 and BTL 10.6 CNC export of a stopped dovetail half-lap beam joint, drawn as exact machined BReps with sharp male dovetail flanks, Ø16 mm cylindrical female corner reliefs, and 3D CNC toolpaths.
int main() {

    WoodSession scene("element_joint_beam_btl");

    const std::vector<std::shared_ptr<EdgeStraightElement>> members =
        library_members("stopped_dovetail_half_lap", true, Point(0.0, 0.0, 0.0));
    for (const std::shared_ptr<EdgeStraightElement>& member : members) {
        scene.add(member);
    }

    const std::shared_ptr<JointBeamElement> joint =
        JointBeamElement::from_library("stopped_dovetail_half_lap", *members[0], *members[1]);
    scene.add(joint);
    scene.add_interaction(joint, members[0], joint->interaction(0));
    scene.add_interaction(joint, members[1], joint->interaction(1));

    scene.btlx_dump(btlx_path("element_joint_beam_btl"));
    scene.btl_dump(btl_path("element_joint_beam_btl"));

    const WoodBtl btl(scene);
    WoodSession machined = btl.machined_session();
    if (const std::shared_ptr<Element> male =
            machined.get_element_by_name<Element>(members[0]->name)) {
        male->place(Xform::translation(0.0, 0.0, 160.0));
    }
    btl.add_toolpaths_to_session(machined, true);
    std::cout << machined << std::endl;
    machined.pb_dump(pb_path("live"));
    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
element_joint_beam_btl: exports a stopped beam dovetail half-lap T-joint to BTLx 2.2 (.btlx) and BTL 10.6 (.btl), then reconstructs the post-CNC exact BReps with sharp male dovetail flanks, Ø16 mm cylindrical female corner reliefs, and 3D CNC toolpaths.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_joint_beam_btl --parallel 6 && ./build/element_joint_beam_btl && ../bash/publish-scene.sh --target element_joint_beam_btl

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
