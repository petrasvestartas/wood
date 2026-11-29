#include "wood_session.h"
#include "wood_brep_drill.h"
#include "src/templates/loft_panels/loft_panels.h"

using namespace laika_cpp;
using namespace wood_session;

/// Throws with the message when the condition fails.
static void check(bool ok, const std::string& message) {

    if (!ok)
        throw std::runtime_error(message);
}

/// The length of a pin inside a member's stock.
static double length_inside(const Element& member, const Line& pin) {

    double length = 0.0;
    for (const std::array<double, 2>& stretch : inside_stretches(member.element_geometry_mesh(), pin))
        length += std::max(0.0, std::min(stretch[1], pin.length()) - std::max(stretch[0], 0.0));

    return length;
}

/// An icosahedron of edge about 1000, its corners pushed out or in by up to 12 %, offset 80 inwards: five panels at every
/// corner, none alike, so neighbouring walls end apart on the offset.
static wood_loft_panels::LoftPanelsGuide icosahedron() {

    const double phi = 0.5 * (1.0 + std::sqrt(5.0));
    std::vector<Point> corners;
    for (const std::array<double, 3>& corner : std::vector<std::array<double, 3>>{
             {-1.0, phi, 0.0}, {1.0, phi, 0.0}, {-1.0, -phi, 0.0}, {1.0, -phi, 0.0},
             {0.0, -1.0, phi}, {0.0, 1.0, phi}, {0.0, -1.0, -phi}, {0.0, 1.0, -phi},
             {phi, 0.0, -1.0}, {phi, 0.0, 1.0}, {-phi, 0.0, -1.0}, {-phi, 0.0, 1.0},
         })
        corners.push_back(Point(corner[0] * 500.0, corner[1] * 500.0, corner[2] * 500.0));
    for (size_t i = 0; i < corners.size(); i++) {
        const double push = 1.0 + 0.12 * std::sin(2.3 * static_cast<double>(i) + 1.0);
        corners[i] = Point(corners[i][0] * push, corners[i][1] * push, corners[i][2] * push);
    }
    const std::vector<std::vector<size_t>> faces = {
        {0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
        {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1},
    };

    return wood_loft_panels::LoftPanelsGuide::offset(Mesh::from_vertices_and_faces(corners, faces), 80.0);
}

/// Every seam's pins: one every 100 of its top edge, each half in one panel and half in the other, so both walls are bored
/// at the same points even where their offset ends differ.
int main() {

    const wood_loft_panels::LoftPanelsGuide guide = icosahedron();
    const wood_loft_panels::LoftPanels shell(guide);

    // the offset corners split: walls on a seam end apart, which a wall's own mid-line would show as drifting holes
    size_t split = 0;
    for (const LoftAdjPair& pair : guide.loft.adjacency) {
        const LoftWallFace& wall_i = guide.loft.panels[pair.pi].wall_faces[pair.wi];
        const LoftWallFace& wall_j = guide.loft.panels[pair.pj].wall_faces[pair.wj];
        split += std::minmax(wall_i.bot_v0, wall_i.bot_v1) != std::minmax(wall_j.bot_v0, wall_j.bot_v1);
    }
    check(guide.loft.panels.size() == 20 && guide.loft.adjacency.size() == 30, fmt::format("20 panels and 30 seams, not {} and {}", guide.loft.panels.size(), guide.loft.adjacency.size()));
    check(split >= 20, fmt::format("most of the 30 seams end apart on the offset surface, {} do", split));

    for (size_t k = 0; k < 30; k++) {
        const std::shared_ptr<JointBeamElement> pins = shell.get_element_by_name<JointBeamElement>(fmt::format("seam_pins_{}", k));
        check(pins != nullptr, fmt::format("seam_pins_{} on its seam", k));
        const LoftAdjPair& pair = guide.loft.adjacency[k];
        const LoftPanel& panel = guide.loft.panels[pair.pi];
        const LoftWallFace& wall = panel.wall_faces[pair.wi];
        const double edge = panel.mesh.vertex_point(panel.orig_top_to_local.at(wall.top_v0))->distance(*panel.mesh.vertex_point(panel.orig_top_to_local.at(wall.top_v1)));
        const size_t expected = std::max<size_t>(2, static_cast<size_t>(std::llround(edge / 100.0))) - 1;
        check(pins->drill_lines.size() == expected, fmt::format("seam_pins_{} has {} pins on its {:.1f} top edge, {} expected", k, pins->drill_lines.size(), edge, expected));
        const std::shared_ptr<Element> a = shell.get_element<Element>(pins->targets[0]);
        const std::shared_ptr<Element> b = shell.get_element<Element>(pins->targets[1]);
        for (const Line& pin : pins->drill_lines) {
            const double in_a = length_inside(*a, pin);
            const double in_b = length_inside(*b, pin);
            check(
                std::abs(in_a - 30.0) < 0.01 && std::abs(in_b - 30.0) < 0.01,
                fmt::format("seam_pins_{}: a pin {:.3f} in {} and {:.3f} in {}, 30 in each across their shared wall", k, in_a, a->name, in_b, b->name)
            );
        }
    }

    std::cout << "loft_panels_elements: 30 seams, a pin every 100 of each top edge, each centred on the two walls it bores, " << split << " of them ending apart on the offset" << std::endl;
    return 0;
}
