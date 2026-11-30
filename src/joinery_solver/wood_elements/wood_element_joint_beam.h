#pragma once

#include "wood_element_joint.h"
#include "wood_element_edge_straight.h"
#include "wood_element_face_planar.h"
#include "wood_interaction_feature_beam.h"
#include "wood_interaction_contact_axis.h"
#include "wood_interaction_feature_plate.h"
#include "wood_settings.h"

using namespace laika_cpp;

namespace wood_session {

class InteractionContactFace;

/// Where pins stand on a contact: at its inset corners, in a column across its height, or in a row along it.
enum class PinLayout {
    corners,
    vertical,
    horizontal,
};

/// How two members meet, read from their ends, named by the faces that meet.
enum class ButtConfiguration {
    none,
    cross,
    top_side,
    side_side_outplane,
    side_side_inplane,
};

/// Element that represents a joint between beams: a beam-to-beam joint with feature volumes, or a connector with parts, cutters and pins.
class JointBeamElement : public JointElement {
public:
    static inline const Color CONNECTOR_COLOR = Color(
        173.0f / 255.0f, 141.0f / 255.0f, 104.0f / 255.0f, 1.0f, "brown"
    ); // A connector's node and every part and pin node under it: brown.
    static constexpr std::array<std::array<double, 2>, 3> WEDGE_PROFILE = {
        {{0.0, -197.0}, {-31.75593, 11.530606}, {31.75593, 11.530606}}
    }; // The wedge's cross-section across and below the contact's top edge: the apex, then the two top corners.

    InteractionFeatureBeam
        feature; // The beam-to-beam feature: the four volume rectangles of the male and female corners; empty for a connector.
    InteractionFeaturePlate joinery; // A beam-to-beam joint's plate joint.
    std::array<int, 2> joinery_sides = {
        -1, -1
    }; // Which side of the plate joint each target is, 0 its male and 1 its female; -1 without a joint.
    std::array<Mesh, 2>
        member_cuts; // What each target loses to a beam-to-beam joint inside the zone of both boxes.
    std::array<std::vector<Line>, 2>
        member_drills; // The plate joint's drills each target is bored along, its box's side of them; empty without any.
    std::vector<std::array<Polyline, 2>>
        parts; // A connector's own solids, each lofted between a bottom and a top loop; empty for a beam-to-beam joint.
    std::vector<std::vector<std::array<Polyline, 2>>>
        cutters; // A connector's cutters per target in targets order, lofted like parts; the drill lines cut every target too.
    double drill_overshoot =
        0.0; // How far a target's holes run past the pins at an end where the pin leaves the target.
    std::vector<InteractionFeatureSolid>
        solid_features; // Cuts into the connector's own parts, in the connector's frame like an element's.
    bool pre_drill =
        false; // A connector of pins: its drill lines are the pre-drilled holes of both targets, stored once here and never cut.
    std::vector<Vector>
        insertions; // A connector's direction each target slides off it, in targets order, then the way any keys of it come out; a beam-to-beam joint reads its feature instead.
    std::vector<Mesh>
        gains; // What a connector adds to each target, in targets order, before it cuts; empty for most. Hosted on the target by add_interaction, not written with the joint.
    std::array<InteractionFeatureSolid, 2> butt_extensions; // A butt's.
    std::array<InteractionFeatureSolid, 2> butt_solids; // A butt's.
    std::array<std::optional<Plane>, 2>
        butt_planes; // A butt's: each target's end plane, its normal out of the member; none for a target the butt leaves whole.
    std::array<int, 2> butt_ends = {-1, -1}; // A butt's.
    ButtConfiguration configuration =
        ButtConfiguration::none; // A butt's: how the two members meet, read from their ends.
    bool is_butt =
        false; // A butt: each target takes its butt_extensions and butt_solids entries, nothing else.

    JointBeamElement();

    /// A beam-to-beam joint from its feature.
    explicit JointBeamElement(const InteractionFeatureBeam& feature);

    /// A beam-to-beam joint whose feature the builder fills.
    JointBeamElement(
        InteractionFeatureBeam feature, const std::function<void(InteractionFeatureBeam&)>& builder
    );

    /// A beam-to-beam joint on the axis contact of two beams; throws when none fits.
    JointBeamElement(
        const EdgeStraightElement& source,
        const EdgeStraightElement& target,
        const InteractionContactAxis& contact,
        double volume_length,
        double cross_or_side_to_end,
        int flip_male = 0
    );

    // ═══════════════════════════════════════════════════════════════════════════
    // Static constructors
    // ═══════════════════════════════════════════════════════════════════════════

    /// A beam-to-beam joint on the axis contact of two beams, null when no volume fits.
    static std::shared_ptr<JointBeamElement> from_contact(
        const EdgeStraightElement& source,
        const EdgeStraightElement& target,
        const InteractionContactAxis& contact,
        double volume_length,
        double cross_or_side_to_end,
        int flip_male = 0,
        const Settings& settings = Settings()
    );

    /// The wedge connector on the face contact of two members: a profile prism with horizontal pins and a pocket in each member.
    static std::shared_ptr<JointBeamElement> wedge(
        const Element& a,
        const Element& b,
        const InteractionContactFace& contact,
        double length_margin,
        double pocket_depth,
        const std::optional<Plane>& end = std::nullopt,
        double pin_radius = 10.0,
        double pin_spacing = 320.0,
        int pin_sides = 8,
        double overshoot = 20.0,
        const std::array<std::array<double, 2>, 3>& profile = WEDGE_PROFILE,
        const std::array<double, 2>& pin_offset = {80.0, -100.0}
    );

    /// A plate on the face contact of a column and a rib.
    static std::shared_ptr<FacePlanarElement> let_in_plate(
        const Element& rib,
        const InteractionContactFace& contact,
        double width = 30.0,
        double back = 220.0,
        double front = 265.0,
        double height = 250.0
    );

    /// The joint that lets a plate into a column and a rib.
    static std::shared_ptr<JointBeamElement> rectangle_plate(
        const Element& column,
        const Element& rib,
        const FacePlanarElement& plate,
        const InteractionContactFace& contact,
        double pin_radius = 25.0,
        double margin_x = 6.05,
        double margin_z = 3.0,
        double overshoot = 25.0,
        int pin_sides = 16
    );

    /// A plate through the node where members meet, in the plane through node square to normal and thickness thick: the convex
    /// hull of each member's strip along its axis from the node to its reach (both ways for a member running through), inset
    /// from the members' edges, so its slot is the plate swept straight out; centred offset off the node along normal (a plate
    /// let in flush with a face); given a way in and a sweep, run on along it and kept within the members' outlines, so its edge
    /// is flush with their outer surface where it goes in and nothing of it is in the air.
    static std::shared_ptr<FacePlanarElement> node_plate(
        const std::vector<const EdgeStraightElement*>& members,
        const Point& node,
        const Vector& normal,
        const std::vector<double>& reaches,
        double thickness,
        double inset = 15.0,
        const std::string& name = "node_plate",
        double offset = 0.0,
        const Vector& way = Vector(0.0, 0.0, 0.0),
        double sweep = 0.0
    );

    /// The joint that lets a node plate into its members, each slotted along the path the plate drops in along (the plate swept
    /// out along way in its plane until it clears them, 20 mm more), so it goes in against way without touching wood once they
    /// lie in place (node_plate run on along way fills the slot to the members' outer surface), with one row of two pins in
    /// each member 2 pins past clear (along its axis from the node, where it is free of the others; 0 puts them in the node),
    /// square to the plate; the members go in from the face (against the plate's normal) or along way, the plate last against
    /// way. Its targets are the members, then the plate.
    static std::shared_ptr<JointBeamElement> slotted_plate(
        const std::vector<const EdgeStraightElement*>& members,
        const FacePlanarElement& plate,
        const Point& node,
        const Vector& way,
        const std::vector<double>& clear,
        double pin_radius = 6.0,
        int pin_sides = 16
    );

    /// A butt of two members drawn as lines and polygons, beams, columns or plates.
    static std::shared_ptr<JointBeamElement> butt(const Element& a, const Element& b, double reach = 0.0);

    /// What a plate's edge `end` gains and loses to stop on its plane in `planes`.
    static std::array<Mesh, 2> plate_end(
        const FacePlanarElement& plate, size_t end, const std::map<size_t, Plane>& planes, double overshoot
    );

    /// A butt whose corner, square or oblique, is side_side_outplane.
    static std::shared_ptr<JointBeamElement>
    butt_side_side(const Element& a, const Element& b, double reach = 0.0);

    /// A butt top_side whose second member's side.
    static std::shared_ptr<JointBeamElement>
    butt_top_side(const Element& top, const Element& side, double reach = 0.0);

    /// A butt top_side at a corner of any angle, square or oblique.
    static std::shared_ptr<JointBeamElement>
    butt_top_side_end(const Element& top, const Element& side, double reach = 0.0);

    /// A butt cross whatever the ends.
    static std::shared_ptr<JointBeamElement> butt_cross(const Element& a, const Element& b);

    /// A butt cross on a given lap plane.
    static std::shared_ptr<JointBeamElement>
    butt_cross(const Element& a, const Element& b, const Plane& lap);

    /// A butterfly key across the end-to-end contact of two members: two heads and a neck let into a pocket in each.
    static std::shared_ptr<JointBeamElement> butterfly_key(
        const Element& a,
        const Element& b,
        const InteractionContactFace& contact,
        double top = 138.5,
        double length = 800.0,
        double head_length = 200.0,
        double head_width = 40.0,
        double neck_width = 20.0,
        double depth = 58.5,
        double end_depth = 58.5 + 302.0 / 25.4,
        double pocket_depth = 80.0,
        double overshoot = 10.0
    );

    /// One round column and four beams, given in any order, into one node: the two beams in line meet in a scarf of two tongues in a slot across the column's head, each wider at its tip, and
    /// the other two, one each side at any angle, end on those tongues in one dovetail each, all walls along the column, so each beam drops in along it. Everything is read from the members:
    /// each beam's near end, side and direction, its section, the seat's level. A beam's tenon, tail and shoulder follow its own direction, so the posts come out unequal; a beam too long is
    /// cut back and one too short gains stock. Sizes are shares of a beam's own width, the shoulder of the column's radius. Throws naming the beam and the reason when no valid joint exists.
    /// At a plain cross both pairs are in line: the shorter is the main pair, then the one most along world x, unless main_beam names a beam of the pair to use.
    static std::shared_ptr<JointBeamElement> column_head(
        const EdgeStraightElement& column,
        const EdgeStraightElement& a,
        const EdgeStraightElement& b,
        const EdgeStraightElement& c,
        const EdgeStraightElement& d,
        const EdgeStraightElement* main_beam = nullptr,
        double tenon = 0.7,
        double shoulder = 0.8,
        double seam_slope = 0.1,
        double dovetail_offset = 0.145,
        double dovetail_root = 0.286,
        double dovetail_depth = 0.146,
        double dovetail_flare = 0.176,
        double min_wood = 0.08,
        double min_post = 0.05
    );

    /// Two plates held face to face by a box through a mortise in both, locked by two wedge keys in one long mortise across the box: the first key stops the box on the second plate, the
    /// second, driven in once the plates meet, pinches them together; its parts are the box and the first and second keys, its last two insertions the way the keys come out. Sizes are
    /// shares of the first plate's thickness; key_width is a key's width where it enters the box, key_taper its loss per unit of depth; null when the sizes leave nothing, the keys do not taper or the box leaves the plates.
    static std::shared_ptr<JointBeamElement> keyed_box(
        const FacePlanarElement& a,
        const FacePlanarElement& b,
        const InteractionContactFace& contact,
        double box_width = 2.4,
        double box_depth = 1.6,
        double mortise = 0.6,
        double key_width = 1.5,
        double key_taper = 0.125,
        double key_proud = 0.5,
        double head = 1.2
    );

    /// Pins centred across the face contact at its inset corners, bored into both members; null when the inset leaves nothing.
    static std::shared_ptr<JointBeamElement> centred_pins(
        const Element& a,
        const Element& b,
        const InteractionContactFace& contact,
        double radius = 4.0,
        double length = 30.0,
        double offset = 50.0,
        double overshoot = 10.0,
        int pin_sides = 16
    );

    /// Two pins beside each other leaning lean degrees from the face contact, driven once both members stand: from a's face over
    /// the contact's top edge down across the middle of the contact, into b by depth; bored into both, null when the inset leaves nothing.
    /// The top edge is the longest of the upper ones, or the highest, for a contact taller than wide.
    static std::shared_ptr<JointBeamElement> skewed_pins(
        const Element& a,
        const Element& b,
        const InteractionContactFace& contact,
        double radius = 4.0,
        double depth = 60.0,
        double lean = 45.0,
        double offset = 20.0,
        double overshoot = 10.0,
        int pin_sides = 16,
        bool highest = false
    );

    /// Headed pins laid out on the face contact of a and b, pre-drilled into both.
    static std::shared_ptr<JointBeamElement> headed_pins(
        const Element& a,
        const Element& b,
        const InteractionContactFace& contact,
        PinLayout layout,
        size_t count = 2,
        double offset = 20.0,
        double shift = 0.0,
        double radius = 2.0,
        double length = 200.0,
        int sides = 16
    );

    /// Pins along the seam of two panels that share the edge seam: one every spacing along it, its count read off the seam alone,
    /// each halfway down the shallower of the two walls on it, through that point on both walls, length / 2 into each panel and
    /// across any gap between the walls, bored into both; null when a or b has no wall on the seam. Made once per seam, so the
    /// holes of the two panels can never drift apart.
    static std::shared_ptr<JointBeamElement> seam_pins(
        const Element& a,
        const Element& b,
        const Line& seam,
        double spacing = 100.0,
        double radius = 5.0,
        double length = 60.0,
        int sides = 16
    );

    /// Delorme's keyed lierne (Nouvelles inventions, 1561, f. 8v): a straight lierne through a mortise in every board of an arch
    /// of plies, locked by a key through a slot in it against each face of the arch, with two pins through all the plies either
    /// side of it that hold the boards of the plies together. arch is the arch's middle plane, its origin on the lierne's axis,
    /// x along the arch, y out of it; through the lierne's direction, any but in the arch's plane; thickness the arch's across
    /// its plies; section the lierne's width along x and height along y; key a key's length along y (the arch's depth), width
    /// along x and thickness along the lierne. The targets are the lierne, then the boards; null when the lierne runs in the
    /// arch's plane.
    static std::shared_ptr<JointBeamElement> keyed_lierne(
        const Element& lierne,
        const std::vector<const Element*>& boards,
        const Plane& arch,
        const Vector& through,
        double thickness,
        const std::array<double, 2>& section,
        const std::array<double, 3>& key = {217.0, 68.0, 27.0},
        double clearance = 1.5,
        double pin_radius = 7.0,
        double pin_offset = 60.0,
        int pin_sides = 16
    );

    /// A joint of the library, data/joints/*.yaml, by its design name (notched_oblique_thrust, blind_mortise_tenon, ...):
    /// a the member it ends, b the member it ends on; parameters override the record's, shares of the members' sizes; more
    /// members, the record's c, d, ..., are its targets after b, each cut from a box around it named by its letter.
    static std::shared_ptr<JointBeamElement> from_library(
        const std::string& design,
        const EdgeStraightElement& a,
        const EdgeStraightElement& b,
        const std::map<std::string, double>& parameters = {},
        double overshoot = 2.0,
        const std::vector<const EdgeStraightElement*>& more = {}
    );

    // ═══════════════════════════════════════════════════════════════════════════
    // Geometry
    // ═══════════════════════════════════════════════════════════════════════════

    /// The directions target i goes in along: the stored ones, else a connector's against the way it slides off.
    std::vector<Vector> insertion_directions(size_t target) const override;

    /// Whether this is a connector, with parts, cutters or pre-drilled pins of its own, rather than a beam-to-beam joint.
    bool is_connector() const;

    /// The direction target i slides off the joint and the other members, unit.
    Vector insertion(size_t target) const;

    /// The interaction this joint puts on its target i: a connector's cutters and bores, pre-drilled holes, or feature volumes.
    std::shared_ptr<Interaction> interaction(size_t target) const override;

    /// One part as a closed mesh, its loops lofted, before any cut.
    Mesh part_mesh(size_t index) const;

    /// The cuts into one part: the connector's stored cuts and the bores of its own pins passing through the part.
    std::vector<InteractionFeatureSolid> part_features(size_t index) const;

    /// One part as a BRep with its cuts applied and its pin bores exact.
    BRep part_brep(size_t index) const;

    /// The connector's parts and pins as JointConnectorPartElement and JointPinElement elements to nest under it.
    std::vector<std::shared_ptr<JointElement>> children() const;

    /// A beam-to-beam joint's feature volumes; a connector draws nothing itself, its children carry its parts and pins.
    const Mesh& element_geometry_mesh() const override;

    /// A beam-to-beam joint's feature volumes; a connector draws nothing itself, its children carry its parts and pins.
    const BRep& element_geometry_brep() const override;

    std::string element_type_name() const override {
        return "JointBeamElement";
    }

    std::shared_ptr<Element> clone() const override {
        return std::make_shared<JointBeamElement>(*this);
    }

    // ═══════════════════════════════════════════════════════════════════════════
    // Transformation
    // ═══════════════════════════════════════════════════════════════════════════

    /// Moves the joint, its feature volumes, parts, cutters and cuts.
    void place(const Xform& xform) override;

    // ═══════════════════════════════════════════════════════════════════════════
    // Protobuf
    // ═══════════════════════════════════════════════════════════════════════════
protected:
    std::vector<std::array<Polyline, 2>> bodies() const override;
    void write_proto(wood_proto::JointElement& proto) const override;
    void read_proto(const wood_proto::JointElement& proto) override;
};

}
