#pragma once
#include "wood_session.h"
#include "wood_element_geometry.h"
#include "wood_module_sequence.h"

// The checks every template's assembly test runs on its sessions: wood's tests and the template repositories
// (templates/<name>/tests/<name>_assembly.cpp) include this header from the wood root.

using namespace laika_cpp;
using namespace wood_session;

/// Throws with the message when the condition fails.
inline void check(bool ok, const std::string& message) {

    if (!ok)
        throw std::runtime_error(message);
}

/// The sweep stays clear: every move of every module sampled with solid_boolean on the elements' own meshes, the solver's SolidBody aside.
inline void check_swept(const WoodSession& session, const ModuleSequence& sequence) {

    std::map<std::string, Mesh> meshes;
    for (const std::shared_ptr<Element>& element : session.elements()) {
        const std::shared_ptr<FaceCurvedElement> curved = std::dynamic_pointer_cast<FaceCurvedElement>(element);
        meshes[element->guid()] = curved ? curved->closed_mesh() : element->model_geometry_mesh();
    }
    for (const ModuleSteps& steps : sequence.modules()) {
        std::vector<std::string> placed;
        for (const ModuleMove& move : steps.moves) {
            for (const double distance : {3.0, 17.0, 55.0, 130.0}) {
                if (distance > move.travel)
                    continue;
                Xform at;
                for (std::vector<JointMove>::const_reverse_iterator leg = move.legs.rbegin(); leg != move.legs.rend(); ++leg)
                    at = leg->reversed().at(1.0) * at;
                at = Xform::translation(-move.insertion[0] * distance, -move.insertion[1] * distance, -move.insertion[2] * distance) * at;
                for (const std::string& guid : move.elements) {
                    const Mesh moved = meshes[guid].transformed(at);
                    const AABB box = AABB::from_mesh(moved);
                    for (const std::string& other : placed) {
                        if (!box.intersects(AABB::from_mesh(meshes[other])))
                            continue;
                        const Mesh common = solid_boolean(moved, meshes[other], SolidOperation::intersect);
                        const double volume = common.number_of_faces() ? compute_volume(common) : 0.0;
                        check(volume < 0.5 * sequence.play * common.area() + 10.0, fmt::format("{}: {} shares {:.0f} mm3 with a piece already in, {} mm before its place", steps.name, move.piece, volume, distance));
                    }
                }
            }
            placed.insert(placed.end(), move.elements.begin(), move.elements.end());
        }
    }
}

/// Every assembly of the template: nothing locked, every solid closed, every sampled move clear.
inline void check_template(const WoodSession& session, size_t whole) {

    check(session.assemblies.size() == 1, fmt::format("{}: one assembly", session.name));
    const ModuleSequence sequence(session, session.assemblies[0], 10.0, session.assemblies[0].play);
    std::cout << sequence;
    check(sequence.locked().empty(), fmt::format("{}: {} pieces locked", session.name, sequence.locked().size()));
    check(sequence.open_solids().empty(), fmt::format("{}: open solids", session.name));
    check(sequence.modules().back().moves.size() == whole, fmt::format("{}: {} pieces in the whole, not {}", session.name, sequence.modules().back().moves.size(), whole));
    check_swept(session, sequence);
}
