#define main joint_library_main
#include "tests/joint_library.cpp"
#undef main
#include "src/templates/chevron/chevron.h"

// The joint library page's sweep on a pair of the Chevron template: wood's joint_tiles draws every other tile
// (tools/joint_library_figures/make.sh in wood runs both).

/// A design on a pair of plates taken from a template, where it is used: the first two plates of the Chevron on the first Annen surface
/// that meet side to side at a fold, copied into a scene of their own, joined by the design with the given divisions and shift, the second lifted 400 off along
/// the contact.
///   id: tpl/chevron/<design>/<divisions>/<shift>, written to <dir>/tpl_chevron_<design>_<divisions>_<shift>.pb
static void write_chevron_scene(const std::string& id, const std::string& dir) {

    const std::vector<std::string> parts = split(id, '/');
    const std::string& design = parts.at(2);
    const std::vector<NurbsSurface> surfaces = wood_chevron::annen_surfaces((config::session_data_dir() / "annen_surfaces.json").string());
    const Chevron chevron(ChevronGuide::annen(surfaces.at(0)));
    const std::vector<std::shared_ptr<FacePlanarElement>> plates = chevron.get_elements_numbered<FacePlanarElement>("plate");

    // the first two plates that meet side to side at a fold, rebuilt from their outlines without the joints the template cut into them
    WoodSession scene("tpl_chevron_" + design);
    std::shared_ptr<FacePlanarElement> first;
    std::shared_ptr<FacePlanarElement> second;
    std::shared_ptr<InteractionContactFace> contact;
    for (size_t i = 0; i < plates.size() && !contact; i++)
        for (size_t j = i + 1; j < plates.size() && !contact; j++) {
            WoodSession probe("probe");
            const std::shared_ptr<FacePlanarElement> a = std::make_shared<FacePlanarElement>(plates[i]->polylines[0], plates[i]->polylines[1], plates[i]->name);
            const std::shared_ptr<FacePlanarElement> b = std::make_shared<FacePlanarElement>(plates[j]->polylines[0], plates[j]->polylines[1], plates[j]->name);
            probe.add(a);
            probe.add(b);
            const std::shared_ptr<InteractionContactFace> touch = probe.compute_face_contact(a, b);
            const bool folded = std::abs(a->planes[0].z_axis().dot(b->planes[0].z_axis())) < 0.95;
            if (touch && touch->type == ContactType::side_side && folded) {
                first = a;
                second = b;
                scene.add(first);
                scene.add(second);
                contact = scene.compute_face_contact(first, second);
            }
        }
    if (!contact)
        throw std::runtime_error("no two chevron plates touch");

    // the design on them, as the oracle builds a variant
    const std::shared_ptr<JointPlateElement> joint = make_variant({"op", design, parts.at(3), parts.at(4)});
    joint->orient(contact, {first, second}, scene.settings);
    scene.add(joint);
    for (size_t i = 0; i < joint->interaction_count(); i++)
        scene.add_interaction(joint, scene.get_element<FacePlanarElement>(joint->interaction_target(i)), joint->interaction(i));
    Vector apart = compute_newell(contact->polygon.get_points()).normalized();
    if ((second->element_geometry_mesh().centroid() - first->element_geometry_mesh().centroid()).dot(apart) < 0.0)
        apart = apart * -1.0;
    second->place(Xform::translation(apart[0] * 400.0, apart[1] * 400.0, apart[2] * 400.0));

    scene.pb_dump(fmt::format("{}/tpl_chevron_{}_{}_{}.pb", dir, design, parts.at(3), parts.at(4)));
}

int main(int argc, char** argv) {

    if (argc < 2)
        throw std::invalid_argument("chevron_joint_tiles <out_dir> [tpl/chevron/<design>/<divisions>/<shift> ...]");

    for (const std::string& id : std::vector<std::string>(argv + 2, argv + argc)) {
        try {
            write_chevron_scene(id, argv[1]);
        } catch (const std::exception& e) {
            std::cout << id << ": " << e.what() << std::endl;
        }
    }

    return 0;
}
