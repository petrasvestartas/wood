#include "wood_session.h"
#include "wood_element_geometry.h"
#include "wood_assembly_sequence.h"
#include "src/templates/truss/truss.h"

using namespace laika_cpp;
using namespace wood_session;

// ═══════════════════════════════════════════════════════════════════════════
// Measurements
// ═══════════════════════════════════════════════════════════════════════════
static const double TRUSS_OVERLAP = 5e-4;
static const double TRUSS_GAP = 5e-3;

/// Throws with the message when the condition fails.
static void check(bool ok, const std::string& message) {

    if (!ok)
        throw std::runtime_error(message);
}

/// The volume two members' cut solids share, against the smaller of them.
static double shared(const Element& a, const Element& b) {

    const Mesh common =
        solid_boolean(a.model_geometry_mesh(), b.model_geometry_mesh(), SolidOperation::intersect);
    const double smaller =
        std::min(compute_volume(a.model_geometry_mesh()), compute_volume(b.model_geometry_mesh()));

    return common.number_of_faces() == 0 ? 0.0 : compute_volume(common) / smaller;
}

// ═══════════════════════════════════════════════════════════════════════════
// Truss library
// ═══════════════════════════════════════════════════════════════════════════

/// Every truss of the TrussGuide library, as examples/templates_truss_2_library.cpp builds them.
static void trusses() {

    const std::vector<std::pair<std::string, wood_truss::TrussGuide>> guides = {
        {"pratt", wood_truss::Pratt{}},
        {"king_post", wood_truss::KingPost{}},
        {"queen_post", wood_truss::QueenPost{}},
        {"howe", wood_truss::Howe{}},
        {"fink", wood_truss::Fink{}},
        {"belgian", wood_truss::Belgian{}},
        {"scissors", wood_truss::Scissors{}},
        {"warren", wood_truss::Warren{}},
        {"warren_verticals", wood_truss::WarrenVerticals{}},
        {"pratt_bridge", wood_truss::PrattBridge{}},
        {"parker", wood_truss::Parker{}},
        {"k_truss", wood_truss::KTruss{}},
        {"cambered_verticals", wood_truss::CamberedVerticals{}},
        {"funicular_arch", wood_truss::FunicularArch{}},
        {"lens", wood_truss::Lens{}},
        {"triangulated_arch", wood_truss::TriangulatedArch{}},
        {"sloped", wood_truss::Sloped{}},
        {"pratt_flat", wood_truss::PrattFlat{}},
        {"flat_peaked", wood_truss::FlatPeaked{}},
        {"bowstring", wood_truss::Bowstring{}},
        {"pitched_posts", wood_truss::PitchedPosts{}},
        {"roof_cambered_tie", wood_truss::RoofCamberedTie{}},
        {"quarter_fan", wood_truss::QuarterFan{}},
        {"cantilever", wood_truss::Cantilever{}},
        {"cantilever_design_1", wood_truss::CantileverDesign1{}},
        {"cantilever_design_2", wood_truss::CantileverDesign2{}},
        {"cantilever_design_3", wood_truss::CantileverDesign3{}},
        {"fish_belly", wood_truss::FishBelly{}},
        {"sawtooth", wood_truss::Sawtooth{}},
        {"howe_flat", wood_truss::HoweFlat{}},
        {"three_hinged_arch", wood_truss::ThreeHingedArch{}},
        {"burr_arch", wood_truss::BurrArch{}},
        {"town_lattice", wood_truss::TownLattice{}},
        {"bowstring_arch", wood_truss::BowstringArch{}},
        {"waddell_a", wood_truss::WaddellA{}},
        {"wichert", wood_truss::Wichert{}},
        {"truss_leg_bedstead", wood_truss::TrussLegBedstead{}},
        {"kellogg", wood_truss::Kellogg{}},
        {"baltimore_a", wood_truss::BaltimoreA{}},
        {"pennsylvania_a", wood_truss::PennsylvaniaA{}},
        {"greiner", wood_truss::Greiner{}},
        {"double_intersection_pratt", wood_truss::DoubleIntersectionPratt{}},
        {"schwedler", wood_truss::Schwedler{}},
        {"double_intersection_warren", wood_truss::DoubleIntersectionWarren{}},
        {"pegram", wood_truss::Pegram{}},
        {"post", wood_truss::Post{}},
        {"bollman", wood_truss::Bollman{}},
        {"fink_bridge", wood_truss::FinkBridge{}},
        {"stearns", wood_truss::Stearns{}},
        {"crescent_crossed", wood_truss::CrescentCrossed{}},
        {"braced_arch_rib", wood_truss::BracedArchRib{}},
        {"belgian_verticals", wood_truss::BelgianVerticals{}},
        {"raised_tie_king_post", wood_truss::RaisedTieKingPost{}},
        {"trapezoid_crossed", wood_truss::TrapezoidCrossed{}},
        {"fink_cambered", wood_truss::FinkCambered{}},
        {"crescent_verticals", wood_truss::CrescentVerticals{}},
        {"raised_tie_posts", wood_truss::RaisedTiePosts{}},
        {"pitched_warren_columns", wood_truss::PitchedWarrenColumns{}},
        {"fink_compound", wood_truss::FinkCompound{}},
        {"fink_bent_tie", wood_truss::FinkBentTie{}},
        {"french_steep", wood_truss::FrenchSteep{}},
        {"fink_lantern", wood_truss::FinkLantern{}},
        {"arch_polygonal_tie", wood_truss::ArchPolygonalTie{}},
        {"pitched_crossed_posts", wood_truss::PitchedCrossedPosts{}},
        {"cambered_crossed_lantern", wood_truss::CamberedCrossedLantern{}},
        {"arched_crossed_columns", wood_truss::ArchedCrossedColumns{}},
        {"trapezoid_king_crossed", wood_truss::TrapezoidKingCrossed{}},
        {"topology_optimised", wood_truss::TopologyOptimised{}},
    };
    // trusses whose joinery is not finished yet: built, not yet held to the checks unless named in TRUSSES (docs/truss_joinery_plan.md)
    const std::set<std::string> unfinished = {
        "crescent_verticals", "cantilever", "bollman", "three_hinged_arch", "pegram", "braced_arch_rib",
    };
    for (const std::pair<std::string, wood_truss::TrussGuide>& guide : guides) {
        if (std::getenv("TRUSSES") && ("," + std::string(std::getenv("TRUSSES")) + ",").find("," + guide.first + ",") == std::string::npos)
            continue;
        wood_truss::Truss truss(guide.second, guide.first);
        if (unfinished.count(guide.first) && !std::getenv("TRUSSES"))
            continue;
        std::vector<std::shared_ptr<EdgeStraightElement>> members;
        for (const std::shared_ptr<Element>& element : *truss.objects.elements)
            if (const std::shared_ptr<EdgeStraightElement> beam = std::dynamic_pointer_cast<EdgeStraightElement>(element))
                members.push_back(beam);
        std::vector<AABB> boxes;
        for (const std::shared_ptr<EdgeStraightElement>& member : members)
            boxes.push_back(AABB::from_mesh(member->model_geometry_mesh()));
        for (size_t i = 0; i < members.size(); i++)
            for (size_t j = i + 1; j < members.size(); j++)
                check(
                    !boxes[i].intersects(boxes[j]) || shared(*members[i], *members[j]) < TRUSS_OVERLAP,
                    fmt::format(
                        "trusses: {}: {} and {} overlap by {} of the smaller",
                        guide.first,
                        members[i]->name,
                        members[j]->name,
                        shared(*members[i], *members[j])
                    )
                );
        std::vector<Mesh> cut;
        for (const std::shared_ptr<EdgeStraightElement>& member : members)
            cut.push_back(member->model_geometry_mesh());

        // the end a run running on is cut along is meant to go: the wood beyond that cut is no member's; a node plate fills its
        // slot, and the slot swept on past it, the way the plate drops in, is the saw's
        for (const std::shared_ptr<JointBeamElement>& joint : truss.get_elements<JointBeamElement>()) {
            if (joint->name.rfind("end_", 0) == 0)
                cut.push_back(joint->butt_solids[1].mesh);
            if (!joint->cutters.empty() && !joint->cutters.front().empty())
                cut.push_back(Mesh::loft({joint->cutters.front().front()[0]}, {joint->cutters.front().front()[1]}, true));
        }
        for (const std::shared_ptr<FacePlanarElement>& plate : truss.get_elements<FacePlanarElement>())
            cut.push_back(plate->model_geometry_mesh());

        // and what a heel's cut plane takes beyond the heel's face is meant to go
        for (const std::shared_ptr<EdgeStraightElement>& member : members)
            for (const InteractionFeatureSolid& feature : member->solid_features)
                if (!feature.source.empty() && truss.get_element<JointCutPlaneElement>(feature.source))
                    cut.push_back(feature.mesh);

        for (const std::shared_ptr<EdgeStraightElement>& member : members) {
            const Mesh drawn = member->element_geometry_mesh();
            const AABB around = AABB::from_mesh(drawn);
            std::vector<Mesh> near;
            for (const Mesh& filler : cut)
                if (AABB::from_mesh(filler).intersects(around))
                    near.push_back(filler);
            const Mesh lost = solid_difference(drawn, near);
            const double fraction =
                lost.number_of_faces() == 0 ? 0.0 : compute_volume(lost) / compute_volume(drawn);
            check(
                fraction < TRUSS_GAP,
                fmt::format(
                    "trusses: {}: {} loses {} of its drawn wood that no member fills, about {}",
                    guide.first,
                    member->name,
                    fraction,
                    lost.number_of_faces() == 0 ? std::string() : AABB::from_mesh(lost).center().str()
                )
            );
        }

        // and it goes together: every member, plate and part placed, none locked
        std::string base;
        for (const std::shared_ptr<EdgeStraightElement>& member : members)
            if (base.empty() && member->name.rfind("chord_0_0", 0) == 0)
                base = member->name;
        const AssemblySequence sequence(truss, base);
        check(sequence.locked().empty(), fmt::format("trusses: {}: locked in assembly\n{}", guide.first, sequence.str()));
    }
}

int main() {

    trusses();
    std::cout << "truss_butt: the library trusses jointed by butts, whole and assembled" << std::endl;
    return 0;
}
