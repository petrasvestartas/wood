#include "wood_session.h"
#include "wood_element_geometry.h"
#include "wood_assembly_sequence.h"
#include "src/templates/truss/carpentry_truss.h"

using namespace laika_cpp;
using namespace wood_session;

/// Throws with the message when the condition fails.
static void check(bool ok, const std::string& message) {

    if (!ok)
        throw std::runtime_error(message);
}

/// The volume two members' cut solids share.
static double shared(const Element& a, const Element& b) {

    const Mesh common = solid_boolean(a.model_geometry_mesh(), b.model_geometry_mesh(), SolidOperation::intersect);
    return common.number_of_faces() == 0 ? 0.0 : compute_volume(common);
}

/// The guide as a pin-jointed truss: a level Pratt bridge's diagonals and a level Howe's verticals (not its end posts) pull
/// under the deck load, a king post truss's tie and post pull and its rafters and struts never do under the roof load.
static void forces() {

    for (const std::pair<std::string, wood_truss::TrussGuide>& truss : std::vector<std::pair<std::string, wood_truss::TrussGuide>>{
             {"pratt", wood_truss::TrussGuide(wood_truss::PrattBridge{})}, {"howe", wood_truss::TrussGuide(wood_truss::HoweFlat{})}}) {
        for (const wood_truss::TrussBar& bar : truss.second.bars()) {
            if (bar.chord)
                continue;
            const bool vertical = std::abs(bar.end[0] - bar.start[0]) < 1.0;
            if (truss.first == "pratt" && !vertical)
                check(bar.force > 1e-6, fmt::format("forces: a pratt diagonal (web {}) pulls, not {:.3f}", bar.member, bar.force));
            // the end posts over the supports carry the reactions down: they push
            const bool end_post = std::abs(bar.start[0]) < 1.0 || std::abs(bar.start[0] - 12000.0) < 1.0;
            if (truss.first == "howe" && vertical && !end_post)
                check(bar.force > -1e-6, fmt::format("forces: a howe vertical (web {}) pulls, not {:.3f}", bar.member, bar.force));
        }
    }

    const wood_truss::TrussGuide king(wood_truss::KingPost{});
    for (const wood_truss::TrussBar& bar : king.bars()) {
        const bool level = std::abs(bar.end[2] - bar.start[2]) < 1.0;
        const bool vertical = std::abs(bar.end[0] - bar.start[0]) < 1.0;
        const std::string what = bar.chord ? (level ? "tie" : "rafter") : (vertical ? "post" : "strut");
        const bool pulls = what == "tie" || what == "post";
        check(pulls ? bar.force > 1e-6 : bar.force < 1e-6, fmt::format("forces: the king post truss's {} {}, {:.3f}", what, pulls ? "pulls" : "never pulls", bar.force));
    }
}

/// The king post truss comes apart: the tie stays, the king post comes up out of its mortise, every other member out across the plane.
static void king_post() {

    const wood_truss::CarpentryTruss truss(wood_truss::TrussGuide(wood_truss::KingPostCarpentry{}));
    check(truss.get_elements<JointBeamElement>().size() == 9, fmt::format("king_post: 9 joints, not {}", truss.get_elements<JointBeamElement>().size()));

    // mirror images cut alike: a sliver the booleans leave on one side shows as extra faces
    for (const std::array<std::string, 2>& pair : std::vector<std::array<std::string, 2>>{{"chord_1_0", "chord_1_1"}, {"web_1", "web_2"}}) {
        const int left = truss.get_element_by_name<EdgeStraightElement>(pair[0])->model_geometry_brep().face_count();
        const int right = truss.get_element_by_name<EdgeStraightElement>(pair[1])->model_geometry_brep().face_count();
        check(left == right, fmt::format("king_post: {} has {} faces, its mirror {} has {}", pair[0], left, pair[1], right));
    }

    const AssemblySequence sequence(truss, "chord_0_0");
    check(sequence.locked().empty() && sequence.steps().size() == 6, fmt::format("king_post: every member placed\n{}", sequence.str()));
    check(sequence.steps()[1].element == "web_0" && sequence.steps()[1].insertion.dot(Vector(0.0, 0.0, -1.0)) > 0.999, "king_post: the king post goes in second, down into its mortise");

    const std::vector<std::shared_ptr<EdgeStraightElement>> members = truss.get_elements<EdgeStraightElement>();
    for (size_t i = 0; i < members.size(); i++)
        for (size_t j = i + 1; j < members.size(); j++)
            check(shared(*members[i], *members[j]) < 1.0, fmt::format("king_post: {} and {} share wood", members[i]->name, members[j]->name));
}

int main() {

    forces();
    king_post();
    std::cout << "truss_assembly: truss forces signed, the king post truss taken apart" << std::endl;
    return 0;
}
