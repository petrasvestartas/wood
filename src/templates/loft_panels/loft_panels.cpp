#include "pch.h"
#include "loft_panels.h"

namespace wood_loft_panels {

LoftPanels::LoftPanels(const LoftPanelsGuide& guide, const std::string& name)
    : WoodSession(name), guide(guide) {

    // panels: every polygon pair of the guide lofted into one closed panel
    add_panels();

    // contacts: per facing wall pair its seam, the top edge both walls share, and the contact of the walls where they touch
    const std::vector<Seam> seams = add_contacts();

    // connectors: the pins of every seam, laid out once along its top edge and bored into both of its panels
    add_connectors(seams);
}

void LoftPanels::add_panels() {

    const std::shared_ptr<TreeNode> group = add_group("panels");
    for (size_t i = 0; i < guide.loft.panels.size(); i++)
        if (std::find(guide.strays.begin(), guide.strays.end(), i) == guide.strays.end())
            add(std::make_shared<NodeBlockElement>(guide.loft.panels[i].mesh, fmt::format("panel_{}", i)), group);
}

std::vector<Seam> LoftPanels::add_contacts() {

    std::vector<Seam> seams;
    for (size_t k = 0; k < guide.loft.adjacency.size(); k++) {
        const LoftAdjPair& pair = guide.loft.adjacency[k];
        const LoftPanel& panel = guide.loft.panels[pair.pi];
        const LoftWallFace& wall = panel.wall_faces[pair.wi];
        const Point start = *panel.mesh.vertex_point(panel.orig_top_to_local.at(wall.top_v0));
        const Point end = *panel.mesh.vertex_point(panel.orig_top_to_local.at(wall.top_v1));
        const std::shared_ptr<NodeBlockElement> a = get_element_by_name<NodeBlockElement>(fmt::format("panel_{}", pair.pi));
        const std::shared_ptr<NodeBlockElement> b = get_element_by_name<NodeBlockElement>(fmt::format("panel_{}", pair.pj));
        if (!a || !b)
            continue;
        seams.push_back({a, b, Line::from_points(start, end)});

        const std::shared_ptr<InteractionContactFace> face = compute_face_contact(a, b);
        if (!face)
            continue;
        face->name = fmt::format("seam_{}", k);
        add_interaction(a, b, face);
    }

    return seams;
}

void LoftPanels::add_connectors(const std::vector<Seam>& seams) {

    const std::shared_ptr<TreeNode> group = add_group("connectors");
    for (size_t k = 0; k < seams.size(); k++) {
        const std::shared_ptr<JointBeamElement> pins =
            JointBeamElement::seam_pins(*seams[k].a, *seams[k].b, seams[k].edge, PIN_SPACING, PIN_RADIUS, PIN_LENGTH);
        if (!pins)
            throw std::runtime_error(fmt::format("no walls on seam {} between {} and {}", k, seams[k].a->name, seams[k].b->name));
        pins->name = fmt::format("seam_pins_{}", k);
        add(pins, group);
        add_interaction(pins, seams[k].a, pins->interaction(0));
        add_interaction(pins, seams[k].b, pins->interaction(1));
    }
}

} // namespace wood_loft_panels
