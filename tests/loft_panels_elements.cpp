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

/// Whether a point is inside a closed mesh: a ray's crossings with its faces fanned into triangles, odd inside; works on faces
/// that are not quite planar, as offset hexagons are.
static bool inside_mesh(const Mesh& mesh, const Point& point) {

    const Vector ray = Vector(0.12345, 0.23456, 1.0).normalized();
    bool in = false;
    for (const size_t face : mesh.faces()) {
        const std::vector<Point> corners = *mesh.face_points(face);
        for (size_t k = 1; k + 1 < corners.size(); k++) {
            const Vector e1 = corners[k] - corners[0];
            const Vector e2 = corners[k + 1] - corners[0];
            const Vector p = ray.cross(e2);
            const double det = e1.dot(p);
            if (std::abs(det) < 1e-12)
                continue;
            const Vector s = point - corners[0];
            const double u = s.dot(p) / det;
            const Vector q = s.cross(e1);
            const double v = ray.dot(q) / det;
            if (u >= 0.0 && v >= 0.0 && u + v <= 1.0 && e2.dot(q) / det > 0.0)
                in = !in;
        }
    }

    return in;
}

/// The length of a pin inside a member, sampled every 0.25 mm.
static double length_inside_sampled(const Element& member, const Line& pin) {

    const Mesh& mesh = member.element_geometry_mesh();
    double length = 0.0;
    for (double t = 0.125; t < pin.length(); t += 0.25)
        length += inside_mesh(mesh, pin.point_at(t / pin.length())) ? 0.25 : 0.0;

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

/// Every seam of a shell: one pin every 100 of its top edge, each through both panels; exact, 30 in each, where the two walls
/// are one plane. Returns how many seams end apart on the offset surface.
static size_t check_seams(const wood_loft_panels::LoftPanelsGuide& guide, const wood_loft_panels::LoftPanels& shell, bool exact) {

    size_t split = 0;
    size_t k = 0;
    for (const LoftAdjPair& pair : guide.loft.adjacency) {
        if (std::find(guide.strays.begin(), guide.strays.end(), pair.pi) != guide.strays.end() ||
            std::find(guide.strays.begin(), guide.strays.end(), pair.pj) != guide.strays.end())
            continue;
        const LoftPanel& panel = guide.loft.panels[pair.pi];
        const LoftWallFace& wall = panel.wall_faces[pair.wi];
        const LoftWallFace& other = guide.loft.panels[pair.pj].wall_faces[pair.wj];
        split += std::minmax(wall.bot_v0, wall.bot_v1) != std::minmax(other.bot_v0, other.bot_v1);

        const std::shared_ptr<JointBeamElement> pins = shell.get_element_by_name<JointBeamElement>(fmt::format("seam_pins_{}", k));
        check(pins != nullptr, fmt::format("{}: seam_pins_{} on its seam", shell.name, k));
        const double edge = panel.mesh.vertex_point(panel.orig_top_to_local.at(wall.top_v0))->distance(*panel.mesh.vertex_point(panel.orig_top_to_local.at(wall.top_v1)));
        const size_t expected = std::max<size_t>(2, static_cast<size_t>(std::llround(edge / 100.0))) - 1;
        check(pins->drill_lines.size() == expected, fmt::format("{}: seam_pins_{} has {} pins on its {:.1f} top edge, {} expected", shell.name, k, pins->drill_lines.size(), edge, expected));
        const std::shared_ptr<Element> a = shell.get_element<Element>(pins->targets[0]);
        const std::shared_ptr<Element> b = shell.get_element<Element>(pins->targets[1]);
        for (const Line& pin : pins->drill_lines) {
            const double in_a = exact ? length_inside(*a, pin) : length_inside_sampled(*a, pin);
            const double in_b = exact ? length_inside(*b, pin) : length_inside_sampled(*b, pin);
            check(
                exact ? std::abs(in_a - 30.0) < 0.01 && std::abs(in_b - 30.0) < 0.01 : in_a > 25.0 && in_b > 25.0,
                fmt::format("{}: seam_pins_{}: a pin {:.3f} in {} and {:.3f} in {}", shell.name, k, in_a, a->name, in_b, b->name)
            );
        }
        k++;
    }

    return split;
}

/// The irregular icosahedron, every pin exactly centred on its seam's shared wall, and the twelve PolygonEngineering datasets,
/// every pin through both of its panels.
int main() {

    const wood_loft_panels::LoftPanelsGuide guide = icosahedron();
    const wood_loft_panels::LoftPanels shell(guide);
    check(guide.loft.panels.size() == 20 && guide.loft.adjacency.size() == 30, fmt::format("20 panels and 30 seams, not {} and {}", guide.loft.panels.size(), guide.loft.adjacency.size()));
    const size_t split = check_seams(guide, shell, true);
    check(split >= 20, fmt::format("most of the 30 seams end apart on the offset surface, {} do", split));
    std::cout << "loft_panels_elements: icosahedron, 30 seams, every pin centred on the two walls it bores, " << split << " of them ending apart on the offset" << std::endl;

    for (const std::string& dataset : {
             "test_00_single_panel", "test_01_icosahedron", "test_02_chamfered_cube", "test_03_random",
             "test_04_split_large_planar", "test_05_hex_freeform_a_inward_offset", "test_06_hex_freeform_a_outward_offset",
             "test_07_hex_freeform_b_inward_offset", "test_08_hex_freeform_b_outward_offset", "test_09_planar_soap_inward_offset",
             "test_10_planar_soap_outward_offset", "test_11_planar_bowties"}) {
        const wood_loft_panels::LoftPanelsGuide data = wood_loft_panels::LoftPanelsGuide::from_dataset(dataset);
        const wood_loft_panels::LoftPanels panels(data, dataset);
        const size_t apart = check_seams(data, panels, false);
        std::cout << fmt::format("loft_panels_elements: {}, {} panels ({} left out, their offset face missing), every pin through both panels, {} seams ending apart on the offset", dataset, data.loft.panels.size(), data.strays.size(), apart) << std::endl;
    }
    return 0;
}
