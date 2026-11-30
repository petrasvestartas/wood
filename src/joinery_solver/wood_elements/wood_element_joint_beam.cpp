#include "pch.h"
#include "element_joint.pb.h"
#include "wood_session.h"
#include "wood_element_geometry.h"
#include "wood_feature_detection_beam.h"
#include "wood_brep_drill.h"
#include "wood_element_joint_pin.h"
#include "wood_element_joint_connector_part.h"
#include "wood_joint_library.h"
#include "convex_hull.h"
#include "boolean_polyline.h"
#include "../src/clipper2/clipper.h"

namespace wood_session {

using namespace laika_cpp;

JointBeamElement::JointBeamElement() {
    name = "JointBeamElement";
}

JointBeamElement::JointBeamElement(const InteractionFeatureBeam& feature) : feature(feature) {
    name = "JointBeamElement";
}

JointBeamElement::JointBeamElement(
    InteractionFeatureBeam input, const std::function<void(InteractionFeatureBeam&)>& builder
)
    : feature(std::move(input)) {

    if (!builder)
        throw std::invalid_argument("A custom beam joint needs a builder");

    name = "JointBeamElement";
    builder(feature);
}

JointBeamElement::JointBeamElement(
    const EdgeStraightElement& source,
    const EdgeStraightElement& target,
    const InteractionContactAxis& contact,
    double volume_length,
    double cross_or_side_to_end,
    int flip_male
) {

    name = "JointBeamElement";

    if (!beam_to_beam(
            source, target, contact, volume_length, cross_or_side_to_end, flip_male, feature
        ))
        throw std::invalid_argument("Cannot construct joint for the given beam contact");

    targets = {source.guid(), target.guid()};
}

// ═══════════════════════════════════════════════════════════════════════════
// Static constructors
// ═══════════════════════════════════════════════════════════════════════════

/// Local radial bark overhang of a raw member within `half_span` of `centre` along its chord.
static double local_raw_overhang(
    const EdgeStraightElement& member, const Point& centre, double half_span
) {

    const EdgeRawElement* raw = dynamic_cast<const EdgeRawElement*>(&member);
    if (!raw || !raw->has_raw_mesh() || raw->axis.point_count() < 2)
        return 0.0;

    const Line line = raw->chord();
    const Vector along = line.to_vector().normalized();
    const double z_centre = (centre - line.start()).dot(along);
    const double nominal = raw->radius(0);
    const double cap = std::max(nominal * 2.4, nominal + 90.0);
    double max_radial = nominal;
    for (const Point& point : raw->placed_raw_mesh().to_vertices_and_faces().first) {
        const Vector offset = point - line.start();
        const double z = offset.dot(along);
        if (std::abs(z - z_centre) > half_span)
            continue;
        const double radial = (offset - along * z).magnitude();
        if (radial <= cap)
            max_radial = std::max(max_radial, radial);
    }

    return std::max(0.0, max_radial - nominal);
}

/// The plate joint 2024 built on a beam pair.
static void compute_joinery(
    JointBeamElement& joint,
    const Settings& settings,
    bool end_to_end,
    const EdgeStraightElement* source = nullptr,
    const EdgeStraightElement* target = nullptr
) {

    WoodSession boxes("beam_joint_boxes");
    boxes.settings = settings;
    boxes.settings.search_type =
        joint.feature.end_type == 2 ? SearchType::cross_joint : SearchType::face_to_face;
    const std::array<std::shared_ptr<FacePlanarElement>, 2> box = {
        std::make_shared<FacePlanarElement>(joint.feature.volumes[0], joint.feature.volumes[1], "box_0"),
        std::make_shared<FacePlanarElement>(joint.feature.volumes[2], joint.feature.volumes[3], "box_1"),
    };
    boxes.add(box[0]);
    boxes.add(box[1]);

    const std::vector<InteractionFeaturePlate> joints = boxes.compute_features();
    if (joints.empty())
        return;

    joint.joinery = joints.front();

    const Mesh zone = solid_boolean(
        box[0]->element_geometry_mesh(), box[1]->element_geometry_mesh(), SolidOperation::add
    );
    for (size_t i = 0; i < 2; i++)
        joint.joinery_sides[i] = joint.joinery.element_a == box[i]->guid() ? 0 : 1;

    if (end_to_end && joint.joinery.name == "jupiter_scarf") {
        for (size_t i = 0; i < 2; i++) {
            const int side = joint.joinery_sides[i];
            const std::array<std::vector<Polyline>, 2>& outlines =
                side == 0 ? joint.joinery.male_outlines : joint.joinery.female_outlines;
            const Polyline& bottom = outlines[0][0];
            const Polyline& top = outlines[1][0];
            const Point first = bottom.get_point(0);
            const Point last = bottom.get_point(bottom.point_count() - 1);
            Vector beyond = (top.get_point(0) - first).cross(last - first).normalized();
            if (beyond.dot(box[1 - i]->polylines[0].center() - first) < 0.0)
                beyond = beyond * -1.0;
            beyond = beyond * (4.0 * (last - first).magnitude());
            std::array<Polyline, 2> faces;
            for (size_t f = 0; f < 2; f++) {
                const Polyline& line = f == 0 ? bottom : top;
                std::vector<Point> points = line.get_points();
                points.push_back(points.back() + beyond);
                points.push_back(points.front() + beyond);
                points.push_back(points.front());
                faces[f] = Polyline(points);
            }
            joint.member_cuts[i] = Mesh::loft({faces[0]}, {faces[1]}, true);
        }
        return;
    }

    // end to end: what both sides mill, and each beam's cut its own pieces and the other box past them, side by side for the boolean to unite
    if (end_to_end) {
        std::array<std::vector<Mesh>, 2> pieces = {
            JointPlateElement::side_solids(joint.joinery, 0), JointPlateElement::side_solids(joint.joinery, 1)
        };
        std::vector<Mesh> both = pieces[0];
        both.insert(both.end(), pieces[1].begin(), pieces[1].end());
        for (size_t i = 0; i < 2; i++) {
            std::vector<Mesh> cut = pieces[joint.joinery_sides[i]];
            cut.push_back(solid_difference(box[1 - i]->element_geometry_mesh(), both));
            joint.member_cuts[i] = shells_side_by_side(cut);
            joint.member_drills[i] = JointPlateElement::side_drills(joint.joinery, joint.joinery_sides[i]);
        }
        return;
    }

    // per box, the zone outside the loft of its outer outline, its tenons kept, and its pockets: every hole's prism (its mortises) and
    std::array<Mesh, 2> outside;
    std::array<std::vector<Mesh>, 2> pockets;
    for (size_t i = 0; i < 2; i++) {
        const Features& merged = box[i]->features;
        if (!merged.top.empty() && merged.top.size() == merged.bottom.size()) {
            outside[i] =
                solid_difference(zone, {Mesh::loft({merged.bottom[0]}, {merged.top[0]}, true)});
            for (size_t k = 1; k < merged.top.size(); k++)
                pockets[i].push_back(Mesh::loft({merged.bottom[k]}, {merged.top[k]}, true));
        }
        for (const Mesh& piece : JointPlateElement::side_solids(joint.joinery, joint.joinery_sides[i]))
            pockets[i].push_back(piece);
    }

    for (size_t i = 0; i < 2; i++) {
        if (joint.feature.end_type == 1 && joint.joinery_sides[i] == 0 &&
            outside[i].number_of_faces() > 0 && !pockets[1 - i].empty())
            outside[i] = solid_difference(outside[i], pockets[1 - i]);

        const EdgeStraightElement* member = i == 0 ? source : target;
        Vector pocket_stretch(0.0, 0.0, 0.0);
        Vector out_dir(0.0, 0.0, 0.0);
        Point box_centre(0.0, 0.0, 0.0);
        if (joint.feature.end_type == 2 && member && joint.feature.normal.magnitude() > 1e-9) {
            box_centre = box[i]->element_geometry_mesh().centroid();
            const Point other_centre = box[1 - i]->element_geometry_mesh().centroid();
            const double over = local_raw_overhang(*member, box_centre, 180.0) +
                                (member->round_radius > 0.0 ? 2.0 : 0.0);
            if (over > 0.0) {
                const Vector unit_n = joint.feature.normal.normalized();
                const double sign = (other_centre - box_centre).dot(unit_n) >= 0.0 ? 1.0 : -1.0;
                out_dir = unit_n * sign;
                pocket_stretch = out_dir * (over + 12.0);
            }
        }

        Mesh cut = outside[i];
        for (Mesh pocket : pockets[i]) {
            if (pocket_stretch.magnitude() > 0.0 && pocket.number_of_faces() > 0) {
                auto [verts, faces] = pocket.to_vertices_and_faces();
                double high = std::numeric_limits<double>::lowest();
                for (const Point& vertex : verts)
                    high = std::max(high, (vertex - box_centre).dot(out_dir));
                for (Point& vertex : verts)
                    if ((vertex - box_centre).dot(out_dir) >= high - 0.5)
                        vertex = vertex + pocket_stretch;
                pocket = Mesh::from_vertices_and_faces(verts, faces);
            }
            cut = cut.number_of_faces() == 0 ? pocket
                                             : solid_boolean(cut, pocket, SolidOperation::add);
        }
        if (cut.number_of_faces() > 0 && compute_volume(cut) > 1e-9 * compute_volume(zone))
            joint.member_cuts[i] = cut;
        joint.member_drills[i] = JointPlateElement::side_drills(joint.joinery, joint.joinery_sides[i]);
        if (member && dynamic_cast<const EdgeRawElement*>(member) && !joint.member_drills[i].empty()) {
            const double extra = member->radius(0) +
                                 local_raw_overhang(*member, box[i]->element_geometry_mesh().centroid(), 180.0) +
                                 25.0;
            for (Line& drill : joint.member_drills[i])
                drill.extend_equally(extra);
        }
    }
}

std::shared_ptr<JointBeamElement> JointBeamElement::from_contact(
    const EdgeStraightElement& source,
    const EdgeStraightElement& target,
    const InteractionContactAxis& contact,
    double volume_length,
    double cross_or_side_to_end,
    int flip_male,
    const Settings& settings
) {

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    if (!beam_to_beam(
            source, target, contact, volume_length, cross_or_side_to_end, flip_male, joint->feature
        ))
        return nullptr;
    joint->targets = {source.guid(), target.guid()};

    // beams meeting end to end: an end of the one segment on an end of the other, each axis direction pointing away from it
    const Line a = source.axis.get_lines()[contact.segment_a];
    const Line b = target.axis.get_lines()[contact.segment_b];
    bool end_to_end = false;
    Point shared;
    std::array<Vector, 2> away;
    for (const Line& p : {a, Line::from_points(a.end(), a.start())})
        for (const Line& q : {b, Line::from_points(b.end(), b.start())})
            if (!end_to_end && p.start().distance(q.start()) < Tolerance::APPROXIMATION) {
                end_to_end = true;
                shared = p.start();
                away = {(p.end() - p.start()).normalized(), (q.end() - q.start()).normalized()};
            }

    // at an angle, side_side_rotated_miter: each beam's extension trimmed on the miter, the plane through the shared end bisecting the axes, by a
    if (end_to_end && std::abs(away[0].dot(away[1])) < 0.999) {
        const Vector normal = (away[0] - away[1]).normalized();
        const Vector x_axis =
            normal
                .cross(
                    std::abs(normal.dot(Vector::z_axis())) < 0.9 ? Vector::z_axis()
                                                                 : Vector::x_axis()
                )
                .normalized();
        const Vector y_axis = normal.cross(x_axis).normalized();
        const double reach =
            4.0 * (std::max(source.radius(contact.segment_a), target.radius(contact.segment_b)) +
                   std::max(source.extension, target.extension));
        const Polyline face = Polyline::rectangle(
            shared - x_axis * reach - y_axis * reach, x_axis, y_axis, 2.0 * reach, 2.0 * reach
        );
        for (size_t i = 0; i < 2; i++) {
            const Vector beyond = normal * (i == 0 ? -reach : reach);
            joint->member_cuts[i] = Mesh::loft(
                {face},
                {face.transformed(Xform::translation(beyond[0], beyond[1], beyond[2]))},
                true
            );
        }
        joint->joinery.name = "side_side_rotated_miter";
        joint->joinery_sides = {0, 1};
        return joint;
    }

    compute_joinery(*joint, settings, end_to_end, &source, &target);

    // a beam ending on another has room for one tenon: where the design severs a beam or leaves the two overlapping inside the joint, cut the single milled
    if (joint->feature.end_type == 1 && joint->joinery.joint_type == 20) {
        const std::array<const Mesh*, 2> stocks = {
            &source.element_geometry_mesh(), &target.element_geometry_mesh()
        };
        std::array<Mesh, 2> kept = {*stocks[0], *stocks[1]};
        bool fails = false;
        for (size_t i = 0; i < 2; i++) {
            if (joint->member_cuts[i].number_of_faces() == 0)
                continue;
            const Mesh taken =
                solid_boolean(*stocks[i], joint->member_cuts[i], SolidOperation::intersect);
            const double expected = compute_volume(*stocks[i]) -
                                    (taken.number_of_faces() == 0 ? 0.0 : compute_volume(taken));
            kept[i] = solid_difference(*stocks[i], {joint->member_cuts[i]});
            fails = fails || compute_volume(kept[i]) < expected - 1e-2 * compute_volume(*stocks[i]);
        }
        const Mesh zone = solid_boolean(
            FacePlanarElement(joint->feature.volumes[0], joint->feature.volumes[1]).element_geometry_mesh(),
            FacePlanarElement(joint->feature.volumes[2], joint->feature.volumes[3]).element_geometry_mesh(),
            SolidOperation::add
        );
        const Mesh before = solid_boolean(
            solid_boolean(*stocks[0], *stocks[1], SolidOperation::intersect),
            zone,
            SolidOperation::intersect
        );
        const Mesh after = solid_boolean(
            solid_boolean(kept[0], kept[1], SolidOperation::intersect),
            zone,
            SolidOperation::intersect
        );
        const double overlap_before = before.number_of_faces() == 0 ? 0.0 : compute_volume(before);
        const double overlap_after = after.number_of_faces() == 0 ? 0.0 : compute_volume(after);
        fails = fails || overlap_after > 0.1 * overlap_before;

        if (fails) {
            Settings single = settings;
            single.joint_parameters[8] = JointPlateElement::library_id("top_side_milled_wedge");
            *joint = JointBeamElement();
            beam_to_beam(
                source,
                target,
                contact,
                volume_length,
                cross_or_side_to_end,
                flip_male,
                joint->feature
            );
            joint->targets = {source.guid(), target.guid()};
            compute_joinery(*joint, single, false, &source, &target);
        }
    }

    return joint;
}

/// The longest edge of the contact whose middle is not below the corners' mean height, start to end in the polygon's winding.
static Line top_edge(const std::vector<Point>& points) {

    double mean = 0.0;

    for (const Point& point : points)
        mean += point[2] / points.size();

    Line best;
    bool best_top = false;
    double best_length = -1.0;

    for (size_t i = 0; i < points.size(); i++) {
        const Point& a = points[i];
        const Point& b = points[(i + 1) % points.size()];
        const bool top = 0.5 * (a[2] + b[2]) >= mean;
        const double length = (b - a).magnitude();

        if ((top && !best_top) || (top == best_top && length > best_length)) {
            best = Line::from_points(a, b);
            best_top = top;
            best_length = length;
        }
    }

    return best;
}

/// A point of the wedge frame: origin plus x, y, z along its axes.
static Point
frame_point(const Point& origin, const std::array<Vector, 3>& axes, double x, double y, double z) {
    return origin + axes[0] * x + axes[1] * y + axes[2] * z;
}

/// The pin clipped flush to the members it passes through.
static Line flush_pin(const Line& pin, const std::vector<const Element*>& members) {

    const double length = pin.length();
    const Vector d = pin.to_vector().normalized();
    double low = 1e300;
    double high = -1e300;

    for (const Element* member : members)
        for (const std::array<double, 2>& stretch :
             inside_stretches(member->element_geometry_mesh(), pin)) {
            low = std::min(low, stretch[0]);
            high = std::max(high, stretch[1]);
        }

    if (std::min(high, length) - std::max(low, 0.0) < 1e-9)
        return pin;

    return Line::from_points(
        low > 0.0 ? pin.start() + d * low : pin.start(),
        high < length ? pin.start() + d * high : pin.end()
    );
}

/// The profile cut horizontally at the frame's origin.
static std::vector<std::array<double, 2>>
below_top(const std::array<std::array<double, 2>, 3>& profile, const std::array<Vector, 3>& axes) {

    std::vector<std::array<double, 2>> corners;

    for (size_t i = 0; i < profile.size(); i++) {
        const std::array<double, 2>& a = profile[i];
        const std::array<double, 2>& b = profile[(i + 1) % profile.size()];
        const double ha = a[0] * axes[1][2] + a[1] * axes[2][2];
        const double hb = b[0] * axes[1][2] + b[1] * axes[2][2];

        if (ha <= 0.0)
            corners.push_back(a);

        if ((ha > 0.0) != (hb > 0.0))
            corners.push_back(
                {a[0] + (b[0] - a[0]) * (ha / (ha - hb)), a[1] + (b[1] - a[1]) * (ha / (ha - hb))}
            );
    }

    return corners;
}

/// The pocket under one slanted wedge face p0-p1.
static std::array<Polyline, 2> wedge_pocket(
    const Point& origin,
    const std::array<Vector, 3>& axes,
    const std::array<double, 2>& p0,
    const std::array<double, 2>& p1,
    const std::array<double, 2>& middle,
    double length,
    double depth
) {

    double slant_y = p1[0] - p0[0];
    double slant_z = p1[1] - p0[1];
    const double slant = std::sqrt(slant_y * slant_y + slant_z * slant_z);
    slant_y /= slant;
    slant_z /= slant;

    double normal_y = -slant_z;
    double normal_z = slant_y;
    const double centre_y = 0.5 * (p0[0] + p1[0]);
    const double centre_z = 0.5 * (p0[1] + p1[1]);

    if (normal_y * (centre_y - middle[0]) + normal_z * (centre_z - middle[1]) < 0.0) {
        normal_y = -normal_y;
        normal_z = -normal_z;
        slant_y = -slant_y;
        slant_z = -slant_z;
    }

    const double hx = 0.5 * length;
    const double hy = 0.5 * slant;
    const std::array<std::array<double, 2>, 4> signs = {
        {{-1.0, -1.0}, {1.0, -1.0}, {1.0, 1.0}, {-1.0, 1.0}}
    };
    std::vector<Point> face;
    std::vector<Point> deep;

    for (const std::array<double, 2>& sign : signs) {
        const double y = centre_y + slant_y * hy * sign[1];
        const double z = centre_z + slant_z * hy * sign[1];
        face.push_back(frame_point(origin, axes, hx * sign[0], y, z));
        deep.push_back(
            frame_point(origin, axes, hx * sign[0], y - normal_y * depth, z - normal_z * depth)
        );
    }

    return {Polyline(face).closed(), Polyline(deep).closed()};
}

/// A connector's name: connector_<contact name>, or the fallback when the contact has none.
static std::string
connector_name(const InteractionContactFace& contact, const std::string& fallback) {
    return contact.name.empty() ? fallback : "connector_" + contact.name;
}

/// How the two members of a face contact come apart.
static std::vector<Vector>
pulled_apart(const Element& /*a*/, const Element& b, const InteractionContactFace& contact) {

    const std::vector<Point> points = merge_collinear(contact.polygon);
    Vector normal = compute_newell(points).normalized();
    if ((b.element_geometry_mesh().centroid() - Point::centroid(points)).dot(normal) < 0.0)
        normal = normal * -1.0;

    return {normal * -1.0, normal};
}

/// The wedge.
std::shared_ptr<JointBeamElement> JointBeamElement::wedge(
    const Element& a,
    const Element& b,
    const InteractionContactFace& contact,
    double length_margin,
    double pocket_depth,
    const std::optional<Plane>& end,
    double pin_radius,
    double pin_spacing,
    int pin_sides,
    double overshoot,
    const std::array<std::array<double, 2>, 3>& profile,
    const std::array<double, 2>& pin_offset
) {

    const std::vector<Point> points = merge_collinear(contact.polygon);
    const Line edge = top_edge(points);
    const Vector normal = compute_newell(points).normalized();
    const Vector x = edge.to_vector().normalized();
    const Vector y = (normal - x * normal.dot(x)).normalized();
    const std::array<Vector, 3> axes = {x, y, x.cross(y)};
    std::array<double, 2> stations = {
        -0.5 * edge.length() + length_margin, 0.5 * edge.length() - length_margin
    };

    if (end) {
        Point hit;
        const Point edge_centre = edge.center();
        const Line probe = Line::from_points(edge_centre, edge_centre + x);
        Intersection::line_plane(probe, *end, hit, false);
        const double station = (hit - edge_centre).dot(x);

        if (std::abs(station - stations[0]) < std::abs(station - stations[1]))
            stations[0] = station;
        else
            stations[1] = station;
    }

    const Point origin = edge.center() + x * (0.5 * (stations[0] + stations[1]));
    const double length =
        std::max(end ? stations[1] - stations[0] : edge.length() - 2.0 * length_margin, 1e-6);

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = connector_name(contact, "wedge");
    joint->is_visible = true;
    joint->targets = {a.guid(), b.guid()};
    joint->insertions = pulled_apart(a, b, contact);

    std::array<std::vector<Point>, 2> ends;

    for (const std::array<double, 2>& corner : below_top(profile, axes)) {
        ends[0].push_back(frame_point(origin, axes, -0.5 * length, corner[0], corner[1]));
        ends[1].push_back(frame_point(origin, axes, 0.5 * length, corner[0], corner[1]));
    }

    joint->parts = {{Polyline(ends[0]).closed(), Polyline(ends[1]).closed()}};

    const int count = pin_spacing > 0.0 ? std::max(static_cast<int>(length / pin_spacing), 1) : 1;

    for (int i = 0; i < count; i++) {
        const double station = -0.5 * length + (i + 0.5) * (length / count);
        const Point start = frame_point(origin, axes, station, -pin_offset[0], pin_offset[1]);
        const Point end = frame_point(origin, axes, station, pin_offset[0], pin_offset[1]);
        const Vector flat = Vector(end[0] - start[0], end[1] - start[1], 0.0).normalized();
        const Point centre = start + (end - start) * 0.5;
        const Line pin =
            Line::from_points(centre - flat * pin_offset[0], centre + flat * pin_offset[0]);
        joint->drill_lines.push_back(flush_pin(pin, {&a, &b}));
    }

    joint->line_radius = pin_radius;
    joint->chord_tolerance = sides_tolerance(pin_radius, pin_sides);
    joint->drill_overshoot = overshoot;

    const std::array<double, 2> middle = {
        (profile[0][0] + profile[1][0] + profile[2][0]) / 3.0,
        (profile[0][1] + profile[1][1] + profile[2][1]) / 3.0
    };
    const std::array<std::array<Polyline, 2>, 2> pockets = {
        wedge_pocket(origin, axes, profile[0], profile[1], middle, length, pocket_depth),
        wedge_pocket(origin, axes, profile[0], profile[2], middle, length, pocket_depth),
    };
    const Point centre = Point::centroid(points);

    for (const Element* member : {&a, &b}) {
        const Point member_centroid = member->model_geometry_mesh().centroid();
        const bool positive = (member_centroid - centre).dot(normal) >= 0.0;
        joint->cutters.push_back({positive ? pockets[1] : pockets[0]});
    }

    return joint;
}

/// The centre of the box around the contact's top edge.
static Point top_origin(const std::vector<Point>& points) {

    double top = -1e300;
    double bottom = 1e300;

    for (const Point& point : points) {
        top = std::max(top, point[2]);
        bottom = std::min(bottom, point[2]);
    }

    const double tolerance = std::max(1.0, 0.02 * (top - bottom));
    std::array<double, 3> low = {1e300, 1e300, 1e300};
    std::array<double, 3> high = {-1e300, -1e300, -1e300};

    for (const Point& point : points)
        if (top - point[2] <= tolerance)
            for (int i = 0; i < 3; i++) {
                low[i] = std::min(low[i], point[i]);
                high[i] = std::max(high[i], point[i]);
            }

    return Point(0.5 * (low[0] + high[0]), 0.5 * (low[1] + high[1]), 0.5 * (low[2] + high[2]));
}

/// The box from x0 to x1 and z0 to z1 across the width of the frame, as the loop pair at its two y faces.
static std::array<Polyline, 2> frame_box(
    const Point& origin,
    const std::array<Vector, 3>& axes,
    double x0,
    double x1,
    double width,
    double z0,
    double z1
) {

    std::array<Polyline, 2> loops;

    for (size_t side = 0; side < 2; side++) {
        const double y = side == 0 ? -0.5 * width : 0.5 * width;
        loops[side] = Polyline({frame_point(origin, axes, x0, y, z0),
                                frame_point(origin, axes, x1, y, z0),
                                frame_point(origin, axes, x1, y, z1),
                                frame_point(origin, axes, x0, y, z1)})
                          .closed();
    }

    return loops;
}

/// The frame of a plate let into two members.
static std::pair<Point, std::array<Vector, 3>>
plate_frame(const Element& rib, const InteractionContactFace& contact) {

    std::vector<Point> points = contact.polygon.get_points();

    if (contact.polygon.is_closed())
        points.pop_back();

    const Vector normal = compute_newell(points).normalized();
    const Point centre = Point::centroid(points);
    const Point toward = rib.model_geometry_mesh().centroid();
    const Vector inward(toward[0] - centre[0], toward[1] - centre[1], 0.0);
    Vector x(normal[0], normal[1], 0.0);

    if (x.magnitude() < 1e-9)
        x = inward;

    x = x.normalized();

    if (x.dot(inward) < 0.0)
        x = -x;

    const Vector z(0.0, 0.0, 1.0);

    return {top_origin(points), {x, z.cross(x).normalized(), z}};
}

/// The plate.
std::shared_ptr<FacePlanarElement> JointBeamElement::let_in_plate(
    const Element& rib,
    const InteractionContactFace& contact,
    double width,
    double back,
    double front,
    double height
) {

    const std::pair<Point, std::array<Vector, 3>> frame = plate_frame(rib, contact);
    const std::array<Polyline, 2> loops = frame_box(
        frame.first,
        frame.second,
        -back,
        front,
        width,
        -height,
        0.0
    );
    const std::shared_ptr<FacePlanarElement> plate = std::make_shared<FacePlanarElement>(
        loops[0], loops[1], contact.name.empty() ? "let_in_plate" : contact.name
    );

    return plate;
}

/// The plate let into the column and the rib.
std::shared_ptr<JointBeamElement> JointBeamElement::rectangle_plate(
    const Element& column,
    const Element& rib,
    const FacePlanarElement& plate,
    const InteractionContactFace& contact,
    double pin_radius,
    double margin_x,
    double margin_z,
    double overshoot,
    int pin_sides
) {

    const std::pair<Point, std::array<Vector, 3>> frame = plate_frame(rib, contact);
    const Point& origin = frame.first;
    const std::array<Vector, 3>& axes = frame.second;
    std::array<double, 3> low = {1e300, 1e300, 1e300};
    std::array<double, 3> high = {-1e300, -1e300, -1e300};

    for (const Polyline& loop : {plate.polylines[0], plate.polylines[1]})
        for (const Point& point : loop.get_points())
            for (size_t i = 0; i < 3; i++) {
                low[i] = std::min(low[i], (point - origin).dot(axes[i]));
                high[i] = std::max(high[i], (point - origin).dot(axes[i]));
            }

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = connector_name(contact, "rectangle_plate");
    joint->is_visible = true;
    joint->targets = {column.guid(), rib.guid(), plate.guid()};
    joint->insertions = pulled_apart(column, rib, contact);
    joint->insertions.push_back(Vector(0.0, 0.0, 1.0));

    const std::array<Polyline, 2> pocket = frame_box(
        origin,
        axes,
        low[0],
        high[0],
        high[1] - low[1],
        low[2],
        high[2] + overshoot
    );
    joint->cutters = {{pocket}, {pocket}, {}};

    const double half = 1e5;
    const std::array<std::pair<double, const Element*>, 2> pin_columns = {
        {{low[0] + margin_x * pin_radius, &column}, {high[0] - margin_x * pin_radius, &rib}}
    };

    for (const std::pair<double, const Element*>& pin_column : pin_columns)
        for (const double level : {high[2] - margin_z * pin_radius, low[2] + margin_z * pin_radius}) {
            const Point pin_start = frame_point(
                origin,
                axes,
                pin_column.first,
                -half,
                level
            );
            const Point pin_end = frame_point(
                origin,
                axes,
                pin_column.first,
                half,
                level
            );
            joint->drill_lines.push_back(
                flush_pin(Line::from_points(pin_start, pin_end), {pin_column.second})
            );
        }

    joint->line_radius = pin_radius;
    joint->chord_tolerance = sides_tolerance(pin_radius, pin_sides);
    joint->drill_overshoot = overshoot;

    return joint;
}

/// Where member's axis leaves node: one way for an end there, both for a member running through it.
static std::vector<Vector> ways_from(const EdgeStraightElement& member, const Point& node) {

    const Point first = member.axis.get_point(0);
    const Point last = member.axis.get_point(member.axis.point_count() - 1);
    const Vector along = (last - first).normalized();
    std::vector<Vector> ways;
    if (Point::distance(first, node) > 1.0)
        ways.push_back(along * -1.0);
    if (Point::distance(last, node) > 1.0)
        ways.push_back(along);

    return ways;
}

/// How far from point along (dx, dy) the ray leaves the convex outline in xy: 0 when point is not in it.
static double exit_along(const std::vector<Point>& outline, const Point& point, double dx, double dy) {

    // inside: on the inner side of every edge (counter-clockwise); then the nearest edge the ray goes out through
    double leaves = 1e300;
    for (size_t k = 0; k < outline.size(); k++) {
        const Point& p = outline[k];
        const Point& q = outline[(k + 1) % outline.size()];
        const double ex = q[0] - p[0];
        const double ey = q[1] - p[1];
        const double side = ex * (point[1] - p[1]) - ey * (point[0] - p[0]);
        if (side < -1e-6)
            return 0.0;
        const double toward = ex * dy - ey * dx;
        if (toward < -1e-12)
            leaves = std::min(leaves, side / -toward);
    }

    return leaves < 1e299 ? leaves : 0.0;
}

/// How far outline (in xy) moves along (dx, dy) before it is clear of the convex piece: where the ray from the origin leaves
/// the convex hull of their differences (piece minus outline); 0 when they do not overlap.
static double clear_along(const std::vector<Point>& piece, const std::vector<Point>& outline, double dx, double dy) {

    std::vector<Point> differences;
    for (const Point& corner : piece)
        for (const Point& point : outline)
            differences.push_back(Point(corner[0] - point[0], corner[1] - point[1], 0.0));

    return exit_along(ConvexHull::hull_2d(differences), Point(0.0, 0.0, 0.0), dx, dy);
}

/// How far member's section reaches from its axis along direction.
static double section_reach(const EdgeStraightElement& member, const Vector& direction) {

    double reach = 0.0;
    const Point base = member.axis.get_point(0);
    for (const Point& corner : member.sections().front().get_points())
        reach = std::max(reach, std::abs((corner - base).dot(direction)));

    return reach;
}

/// A closed loop through points in the plane of x and y at origin, offset along z.
static Polyline lifted(const std::vector<Point>& flat, const Point& origin, const Vector& x, const Vector& y, const Vector& z) {

    std::vector<Point> corners;
    for (const Point& corner : flat)
        corners.push_back(origin + x * corner[0] + y * corner[1] + z);
    corners.push_back(corners.front());

    return Polyline(corners);
}

std::shared_ptr<FacePlanarElement> JointBeamElement::node_plate(
    const std::vector<const EdgeStraightElement*>& members,
    const Point& node,
    const Vector& normal,
    const std::vector<double>& reaches,
    double thickness,
    double inset,
    const std::string& name,
    double offset,
    const Vector& way,
    double sweep
) {

    // each member's strip in the plane of the plate, from the node to its reach, inset from its edges: the plate is their
    // union, so all of it lies inside the members
    const Vector z = normal.normalized();
    const Vector x = (std::abs(z[2]) < 0.9 ? Vector(0.0, 0.0, 1.0) : Vector(1.0, 0.0, 0.0)).cross(z).normalized();
    const Vector y = z.cross(x);
    std::vector<Polyline> strips;
    for (size_t m = 0; m < members.size(); m++)
        for (const Vector& way : ways_from(*members[m], node)) {
            const Vector across = z.cross(way).normalized();
            const double half = section_reach(*members[m], across) - inset;
            std::vector<Point> corners;
            for (const std::array<double, 2>& corner : std::vector<std::array<double, 2>>{{0.0, -half}, {reaches[m], -half}, {reaches[m], half}, {0.0, half}, {0.0, -half}}) {
                const Vector offset = way * corner[0] + across * corner[1];
                corners.push_back(Point(offset.dot(x), offset.dot(y), 0.0));
            }
            strips.push_back(Polyline(corners));
        }

    // the plate the convex hull of them: its slot is the plate swept straight out, nothing for it to catch on
    std::vector<Point> points;
    for (const Polyline& strip : strips)
        for (const Point& point : strip.get_points())
            points.push_back(point);
    std::vector<Point> outline = ConvexHull::hull_2d(points);

    // run on along way (its way in) and kept within the members: its edge flush with their outer surface where it goes in,
    // nothing of it in the air between them
    if (sweep > 0.0) {
        // each member's wood in the plane, as it is cut so far (its miters and run-ons): the hull of its corners, a straight
        // member's outline
        std::vector<std::vector<Point>> wood;
        for (const EdgeStraightElement* member : members) {
            std::vector<Point> corners;
            for (const Point& corner : member->model_geometry_mesh().to_vertices_and_faces().first)
                corners.push_back(Point((corner - node).dot(x), (corner - node).dot(y), 0.0));
            if (corners.size() >= 3)
                wood.push_back(ConvexHull::hull_2d(corners));
        }

        // how far the plate runs along way before it has left that wood, at most sweep
        const double wx = way.dot(x);
        const double wy = way.dot(y);
        double run = 0.0;
        for (const std::vector<Point>& piece : wood)
            run = std::max(run, clear_along(piece, outline, wx, wy));
        run = std::min(run, sweep);

        // the plate: its path out that far, within the wood, so it fills the slot it leaves by and is flush with the members'
        // outer surface; the region around the node where the path parts into several
        std::vector<Point> path = outline;
        for (const Point& corner : outline)
            path.push_back(Point(corner[0] + wx * run, corner[1] + wy * run, 0.0));
        std::vector<Point> swept = ConvexHull::hull_2d(path);
        swept.push_back(swept.front());

        // the members' wood as one region: grown by half a millimetre, united and shrunk back, so the hairline between two
        // members bearing on each other closes
        Clipper2Lib::PathsD pieces;
        for (const std::vector<Point>& piece : wood) {
            Clipper2Lib::PathD ring;
            for (const Point& corner : piece)
                ring.push_back(Clipper2Lib::PointD(corner[0], corner[1]));
            pieces.push_back(ring);
        }
        const Clipper2Lib::PathsD grown = Clipper2Lib::InflatePaths(pieces, 0.5, Clipper2Lib::JoinType::Miter, Clipper2Lib::EndType::Polygon, 2.0, 6);
        const Clipper2Lib::PathsD closed = Clipper2Lib::InflatePaths(Clipper2Lib::Union(grown, Clipper2Lib::FillRule::NonZero, 6), -0.5, Clipper2Lib::JoinType::Miter, Clipper2Lib::EndType::Polygon, 2.0, 6);
        std::vector<Polyline> united;
        for (const Clipper2Lib::PathD& ring : closed) {
            std::vector<Point> corners;
            for (const Clipper2Lib::PointD& corner : ring)
                corners.push_back(Point(corner.x, corner.y, 0.0));
            corners.push_back(corners.front());
            united.push_back(Polyline(corners));
        }
        std::vector<Point> flush;
        double most = 0.0;
        for (const Polyline& ring : BooleanPolyline::compute_regions({Polyline(swept)}, united, 0)) {
            std::vector<Point> corners = ring.get_points();
            if (corners.size() > 1 && Point::distance(corners.front(), corners.back()) < 1e-9)
                corners.pop_back();
            double area = 0.0;
            for (size_t k = 0; k < corners.size(); k++)
                area += 0.5 * (corners[k][0] * corners[(k + 1) % corners.size()][1] - corners[(k + 1) % corners.size()][0] * corners[k][1]);
            if (std::abs(area) > most) {
                most = std::abs(area);
                flush = corners;
            }
        }

        // without repeated corners or corners on a straight edge, so its loft is closed
        bool dropped = true;
        while (dropped && flush.size() > 3) {
            dropped = false;
            for (size_t k = 0; k < flush.size() && flush.size() > 3; k++) {
                const Point& before = flush[(k + flush.size() - 1) % flush.size()];
                const Point& after = flush[(k + 1) % flush.size()];
                const double in_x = flush[k][0] - before[0], in_y = flush[k][1] - before[1];
                const double on_x = after[0] - flush[k][0], on_y = after[1] - flush[k][1];
                const double in_length = std::hypot(in_x, in_y), on_length = std::hypot(on_x, on_y);
                if (in_length < 0.01 || on_length < 0.01 || std::abs(in_x * on_y - in_y * on_x) < 1e-6 * in_length * on_length) {
                    flush.erase(flush.begin() + static_cast<std::ptrdiff_t>(k));
                    dropped = true;
                    break;
                }
            }
        }
        if (flush.size() >= 3 && manifold_solid(FacePlanarElement(lifted(flush, node, x, y, z * (offset - 0.5 * thickness)), lifted(flush, node, x, y, z * (offset + 0.5 * thickness)), name).element_geometry_mesh()))
            outline = flush;
    }

    return std::make_shared<FacePlanarElement>(lifted(outline, node, x, y, z * (offset - 0.5 * thickness)), lifted(outline, node, x, y, z * (offset + 0.5 * thickness)), name);
}

std::shared_ptr<JointBeamElement> JointBeamElement::slotted_plate(
    const std::vector<const EdgeStraightElement*>& members,
    const FacePlanarElement& plate,
    const Point& node,
    const Vector& way,
    const std::vector<double>& clear,
    double pin_radius,
    int pin_sides
) {

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = plate.name + "_pins";
    joint->is_visible = true;
    for (const EdgeStraightElement* member : members)
        joint->targets.push_back(member->guid());
    joint->targets.push_back(plate.guid());

    // the slot: the plate swept out along way, the path it drops in along (node_plate ran the plate on to fill the part of it in
    // wood, so the plate is flush with the members' outer surface), one cutter for every member
    const Vector out = way.normalized();
    const Polyline& bottom = plate.polylines[0];
    const Vector rise = plate.polylines[1].get_point(0) - bottom.get_point(0);
    const Vector normal = rise.normalized();
    const Vector x = (std::abs(normal[2]) < 0.9 ? Vector(0.0, 0.0, 1.0) : Vector(1.0, 0.0, 0.0)).cross(normal).normalized();
    const Vector y = normal.cross(x);
    const Point origin = bottom.get_point(0);

    // as far as it takes the plate to clear the node's members, and 20 mm more
    std::vector<std::vector<Point>> wood;
    for (const EdgeStraightElement* member : members) {
        std::vector<Point> corners;
        for (const Point& corner : member->model_geometry_mesh().to_vertices_and_faces().first)
            corners.push_back(Point((corner - origin).dot(x), (corner - origin).dot(y), 0.0));
        if (corners.size() >= 3)
            wood.push_back(ConvexHull::hull_2d(corners));
    }
    std::vector<Point> flat;
    for (const Point& corner : bottom.get_points())
        flat.push_back(Point((corner - origin).dot(x), (corner - origin).dot(y), 0.0));
    double clearing = 0.0;
    for (const std::vector<Point>& piece : wood)
        clearing = std::max(clearing, clear_along(piece, flat, out.dot(x), out.dot(y)));
    clearing = std::min(clearing + 20.0, 1500.0);
    std::vector<Point> path;
    for (const Point& corner : bottom.get_points())
        for (const double reach : {0.0, clearing}) {
            const Vector offset = corner + out * reach - origin;
            path.push_back(Point(offset.dot(x), offset.dot(y), 0.0));
        }
    const std::vector<Point> swept = ConvexHull::hull_2d(path);
    const std::array<Polyline, 2> cutter = {lifted(swept, origin, x, y, Vector(0.0, 0.0, 0.0)), lifted(swept, origin, x, y, rise)};
    for (size_t m = 0; m < members.size(); m++)
        joint->cutters.push_back({cutter});
    joint->cutters.push_back({});

    // the pins: in each member one row of two, 2 pins past clear
    const double diameter = 2.0 * pin_radius;
    for (size_t m = 0; m < members.size(); m++)
        for (const Vector& along : ways_from(*members[m], node)) {
            const Vector across = normal.cross(along).normalized();
            const double half = section_reach(*members[m], across);
            for (const double row : {2.0})
                for (const double side : {-0.45 * half, 0.45 * half}) {
                    const Point at = node + along * (clear[m] + row * diameter) + across * side;
                    const Line whole = Line::from_points(at - normal * 1e4, at + normal * 1e4);
                    const Line pin = flush_pin(whole, {members[m]});
                    if (pin.length() < whole.length() - 1.0)
                        joint->drill_lines.push_back(pin);
                }
        }
    joint->line_radius = pin_radius;
    joint->chord_tolerance = sides_tolerance(pin_radius, pin_sides);

    // the ways in: each member from the face or along the slot, the plate against way
    for (size_t m = 0; m < members.size(); m++) {
        joint->target_insertions.push_back({normal * -1.0, out});
        joint->target_legs.push_back({{}, {}});
    }
    joint->target_insertions.push_back({out * -1.0});
    joint->target_legs.push_back({{}});

    return joint;
}

/// The cross section of the tie at y: from the top down to bottom, width wide across the frame z.
static Polyline tie_section(
    const Point& origin,
    const std::array<Vector, 3>& axes,
    double y,
    double top,
    double bottom,
    double width
) {
    return Polyline({frame_point(origin, axes, top, y, -0.5 * width),
                     frame_point(origin, axes, bottom, y, -0.5 * width),
                     frame_point(origin, axes, bottom, y, 0.5 * width),
                     frame_point(origin, axes, top, y, 0.5 * width)})
        .closed();
}

/// The key.
struct ButtEnd {
    Polyline face;
    Vector out;
    Point centre;
};

/// A member as drawn, before any joint.
struct ButtMember {
    std::vector<ButtEnd> ends;
    std::vector<Polyline> sides;
    std::vector<Vector> normals;
    std::vector<Point> drawn;
    bool flat = false;
    double depth = 0.0;
    Mesh solid;
};

/// A loop's points without the closing repeat.
static std::vector<Point> loop_points(const Polyline& loop) {

    std::vector<Point> points = loop.get_points();
    if (points.size() > 1 && Point::distance(points.front(), points.back()) < 1e-9)
        points.pop_back();

    return points;
}

/// The mean of points.
static Point mean_point(const std::vector<Point>& points) {

    Vector sum(0.0, 0.0, 0.0);
    for (const Point& point : points)
        sum = sum + Vector(point[0], point[1], point[2]);
    sum = sum / (double)points.size();

    return Point(sum[0], sum[1], sum[2]);
}

/// A loop closed and its Newell normal turned away from a point inside the member.
static std::pair<Polyline, Vector> outward_loop(std::vector<Point> points, const Point& inside) {

    Vector normal = compute_newell(points).normalized();
    if (normal.dot(mean_point(points) - inside) < 0.0)
        normal = normal * -1.0;
    points.push_back(points.front());

    return {Polyline(points), normal};
}

/// A swept member.
static ButtMember swept_member(
    const std::vector<Polyline>& sections, const std::vector<Point>& axis, const Mesh& solid
) {

    ButtMember member;
    member.solid = solid;
    member.drawn = axis;
    if (sections.empty() || axis.size() < 2)
        return member;

    for (size_t j = 0; j + 1 < sections.size(); j++) {
        const std::vector<Point> near = loop_points(sections[j]);
        const std::vector<Point> far = loop_points(sections[j + 1]);
        std::vector<Point> both = near;
        both.insert(both.end(), far.begin(), far.end());
        const Point centre = mean_point(both);
        for (size_t k = 0; k < near.size(); k++) {
            const size_t next = (k + 1) % near.size();
            const std::pair<Polyline, Vector> side =
                outward_loop({near[k], near[next], far[next], far[k]}, centre);
            member.sides.push_back(side.first);
            member.normals.push_back(side.second);
        }
    }

    const std::vector<Point> first = loop_points(sections.front());
    const std::vector<Point> last = loop_points(sections.back());
    member.ends.push_back({sections.front(), (axis[0] - axis[1]).normalized(), mean_point(first)});
    member.ends.push_back(
        {sections.back(),
         (axis[axis.size() - 1] - axis[axis.size() - 2]).normalized(),
         mean_point(last)}
    );

    for (const Point& a : first)
        for (const Point& b : first)
            member.depth = std::max(member.depth, Point::distance(a, b) / std::sqrt(2.0));

    return member;
}

/// A member from a beam, a column or a plate as drawn.
static ButtMember butt_member(const Element& element) {

    if (const EdgeStraightElement* beam = dynamic_cast<const EdgeStraightElement*>(&element))
        return swept_member(
            beam->sections(), beam->axis.get_points(), beam->element_geometry_mesh()
        );

    const FacePlanarElement* plate = dynamic_cast<const FacePlanarElement*>(&element);
    if (!plate)
        throw std::invalid_argument("A butt joins beams, columns and plates");

    ButtMember member;
    member.solid = plate->element_geometry_mesh();
    member.flat = true;
    const std::vector<Point> bottom = loop_points(plate->polylines[0]);
    const std::vector<Point> top = loop_points(plate->polylines[1]);
    std::vector<Point> both = bottom;
    both.insert(both.end(), top.begin(), top.end());
    const Point centre = mean_point(both);
    member.depth = Point::distance(mean_point(bottom), mean_point(top));

    for (size_t i = 0; i < bottom.size(); i++)
        member.drawn.push_back(bottom[i] + (top[i] - bottom[i]) * 0.5);

    for (const std::vector<Point>* face : {&bottom, &top}) {
        const std::pair<Polyline, Vector> side = outward_loop(*face, centre);
        member.sides.push_back(side.first);
        member.normals.push_back(side.second);
    }
    for (size_t i = 0; i < bottom.size(); i++) {
        const size_t next = (i + 1) % bottom.size();
        const std::pair<Polyline, Vector> end =
            outward_loop({bottom[i], bottom[next], top[next], top[i]}, centre);
        member.ends.push_back(
            {end.first, end.second, mean_point({bottom[i], bottom[next], top[next], top[i]})}
        );
    }

    return member;
}

/// Where an end's line, through its centre along its direction, meets the line or polygon the other member was drawn on.
static std::optional<std::array<double, 2>>
meeting(const ButtEnd& end, const ButtMember& other, double reach) {

    if (other.flat) {
        const Plane plane = Plane::from_points(other.drawn);
        const double along = end.out.dot(plane.z_axis());

        // in its plane, an edge on edge: halfway to where the end's line crosses the polygon's rim nearest the end, clear of its corners, where side_side_inplane meets
        if (std::abs(along) < 0.05) {
            if (std::abs((end.centre - plane.origin()).dot(plane.z_axis())) > 0.5 * other.depth)
                return std::nullopt;
            std::optional<std::array<double, 2>> crossing;
            for (size_t i = 0; i < other.drawn.size(); i++) {
                const Point& start = other.drawn[i];
                const Vector edge = other.drawn[(i + 1) % other.drawn.size()] - start;
                const Vector normal = edge.cross(plane.z_axis());
                const double facing = end.out.dot(normal);
                if (std::abs(facing) < 1e-9)
                    continue;
                const double t = (start - end.centre).dot(normal) / facing;
                const double s = (end.centre + end.out * t - start).dot(edge) / edge.dot(edge);
                const double margin = 0.5 * other.depth / edge.magnitude();
                if (s > margin && s < 1.0 - margin &&
                    (!crossing || std::abs(t) < 2.0 * std::abs((*crossing)[0])))
                    crossing = std::array<double, 2>{0.5 * t, 0.0};
            }
            return crossing;
        }
        const double t = (plane.origin() - end.centre).dot(plane.z_axis()) / along;
        const Point point = end.centre + end.out * t;
        std::vector<Point> flat;
        for (const Point& corner : other.drawn)
            flat.emplace_back(
                (corner - plane.origin()).dot(plane.x_axis()),
                (corner - plane.origin()).dot(plane.y_axis()),
                0.0
            );
        if (Polyline(flat).point_in_polygon_2d(Point(
                (point - plane.origin()).dot(plane.x_axis()),
                (point - plane.origin()).dot(plane.y_axis()),
                0.0
            )))
            return std::array<double, 2>{t, 0.0};
        std::vector<Point> loop = other.drawn;
        loop.push_back(loop.front());
        size_t edge = 0;
        Point closest;
        return std::array<double, 2>{
            t, Polyline(loop).closest_distance_and_point(point, edge, closest)
        };
    }

    std::optional<std::array<double, 2>> best;
    for (size_t j = 0; j + 1 < other.drawn.size(); j++) {
        const Vector span = other.drawn[j + 1] - other.drawn[j];
        const double length = span.magnitude();
        const Vector along = span / length;
        const double cosine = end.out.dot(along);
        const Vector gap = other.drawn[j] - end.centre;

        // in line, an end on an end: halfway to the other's nearer end, where side_side_inplane meets
        if (1.0 - std::abs(cosine) < 1e-6) {
            const bool facing = cosine > 0.0 ? j == 0 : j + 2 == other.drawn.size();
            if (!facing)
                continue;
            const Point& tip = cosine > 0.0 ? other.drawn[j] : other.drawn[j + 1];
            const Vector across = gap - end.out * gap.dot(end.out);
            const std::array<double, 2> met = {
                0.5 * (tip - end.centre).dot(end.out), across.magnitude()
            };
            if (!best || met[1] < (*best)[1])
                best = met;
            continue;
        }
        const double t = (gap.dot(end.out) - cosine * gap.dot(along)) / (1.0 - cosine * cosine);
        const double low = j == 0 ? -reach : 0.0;
        const double high = j + 2 == other.drawn.size() ? length + reach : length;
        const double s = std::clamp((end.out * t - gap).dot(along), low, high);
        const double miss = Point::distance(end.centre + end.out * t, other.drawn[j] + along * s);
        if (!best || miss < (*best)[1])
            best = std::array<double, 2>{t, miss};
    }

    return best;
}

/// The member's end that reaches the other.
static std::optional<size_t>
reaching_end(const ButtMember& member, const ButtMember& other, double reach) {

    std::optional<size_t> found;
    double nearest = std::numeric_limits<double>::max();
    for (size_t i = 0; i < member.ends.size(); i++) {
        const std::optional<std::array<double, 2>> met = meeting(member.ends[i], other, reach);
        const double across = other.flat ? reach : 0.5 * std::max(member.depth, other.depth);
        if (met && std::abs((*met)[0]) <= reach && (*met)[1] <= across &&
            std::abs((*met)[0]) < nearest) {
            nearest = std::abs((*met)[0]);
            found = i;
        }
    }

    return found;
}

/// The member's long face an end's line crosses, turned toward the end (facing) or away from it.
static std::optional<Plane>
crossed_side(const ButtMember& member, const ButtEnd& end, bool facing, double reach) {

    std::optional<Plane> found;
    double best_miss = std::numeric_limits<double>::max();
    double best_t = std::numeric_limits<double>::max();
    for (size_t i = 0; i < member.sides.size(); i++) {
        const Vector& normal = member.normals[i];
        const double along = end.out.dot(normal);
        if ((facing ? -along : along) < 0.05)
            continue;
        const std::vector<Point> corners = loop_points(member.sides[i]);
        const Plane plane = Plane::from_point_normal(corners[0], normal);
        const double t = (plane.origin() - end.centre).dot(normal) / along;
        const Point point = end.centre + end.out * t;
        std::vector<Point> flat;
        for (const Point& corner : corners)
            flat.emplace_back(
                (corner - plane.origin()).dot(plane.x_axis()),
                (corner - plane.origin()).dot(plane.y_axis()),
                0.0
            );
        size_t edge = 0;
        Point closest;
        const double miss = Polyline(flat).point_in_polygon_2d(Point(
                                (point - plane.origin()).dot(plane.x_axis()),
                                (point - plane.origin()).dot(plane.y_axis()),
                                0.0
                            ))
                                ? 0.0
                                : member.sides[i].closest_distance_and_point(point, edge, closest);
        if (miss > reach)
            continue;
        if (miss < best_miss - 1e-6 ||
            (std::abs(miss - best_miss) <= 1e-6 && std::abs(t) < best_t)) {
            best_miss = miss;
            best_t = std::abs(t);
            found = plane;
        }
    }

    return found;
}

/// What an end gains and loses to stop on a plane.
static std::array<InteractionFeatureSolid, 2>
end_cut(const ButtEnd& end, const Plane& plane, double size) {

    const Vector normal =
        plane.z_axis().dot(end.out) > 0.0 ? plane.z_axis() : plane.z_axis() * -1.0;
    const std::vector<Point> corners = loop_points(end.face);
    double short_of = 0.0;
    double radius = 0.0;
    for (const Point& corner : corners) {
        short_of = std::max(short_of, (plane.origin() - corner).dot(normal) / end.out.dot(normal));
        radius = std::max(radius, Point::distance(corner, end.centre));
    }

    std::array<InteractionFeatureSolid, 2> cut;
    if (short_of > 1e-6)
        cut[0] = InteractionFeatureSolid(
            Mesh::loft({end.face}, {end.face.translated(end.out * (short_of + size))}, true),
            SolidOperation::add
        );

    const Plane beyond = Plane::from_point_normal(
        end.centre - normal * (end.centre - plane.origin()).dot(normal), normal
    );
    const double half = (radius + 2.0 * size) / std::max(end.out.dot(normal), 0.1);
    const Polyline square = Polyline::rectangle(
        beyond.origin() - beyond.x_axis() * half - beyond.y_axis() * half,
        beyond.x_axis(),
        beyond.y_axis(),
        2.0 * half,
        2.0 * half
    );
    cut[1] = InteractionFeatureSolid(
        Mesh::loft({square}, {square.translated(normal * (short_of + radius + 4.0 * size))}, true),
        SolidOperation::subtract
    );

    return cut;
}

/// How a butt resolves the case its members' ends make.
enum class ButtMode {
    automatic,
    side_side,
    top_side,
    top_side_end,
    cross,
};

/// The butt of two members in a mode.
static std::shared_ptr<JointBeamElement> butt_joint(
    const Element& a,
    const Element& b,
    double reach,
    ButtMode mode,
    const std::optional<Plane>& lap = std::nullopt
) {

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->is_butt = true;
    joint->targets = {a.guid(), b.guid()};

    const std::array<ButtMember, 2> members = {butt_member(a), butt_member(b)};
    const double size = std::max(members[0].depth, members[1].depth);
    const double within = reach > 0.0 ? reach : size;
    std::array<std::optional<size_t>, 2> ends = {
        reaching_end(members[0], members[1], within), reaching_end(members[1], members[0], within)
    };

    // top_side asked: only the second member's end, on the first, wherever the first's own end lies
    if (mode == ButtMode::top_side && ends[1])
        ends[0] = std::nullopt;

    // no end reaching, or a cross asked: a cross when the solids share wood, nothing when they do not touch
    if (mode == ButtMode::cross || (!ends[0] && !ends[1])) {
        if (solid_boolean(members[0].solid, members[1].solid, SolidOperation::intersect)
                .number_of_faces() == 0)
            return nullptr;
        joint->configuration = ButtConfiguration::cross;
        joint->name = "cross";

        // two beams crossing, a lap: on the lap plane, by default halfway between their axes, the first loses the second's wood in front of it
        if (members[0].flat || members[1].flat)
            return joint;
        const std::array<Vector, 2> axes = {
            members[0].ends[1].centre - members[0].ends[0].centre,
            members[1].ends[1].centre - members[1].ends[0].centre
        };
        const Vector across = axes[0].cross(axes[1]);
        if (across.magnitude() < 1e-6 * axes[0].magnitude() * axes[1].magnitude())
            return joint;
        const Vector halfway = across.normalized();
        const Plane plane =
            lap ? *lap
                : Plane::from_point_normal(
                      members[0].ends[0].centre +
                          halfway * (0.5 * (members[1].ends[0].centre - members[0].ends[0].centre)
                                               .dot(halfway)),
                      halfway
                  );
        const Point origin = plane.origin();
        const Vector normal = plane.z_axis();
        const double half = axes[0].magnitude() + axes[1].magnitude() + 4.0 * size;
        const Polyline square = Polyline::rectangle(
            origin - plane.x_axis() * half - plane.y_axis() * half,
            plane.x_axis(),
            plane.y_axis(),
            2.0 * half,
            2.0 * half
        );
        for (size_t i = 0; i < 2; i++) {
            const Mesh side =
                Mesh::loft({square}, {square.translated(normal * (i == 0 ? half : -half))}, true);
            joint->butt_solids[i] = InteractionFeatureSolid(
                solid_boolean(members[1 - i].solid, side, SolidOperation::intersect),
                SolidOperation::subtract
            );
        }
        return joint;
    }

    // one end: top_side, the end stopping on the other's face that looks at it
    if (!ends[0] || !ends[1]) {
        const size_t on = ends[0] ? 0 : 1;
        joint->configuration = ButtConfiguration::top_side;
        joint->butt_planes[on] =
            crossed_side(members[1 - on], members[on].ends[*ends[on]], true, within);
    }

    // both ends: nearly in line, both on the plane halfway, side_side_inplane when in line or in one plane, else a shallow side_side_outplane;
    if (ends[0] && ends[1]) {
        const ButtEnd& end_a = members[0].ends[*ends[0]];
        const ButtEnd& end_b = members[1].ends[*ends[1]];
        const double cosine = end_a.out.dot(end_b.out);
        if (cosine < -0.9) {
            const bool coplanar =
                members[0].flat && members[1].flat &&
                std::abs(Plane::from_points(members[0].drawn)
                             .z_axis()
                             .dot(Plane::from_points(members[1].drawn).z_axis())) > 0.996;
            joint->configuration = cosine < -0.996 || coplanar
                                       ? ButtConfiguration::side_side_inplane
                                       : ButtConfiguration::side_side_outplane;
            const Point middle = end_a.centre + (end_b.centre - end_a.centre) * 0.5;
            const Plane halfway =
                Plane::from_point_normal(middle, (end_a.out - end_b.out).normalized());
            joint->butt_planes = {halfway, halfway};
        } else if (mode == ButtMode::top_side_end ||
                   (mode != ButtMode::side_side &&
                    std::abs(cosine) < std::sin(10.0 * Tolerance::TO_RADIANS))) {
            joint->configuration = ButtConfiguration::top_side;
            joint->butt_planes[0] = crossed_side(members[1], end_a, false, within);
            joint->butt_planes[1] = crossed_side(members[0], end_b, true, within);
        } else {
            joint->configuration = ButtConfiguration::side_side_outplane;
            const std::optional<Plane> outer_a = crossed_side(members[0], end_b, false, within);
            const std::optional<Plane> inner_a = crossed_side(members[0], end_b, true, within);
            const std::optional<Plane> outer_b = crossed_side(members[1], end_a, false, within);
            const std::optional<Plane> inner_b = crossed_side(members[1], end_a, true, within);
            if (outer_a && inner_a && outer_b && inner_b) {
                const std::optional<Line> outer = Intersection::plane_plane(*outer_a, *outer_b);
                const std::optional<Line> inner = Intersection::plane_plane(*inner_a, *inner_b);
                if (outer && inner) {
                    const Vector normal =
                        outer->to_direction().cross(inner->start() - outer->start());
                    if (normal.magnitude() > 1e-9) {
                        const Plane halfway =
                            Plane::from_point_normal(outer->start(), normal.normalized());
                        joint->butt_planes = {halfway, halfway};
                    }
                }
            }
        }
    }

    const std::array<std::string, 5> names = {
        "none", "cross", "top_side", "side_side_outplane", "side_side_inplane"
    };
    joint->name = names[(size_t)joint->configuration];

    const std::array<const Element*, 2> elements = {&a, &b};
    for (size_t i = 0; i < 2; i++) {
        if (!ends[i] || !joint->butt_planes[i])
            continue;
        const std::array<InteractionFeatureSolid, 2> cut =
            end_cut(members[i].ends[*ends[i]], *joint->butt_planes[i], size);
        joint->butt_ends[i] = (int)*ends[i];
        joint->butt_extensions[i] = cut[0];
        joint->butt_solids[i] = cut[1];
        if (const FacePlanarElement* plate = dynamic_cast<const FacePlanarElement*>(elements[i])) {
            const std::array<Mesh, 2> edge =
                JointBeamElement::plate_end(*plate, *ends[i], {{*ends[i], *joint->butt_planes[i]}}, size);
            joint->butt_extensions[i] = InteractionFeatureSolid(edge[0], SolidOperation::add);
            joint->butt_solids[i] = InteractionFeatureSolid(edge[1], SolidOperation::subtract);
        }
    }

    return joint;
}

namespace {

/// Project a point onto a plane's local xy coordinates.
Point plane_xy(const Plane& plane, const Point& point) {
    return Point(
        (point - plane.origin()).dot(plane.x_axis()),
        (point - plane.origin()).dot(plane.y_axis()),
        0.0
    );
}

/// Loft a sheared prism across a plate's mid-plane from a 2D outline.
Mesh plate_end_prism(
    const Plane& middle,
    std::vector<Point> outline,
    double half,
    const Vector& shear
) {

    double area = 0.0;
    for (size_t k = 0; k < outline.size(); k++)
        area += outline[k][0] * outline[(k + 1) % outline.size()][1] -
                outline[(k + 1) % outline.size()][0] * outline[k][1];

    if (area < 0.0)
        std::reverse(outline.begin(), outline.end());

    std::vector<Point> bottom;
    std::vector<Point> top;
    for (const Point& corner : outline) {
        bottom.push_back(
            middle.origin() + middle.x_axis() * corner[0] + middle.y_axis() * corner[1] +
            (middle.z_axis() + shear) * half
        );
        top.push_back(
            middle.origin() + middle.x_axis() * corner[0] + middle.y_axis() * corner[1] -
            (middle.z_axis() + shear) * half
        );
    }

    bottom.push_back(bottom.front());
    top.push_back(top.front());

    return Mesh::loft({Polyline(bottom)}, {Polyline(top)}, true);
}

/// Intersect two lines in the xy plane given by two points each.
std::optional<Point>
line_crossing_2d(const std::array<Point, 2>& first, const std::array<Point, 2>& second) {

    const Vector u = first[1] - first[0];
    const Vector v = second[1] - second[0];
    const double denominator = u[0] * v[1] - u[1] * v[0];
    if (std::abs(denominator) < 1e-9 * u.magnitude() * v.magnitude())
        return std::nullopt;

    const Vector gap = second[0] - first[0];

    return first[0] + u * ((gap[0] * v[1] - gap[1] * v[0]) / denominator);
}

}

std::array<Mesh, 2> JointBeamElement::plate_end(
    const FacePlanarElement& plate, size_t end, const std::map<size_t, Plane>& planes, double overshoot
) {

    const ButtMember member = butt_member(plate);
    const size_t count = member.drawn.size();
    const Plane middle = Plane::from_points(member.drawn);

    // on to: the plane's line overshoot past it and past the lean when that runs out
    std::vector<std::array<Point, 2>> drawn(count);
    std::vector<std::optional<std::array<Point, 2>>> cut(count);
    std::vector<std::array<Point, 2>> bound(count);
    std::vector<Vector> outward(count);
    std::vector<Vector> slant(count, Vector(0.0, 0.0, 0.0));
    std::vector<bool> runs(count, false);
    for (size_t j = 0; j < count; j++) {
        drawn[j] = {plane_xy(middle, member.drawn[j]), plane_xy(middle, member.drawn[(j + 1) % count])};
        bound[j] = drawn[j];
        outward[j] = Vector(
                         member.ends[j].out.dot(middle.x_axis()),
                         member.ends[j].out.dot(middle.y_axis()),
                         0.0
        )
                         .normalized();
        if (!planes.contains(j))
            continue;
        const std::optional<Line> line = Intersection::plane_plane(planes.at(j), middle);
        if (!line)
            continue;
        cut[j] = std::array<Point, 2>{plane_xy(middle, line->start()), plane_xy(middle, line->end())};
        const Vector out = middle.x_axis() * outward[j][0] + middle.y_axis() * outward[j][1];
        slant[j] =
            out * (-planes.at(j).z_axis().dot(middle.z_axis()) / planes.at(j).z_axis().dot(out));
        const double past = overshoot + 0.5 * member.depth * slant[j].magnitude();
        const std::array<Point, 2> moved = {
            (*cut[j])[0] + outward[j] * past, (*cut[j])[1] + outward[j] * past
        };
        for (const Point& corner : drawn[j]) {
            const Vector along = (*cut[j])[1] - (*cut[j])[0];
            const Point foot =
                (*cut[j])[0] + along * ((corner - (*cut[j])[0]).dot(along) / along.dot(along));
            runs[j] =
                runs[j] ||
                (foot - corner).dot(outward[j]) + 0.5 * member.depth * slant[j].magnitude() > 1e-6;
        }
        if (runs[j])
            bound[j] = moved;
    }
    std::array<Mesh, 2> result;
    if (!cut[end])
        return result;

    const size_t before = (end + count - 1) % count;
    const size_t after = (end + 1) % count;
    if (runs[end]) {
        const std::array<std::optional<Point>, 4> corners = {
            line_crossing_2d(drawn[end], bound[before]),
            line_crossing_2d(drawn[end], bound[after]),
            line_crossing_2d(bound[end], bound[after]),
            line_crossing_2d(bound[end], bound[before])
        };
        if (corners[0] && corners[1] && corners[2] && corners[3])
            result[0] = plate_end_prism(
                middle,
                {*corners[0], *corners[1], *corners[2], *corners[3]},
                0.5 * member.depth,
                Vector(0.0, 0.0, 0.0)
            );
    }

    const std::array<Point, 2>& line = *cut[end];
    const Vector tangent = (line[1] - line[0]).normalized();
    const Point middle_point = drawn[end][0] + (drawn[end][1] - drawn[end][0]) * 0.5;
    const Point foot = line[0] + tangent * (middle_point - line[0]).dot(tangent);
    double reach = overshoot;
    double area = 0.0;
    for (size_t k = 0; k < count; k++) {
        reach = std::max(reach, 4.0 * Point::distance(drawn[k][0], middle_point));
        area += drawn[k][0][0] * drawn[k][1][1] - drawn[k][1][0] * drawn[k][0][1];
    }
    std::vector<Point> box = {
        foot - tangent * reach,
        foot + tangent * reach,
        foot + tangent * reach + outward[end] * reach,
        foot - tangent * reach + outward[end] * reach
    };
    for (const size_t neighbour : {before, after}) {
        const Vector first = neighbour == after ? drawn[end][1] - drawn[end][0]
                                                : drawn[neighbour][1] - drawn[neighbour][0];
        const Vector second = neighbour == after ? drawn[neighbour][1] - drawn[neighbour][0]
                                                 : drawn[end][1] - drawn[end][0];
        const bool concave = (first[0] * second[1] - first[1] * second[0]) * area < 0.0;
        if (!cut[neighbour] || !concave)
            continue;
        const Vector along = (*cut[neighbour])[1] - (*cut[neighbour])[0];
        Vector normal = Vector(-along[1], along[0], 0.0);
        if (normal.dot(outward[neighbour]) < 0.0)
            normal = normal * -1.0;
        std::vector<Point> clipped;
        for (size_t k = 0; k < box.size(); k++) {
            const Point& p = box[k];
            const Point& q = box[(k + 1) % box.size()];
            const double sp = normal.dot(p - (*cut[neighbour])[0]);
            const double sq = normal.dot(q - (*cut[neighbour])[0]);
            if (sp >= 0.0)
                clipped.push_back(p);
            if ((sp >= 0.0) != (sq >= 0.0))
                clipped.push_back(p + (q - p) * (sp / (sp - sq)));
        }
        box = clipped;
    }
    if (box.size() > 2)
        result[1] = plate_end_prism(
            middle,
            box,
            0.5 * member.depth + overshoot,
            slant[end]
        );

    return result;
}

std::shared_ptr<JointBeamElement> JointBeamElement::butt(const Element& a, const Element& b, double reach) {

    return butt_joint(a, b, reach, ButtMode::automatic);
}

std::shared_ptr<JointBeamElement>
JointBeamElement::butt_side_side(const Element& a, const Element& b, double reach) {

    return butt_joint(a, b, reach, ButtMode::side_side);
}

std::shared_ptr<JointBeamElement>
JointBeamElement::butt_top_side_end(const Element& top, const Element& side, double reach) {

    return butt_joint(top, side, reach, ButtMode::top_side_end);
}

std::shared_ptr<JointBeamElement>
JointBeamElement::butt_top_side(const Element& top, const Element& side, double reach) {

    return butt_joint(top, side, reach, ButtMode::top_side);
}

std::shared_ptr<JointBeamElement> JointBeamElement::butt_cross(const Element& a, const Element& b) {

    return butt_joint(a, b, 0.0, ButtMode::cross);
}

std::shared_ptr<JointBeamElement>
JointBeamElement::butt_cross(const Element& a, const Element& b, const Plane& lap) {

    return butt_joint(a, b, 0.0, ButtMode::cross, lap);
}

std::shared_ptr<JointBeamElement> JointBeamElement::butterfly_key(
    const Element& a,
    const Element& b,
    const InteractionContactFace& contact,
    double top,
    double length,
    double head_length,
    double head_width,
    double neck_width,
    double depth,
    double end_depth,
    double pocket_depth,
    double overshoot
) {

    std::vector<Point> points = contact.polygon.get_points();

    if (contact.polygon.is_closed())
        points.pop_back();

    const Vector normal = compute_newell(points).normalized();
    const Vector x(0.0, 0.0, -1.0);
    const Vector y = Vector(normal[0], normal[1], 0.0).normalized();
    const std::array<Vector, 3> axes = {x, y, x.cross(y)};
    const Point origin = top_origin(points);
    const double half = 0.5 * length;
    const double neck = half - head_length;

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = connector_name(contact, "butterfly_key");
    joint->is_visible = true;
    joint->targets = {a.guid(), b.guid()};
    joint->insertions = pulled_apart(a, b, contact);

    const std::array<std::array<double, 3>, 4> pieces = {
        {{-half, -neck, head_width},
         {-neck, 0.0, neck_width},
         {0.0, neck, neck_width},
         {neck, half, head_width}}
    };

    for (const std::array<double, 3>& piece : pieces) {
        const double bottom0 = top + depth + (end_depth - depth) * std::abs(piece[0]) / half;
        const double bottom1 = top + depth + (end_depth - depth) * std::abs(piece[1]) / half;
        joint->parts.push_back(
            {tie_section(origin, axes, piece[0], top, bottom0, piece[2]),
             tie_section(origin, axes, piece[1], top, bottom1, piece[2])}
        );
    }

    const double floor = top + pocket_depth;
    const std::vector<std::array<Polyline, 2>> negative = {
        {tie_section(origin, axes, -half, top, floor, head_width),
         tie_section(origin, axes, -neck, top, floor, head_width)},
        {tie_section(origin, axes, -neck, top, floor, neck_width),
         tie_section(origin, axes, overshoot, top, floor, neck_width)},
    };
    const std::vector<std::array<Polyline, 2>> positive = {
        {tie_section(origin, axes, neck, top, floor, head_width),
         tie_section(origin, axes, half, top, floor, head_width)},
        {tie_section(origin, axes, -overshoot, top, floor, neck_width),
         tie_section(origin, axes, neck, top, floor, neck_width)},
    };

    for (const Element* member : {&a, &b}) {
        const Point member_centroid = member->model_geometry_mesh().centroid();
        joint->cutters.push_back((member_centroid - origin).dot(y) < 0.0 ? negative : positive);
    }

    return joint;
}

// ═══════════════════════════════════════════════════════════════════════════
// Column head
// ═══════════════════════════════════════════════════════════════════════════

/// One beam of a column head as its own solid gives it. Levels run up the column from its head, distances along the beam out from the column's axis.
struct HeadBeam {
    const EdgeStraightElement* beam = nullptr; // The beam.
    size_t target = 0; // Its place among the joint's targets.
    Vector out; // Level unit from the column's axis towards the beam's far end.
    double width = 0.0; // Across the beam.
    double low = 0.0; // Level of its underside.
    double high = 0.0; // Level of its top.
    double start = 0.0; // Distance of the end of its stock nearest the column.
    double far = 0.0; // Distance of its other end.
};

/// A square of half side `size` cut by half planes, in order around.
static std::vector<std::array<double, 2>>
head_region(double size, const std::vector<std::array<double, 3>>& halves) {

    std::vector<std::array<double, 2>> plan = {
        {-size, -size}, {size, -size}, {size, size}, {-size, size}
    };

    for (const std::array<double, 3>& half : halves) {
        std::vector<std::array<double, 2>> kept;
        for (size_t i = 0; i < plan.size(); i++) {
            const std::array<double, 2>& a = plan[i];
            const std::array<double, 2>& b = plan[(i + 1) % plan.size()];
            const double from = half[2] - half[0] * a[0] - half[1] * a[1];
            const double to = half[2] - half[0] * b[0] - half[1] * b[1];
            if (from >= 0.0)
                kept.push_back(a);
            if ((from > 0.0 && to < 0.0) || (from < 0.0 && to > 0.0)) {
                const double t = from / (from - to);
                kept.push_back({a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1])});
            }
        }
        plan = kept;
    }

    return plan;
}

/// A plan's prism between two levels, as a connector's pair of loops.
static std::array<Polyline, 2> head_prism(
    const std::vector<std::array<double, 2>>& plan,
    const Point& origin,
    const Vector& x,
    const Vector& y,
    const Vector& z,
    double low,
    double high
) {

    std::array<Polyline, 2> loops;
    for (size_t side = 0; side < 2; side++) {
        std::vector<Point> ring;
        for (const std::array<double, 2>& point : plan)
            ring.push_back(origin + x * point[0] + y * point[1] + z * (side == 0 ? low : high));
        ring.push_back(ring.front());
        loops[side] = Polyline(ring);
    }

    return loops;
}

namespace {

/// Throw a column_head validation error naming the offending beam.
[[noreturn]] void fail_head_beam(const EdgeStraightElement& beam, const std::string& reason) {
    throw std::invalid_argument(fmt::format("column_head: beam {} {}", beam.name, reason));
}

/// Component of `point - head` perpendicular to the column axis `z`.
Vector head_level_offset(const Point& point, const Point& head, const Vector& z) {

    const Vector offset = point - head;

    return offset - z * offset.dot(z);
}

/// Canonical orientation of a line direction, first non-zero coordinate positive.
Vector head_line_direction(const Vector& out) {

    for (size_t i = 0; i < 3; i++)
        if (std::abs(out[i]) > 1e-6)
            return out[i] < 0.0 ? out * -1.0 : out;

    return out;
}

/// Accumulator for column head slot plans by floor level and their cutter prisms.
struct HeadColumnSlot {
    Point origin; // Column axis at beam top level.
    Vector x_axis; // Main beam direction.
    Vector y_axis; // Perpendicular level direction.
    Vector z; // Outward column axis.
    double top = 0.0; // Beam top level.
    double cut_high = 0.0; // Upper level of column slot cuts.
    std::map<long long, Clipper2Lib::PathsD> plans; // 2D slot plans keyed by millimetre-thousandths floor.
    std::vector<std::array<Polyline, 2>> prisms; // 3D slot cutter loop pairs.
};

/// Add a plan at orientation `turn` and floor `low` to the column slot.
void add_column_slot_cut(
    HeadColumnSlot& slot,
    const std::vector<std::array<double, 2>>& plan,
    double turn,
    double low
) {

    if (plan.size() < 3)
        return;

    Clipper2Lib::PathD path;
    for (const std::array<double, 2>& point : plan)
        path.push_back({turn * point[0], turn * point[1]});

    slot.plans[std::llround(low * 1e3)].push_back(path);
    slot.prisms.push_back(head_prism(
        plan,
        slot.origin,
        slot.x_axis * turn,
        slot.y_axis * turn,
        slot.z,
        low - slot.top,
        slot.cut_high
    ));
}

/// Plan coordinates at `(along, across)` in the 2D basis `axes = {u, w}`.
std::array<double, 2>
head_tail_corner(const std::array<std::array<double, 2>, 2>& axes, double along, double across) {
    return {
        across * axes[1][0] + along * axes[0][0],
        across * axes[1][1] + along * axes[0][1]
    };
}

/// Throw a column_head validation error for a secondary beam at `angle` degrees.
[[noreturn]] void
refuse_secondary_beam(const HeadBeam& secondary, double angle, const std::string& reason) {
    throw std::invalid_argument(fmt::format(
        "column_head: beam {} at {:.1f} degrees to the main beams {}",
        secondary.beam->name,
        angle,
        reason
    ));
}

/// Frame of one side of a column head, oriented with its tongue on +y.
struct HeadSideFrame {
    Point origin; // Column axis at beam top level.
    Vector x; // Side x axis (`x_axis * turn`).
    Vector y; // Side y axis (`y_axis * turn`).
    Vector z; // Outward column axis.
    double size = 0.0; // Half-side of clipping plan square.
};

/// Destination and vertical span for prism cuts on one member of a column head.
struct HeadCutTarget {
    HeadSideFrame frame; // Side coordinate frame and clipping size.
    double low = 0.0; // Lower z offset from origin.
    double high = 0.0; // Upper z offset from origin.
    std::vector<std::array<Polyline, 2>>* cuts = nullptr; // Target cutter list.
};

/// Clip a half-plane region and append its prism to `target` when non-empty.
void add_head_cut(const HeadCutTarget& target, const std::vector<std::array<double, 3>>& halves) {

    const std::vector<std::array<double, 2>> plan = head_region(target.frame.size, halves);
    if (plan.size() >= 3)
        target.cuts->push_back(head_prism(
            plan,
            target.frame.origin,
            target.frame.x,
            target.frame.y,
            target.frame.z,
            target.low,
            target.high
        ));
}

/// Loft the stock extension mesh a short beam gains between `levels` relative to the head origin.
Mesh head_gain_mesh(
    const HeadSideFrame& frame,
    const std::vector<std::array<double, 2>>& plan,
    const std::array<double, 2>& levels
) {

    const std::array<Polyline, 2> loops = head_prism(
        plan,
        frame.origin,
        frame.x,
        frame.y,
        frame.z,
        levels[0],
        levels[1]
    );

    return Mesh::loft({loops[0]}, {loops[1]}, true);
}

}

/// A beam read from its own solid in the frame of the column's head; throws naming the beam when it can not join it.
static HeadBeam read_head_beam(
    const EdgeStraightElement& beam,
    size_t target,
    const Point& head,
    const Vector& z,
    double radius
) {

    if (beam.axis.segment_count() != 1)
        fail_head_beam(beam, "is not straight");

    const std::array<Point, 2> ends = {beam.axis.get_point(0), beam.axis.get_point(1)};
    const std::array<Vector, 2> offsets = {
        head_level_offset(ends[0], head, z), head_level_offset(ends[1], head, z)
    };
    const size_t near_end = offsets[0].magnitude() <= offsets[1].magnitude() ? 0 : 1;
    const Vector near_offset = offsets[near_end];
    const Vector far_offset = offsets[1 - near_end];

    // square to the column, and aimed at its axis
    const Vector along = (ends[1 - near_end] - ends[near_end]).normalized();
    const double tilt = std::asin(std::min(1.0, std::abs(along.dot(z)))) * Tolerance::TO_DEGREES;
    if (tilt > 0.1)
        fail_head_beam(beam, fmt::format("is tilted {:.2f} degrees off square to the column", tilt));

    const Vector out = (far_offset - near_offset).normalized();
    const double miss = std::abs(near_offset.cross(out).dot(z));
    if (miss > 1.0)
        fail_head_beam(beam, fmt::format("misses the column's axis by {:.1f}", miss));
    if (near_offset.magnitude() > radius + 1e-6)
        fail_head_beam(
            beam,
            near_offset.dot(far_offset) < 0.0
                ? "runs past the column on both sides"
                : fmt::format("stops {:.1f} short of the column", near_offset.magnitude() - radius)
        );

    // its section, from its solid
    HeadBeam read;
    read.beam = &beam;
    read.target = target;
    read.out = out;
    const Vector side = z.cross(out);
    const Mesh& solid = beam.element_geometry_mesh();
    double left = std::numeric_limits<double>::max();
    double right = std::numeric_limits<double>::lowest();
    read.low = std::numeric_limits<double>::max();
    read.high = std::numeric_limits<double>::lowest();
    read.start = std::numeric_limits<double>::max();
    read.far = std::numeric_limits<double>::lowest();
    for (const Point& point : solid.to_vertices_and_faces().first) {
        const Vector offset = point - head;
        read.low = std::min(read.low, offset.dot(z));
        read.high = std::max(read.high, offset.dot(z));
        left = std::min(left, offset.dot(side));
        right = std::max(right, offset.dot(side));
        read.start = std::min(read.start, offset.dot(out));
        read.far = std::max(read.far, offset.dot(out));
    }
    read.width = right - left;
    const double box = read.width * (read.high - read.low) * (read.far - read.start);
    if (std::abs(compute_volume(solid) - box) > 0.01 * box)
        fail_head_beam(beam, "is not a rectangular section square to the column");

    return read;
}

/// The two beams most nearly in line, among the pairs holding main_beam when one is named. Two pairs equally in line, a plain cross, are told apart by the geometry alone so the order they
/// were given in decides nothing: the shorter pair, as in the photographed node, then the pair running most along world x, y, z.
static std::array<size_t, 2>
head_main_pair(const std::array<HeadBeam, 4>& beams, const EdgeStraightElement* main_beam) {

    std::array<size_t, 2> best = {0, 1};
    double best_line = std::numeric_limits<double>::max();
    double best_length = 0.0;
    Vector best_way;
    for (size_t i = 0; i < 4; i++)
        for (size_t j = i + 1; j < 4; j++) {
            if (main_beam && beams[i].beam != main_beam && beams[j].beam != main_beam)
                continue;
            const double line = 1.0 + beams[i].out.dot(beams[j].out);
            const double length = beams[i].far + beams[j].far;
            const Vector way = head_line_direction(beams[i].out);
            bool better = line < best_line - 1e-9;
            if (std::abs(line - best_line) <= 1e-9) {
                if (std::abs(length - best_length) > 1.0)
                    better = length < best_length;
                else
                    for (size_t axis = 0; axis < 3; axis++)
                        if (std::abs(way[axis] - best_way[axis]) > 1e-6) {
                            better = way[axis] > best_way[axis];
                            break;
                        }
            }
            if (better) {
                best = {i, j};
                best_line = line;
                best_length = length;
                best_way = way;
            }
        }

    const double off_line =
        std::acos(std::min(1.0, beams[best[0]].out.dot(beams[best[1]].out) * -1.0)) *
        Tolerance::TO_DEGREES;
    if (off_line > 0.1)
        throw std::invalid_argument(fmt::format(
            "column_head: no two beams are in line, the nearest are {} and {} at {:.2f} degrees",
            beams[best[0]].beam->name,
            beams[best[1]].beam->name,
            off_line
        ));

    return best;
}

std::shared_ptr<JointBeamElement> JointBeamElement::column_head(
    const EdgeStraightElement& column,
    const EdgeStraightElement& a,
    const EdgeStraightElement& b,
    const EdgeStraightElement& c,
    const EdgeStraightElement& d,
    const EdgeStraightElement* main_beam,
    double tenon,
    double shoulder,
    double seam_slope,
    double dovetail_offset,
    double dovetail_root,
    double dovetail_depth,
    double dovetail_flare,
    double min_wood,
    double min_post
) {

    if (column.round_radius <= 0.0)
        throw std::invalid_argument("column_head: the column is not round");
    if (main_beam && main_beam != &a && main_beam != &b && main_beam != &c && main_beam != &d)
        throw std::invalid_argument(
            fmt::format("column_head: main beam {} is not one of the four", main_beam->name)
        );

    const double radius = column.round_radius;
    const Line column_axis = column.chord();

    // the head: the end of the column nearest the beams, z pointing out of the column
    const Point middle = Point::mid_point(
        Point::mid_point(a.axis.get_point(0), a.axis.get_point(1)),
        Point::mid_point(b.axis.get_point(0), b.axis.get_point(1))
    );
    const bool at_end =
        middle.distance(column_axis.end()) <= middle.distance(column_axis.start());
    const Point head = at_end ? column_axis.end() : column_axis.start();
    const Vector z =
        column_axis.to_vector().normalized() * (at_end ? 1.0 : -1.0);

    // the beams, read from their own solids
    const std::array<const EdgeStraightElement*, 4> members = {&a, &b, &c, &d};
    std::array<HeadBeam, 4> beams;
    for (size_t i = 0; i < 4; i++)
        beams[i] = read_head_beam(
            *members[i],
            i + 1,
            head,
            z,
            radius
        );

    // their tops flush, on the column
    const double top = beams[0].high;
    for (const HeadBeam& beam : beams) {
        if (std::abs(beam.high - top) > 1.0)
            fail_head_beam(*beam.beam, fmt::format("has its top {:.1f} off the others'", beam.high - top));
        if (beam.low >= 0.0)
            fail_head_beam(*beam.beam, "sits above the column's head");
        if (beam.low < -column_axis.length())
            fail_head_beam(*beam.beam, "runs below the column's far end");
    }

    // the main pair, the two most nearly in line, and the frame on them: x along the line at the column's axis, level with the tops
    const std::array<size_t, 2> mains = head_main_pair(beams, main_beam);
    const HeadBeam& main_0 = beams[mains[0]];
    const HeadBeam& main_1 = beams[mains[1]];
    if (std::abs(main_0.width - main_1.width) > 1.0 ||
        std::abs(main_0.low - main_1.low) > 1.0)
        fail_head_beam(*main_1.beam, fmt::format("has another section than its pair {}", main_0.beam->name));

    Vector x_axis = main_1.out;
    for (size_t i = 0; i < 3; i++)
        if (std::abs(x_axis[i]) > 1e-6) {
            if (x_axis[i] < 0.0)
                x_axis = x_axis * -1.0;
            break;
        }
    const Vector y_axis = z.cross(x_axis);
    const Point origin = head + z * top;

    // the secondary pair, one each side of the main line
    std::array<const HeadBeam*, 2> secondaries = {nullptr, nullptr};
    for (size_t i = 0; i < 4; i++) {
        if (i == mains[0] || i == mains[1])
            continue;
        const size_t place = beams[i].out.dot(y_axis) > 0.0 ? 0 : 1;
        if (secondaries[place])
            fail_head_beam(
                *beams[i].beam,
                fmt::format("is on the same side of the main beams as {}", secondaries[place]->beam->name)
            );
        secondaries[place] = &beams[i];
    }

    // the sizes of the main pair; a beam's far side is well past anything
    const double main_width = main_0.width;
    const double half_tongue = 0.5 * tenon * main_width;
    const double tongue_end = shoulder * radius;
    const double overshoot = 0.1 * main_width;
    double size = radius;
    for (const HeadBeam& beam : beams)
        size = std::max(size, beam.far);
    size *= 4.0;
    const double main_low = main_0.low - overshoot;
    const double main_high = top + overshoot;
    const double cut_high = std::max(0.0, -top) + overshoot;

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = "column_head";
    joint->is_visible = true;
    joint->targets = {column.guid(), a.guid(), b.guid(), c.guid(), d.guid()};
    joint->insertions.assign(5, z);
    joint->cutters.assign(5, {});
    joint->gains.assign(5, Mesh());

    // the column's slot along the main line, as wide as the tongues, and a housing for each main beam
    HeadColumnSlot slot{
        origin,
        x_axis,
        y_axis,
        z,
        top,
        cut_high,
        {},
        {}
    };
    const double slot_end = radius + overshoot;
    add_column_slot_cut(
        slot,
        head_region(
            size,
            {{0.0, 1.0, half_tongue},
             {0.0, -1.0, half_tongue},
             {1.0, 0.0, slot_end},
             {-1.0, 0.0, slot_end}}
        ),
        1.0,
        main_0.low
    );
    for (const double way : {1.0, -1.0})
        add_column_slot_cut(
            slot,
            head_region(
                size,
                {{0.0, 1.0, 0.5 * main_width},
                 {0.0, -1.0, 0.5 * main_width},
                 {way, 0.0, slot_end},
                 {-way, 0.0, -tongue_end}}
            ),
            1.0,
            main_0.low
        );

    // each tongue with the secondary beam on its side, drawn with the tongue on +y of its own frame, turned half way round for the other
    for (size_t place = 0; place < 2; place++) {
        const double turn = place == 0 ? 1.0 : -1.0;
        const Vector x = x_axis * turn;
        const Vector y = y_axis * turn;
        const HeadBeam& secondary = *secondaries[place];
        const HeadBeam& main_here = main_1.out.dot(x) < 0.0 ? main_1 : main_0;
        const double width = secondary.width;
        const double half = 0.5 * tenon * width;
        const std::array<double, 2> u = {secondary.out.dot(x), secondary.out.dot(y)};
        const std::array<double, 2> w = {-u[1], u[0]};
        const double angle = std::atan2(u[1], u[0]) * Tolerance::TO_DEGREES;

        // the shoulder, standing clear of the main beam
        const double beam_shoulder = std::max(
            shoulder * radius, (0.5 * main_width + std::abs(w[1]) * 0.5 * width) / u[1]
        );

        // the tail: its centre line parallel to the beam, flaring into the tongue, its tip square to the beam
        const double offset = dovetail_offset * width;
        const double flare = dovetail_flare;
        const double along_edge = (half_tongue - offset * w[1]) / u[1];
        const double tail_tip = along_edge - dovetail_depth * width;
        const double tip_half = 0.5 * dovetail_root * width + flare * dovetail_depth * width;
        const double flank_0 = offset + tip_half + flare * tail_tip;
        const double flank_1 = -offset + tip_half + flare * tail_tip;
        const std::array<double, 2> flank_way_0 = {w[0] + flare * u[0], w[1] + flare * u[1]};
        const std::array<double, 2> flank_way_1 = {flare * u[0] - w[0], flare * u[1] - w[1]};

        // the tail's corners in the tongue: at its tip, and where its flanks leave the tongue's edge
        const std::array<std::array<double, 2>, 2> beam_axes = {u, w};
        const double root_along_0 = (half_tongue - flank_0 * w[1]) / (u[1] - flare * w[1]);
        const double root_along_1 = (half_tongue + flank_1 * w[1]) / (u[1] + flare * w[1]);
        const double root_across_0 = flank_0 - flare * root_along_0;
        const double root_across_1 = flare * root_along_1 - flank_1;
        const std::array<std::array<double, 2>, 4> tail = {
            head_tail_corner(beam_axes, tail_tip, offset + tip_half),
            head_tail_corner(beam_axes, tail_tip, offset - tip_half),
            head_tail_corner(beam_axes, root_along_0, root_across_0),
            head_tail_corner(beam_axes, root_along_1, root_across_1)
        };

        if (root_across_0 > half || root_across_1 < -half)
            refuse_secondary_beam(secondary, angle, "has its dovetail outside its tenon");
        for (const std::array<double, 2>& point : tail) {
            if (std::abs(point[0]) > tongue_end)
                refuse_secondary_beam(secondary, angle, "has its dovetail past the end of the tongue");
            if ((point[1] + seam_slope * point[0]) / std::sqrt(1.0 + seam_slope * seam_slope) <
                min_wood * main_width)
                refuse_secondary_beam(
                    secondary, angle, "leaves too little of the tongue behind its dovetail"
                );
        }

        // the main beam here: past the tongue's tip, beside it, beyond the seam, and the tail's pocket
        const HeadSideFrame side_frame{
            origin,
            x,
            y,
            z,
            size
        };
        const HeadCutTarget main_target{
            side_frame,
            main_low - top,
            main_high - top,
            &joint->cutters[main_here.target]
        };
        add_head_cut(main_target, {{-1.0, 0.0, -tongue_end}});
        add_head_cut(main_target, {{0.0, -1.0, -half_tongue}, {-1.0, 0.0, tongue_end}});
        add_head_cut(main_target, {{seam_slope, 1.0, 0.0}, {-1.0, 0.0, tongue_end}});
        add_head_cut(
            main_target,
            {{flank_way_0[0], flank_way_0[1], flank_0},
             {flank_way_1[0], flank_way_1[1], flank_1},
             {-u[0], -u[1], -tail_tip},
             {0.0, 1.0, half_tongue + overshoot}}
        );

        // the secondary beam: beside its tenon, off the tongue but for its tail, and out of the main beam's shoulders
        const HeadCutTarget secondary_target{
            side_frame,
            secondary.low - overshoot - top,
            overshoot,
            &joint->cutters[secondary.target]
        };
        add_head_cut(secondary_target, {{-w[0], -w[1], -half}, {u[0], u[1], beam_shoulder}});
        add_head_cut(secondary_target, {{w[0], w[1], -half}, {u[0], u[1], beam_shoulder}});
        add_head_cut(secondary_target, {{-flank_way_0[0], -flank_way_0[1], -flank_0}, {0.0, 1.0, half_tongue}});
        add_head_cut(secondary_target, {{-flank_way_1[0], -flank_way_1[1], -flank_1}, {0.0, 1.0, half_tongue}});
        add_head_cut(secondary_target, {{u[0], u[1], tail_tip}, {0.0, 1.0, half_tongue}});
        add_head_cut(
            secondary_target,
            {{-1.0, 0.0, -tongue_end},
             {0.0, 1.0, 0.5 * main_width},
             {0.0, -1.0, 0.5 * main_width}}
        );
        add_head_cut(
            secondary_target,
            {{1.0, 0.0, -tongue_end},
             {0.0, 1.0, 0.5 * main_width},
             {0.0, -1.0, 0.5 * main_width}}
        );

        // the column's slot for this tenon, overlapping the main slot so no skin of wood is left between them, and its housing
        add_column_slot_cut(
            slot,
            head_region(
                size,
                {{w[0], w[1], half},
                 {-w[0], -w[1], half},
                 {0.0, -1.0, overshoot - half_tongue},
                 {u[0], u[1], slot_end}}
            ),
            turn,
            secondary.low
        );
        add_column_slot_cut(
            slot,
            head_region(
                size,
                {{w[0], w[1], 0.5 * width},
                 {-w[0], -w[1], 0.5 * width},
                 {-u[0], -u[1], -beam_shoulder},
                 {u[0], u[1], slot_end}}
            ),
            turn,
            secondary.low
        );

        // what a beam too short gains: its own section as far as the joint needs
        if (main_here.start > -tongue_end - overshoot)
            joint->gains[main_here.target] = head_gain_mesh(
                side_frame,
                head_region(
                    size,
                    {{1.0, 0.0, tongue_end + overshoot},
                     {-1.0, 0.0, main_here.start + overshoot},
                     {0.0, 1.0, 0.5 * main_width},
                     {0.0, -1.0, 0.5 * main_width}}
                ),
                {main_here.low - top, main_here.high - top}
            );
        double reach_in = tail_tip;
        for (const double across : {half, -half})
            reach_in = std::min(reach_in, (half_tongue - across * w[1]) / u[1]);
        if (secondary.start > reach_in - overshoot)
            joint->gains[secondary.target] = head_gain_mesh(
                side_frame,
                head_region(
                    size,
                    {{-u[0], -u[1], -(reach_in - overshoot)},
                     {u[0], u[1], secondary.start + overshoot},
                     {w[0], w[1], 0.5 * width},
                     {-w[0], -w[1], 0.5 * width}}
                ),
                {secondary.low - top, secondary.high - top}
            );
    }

    // the slot, its plans joined into one outline per floor: the column takes one clean prism, not walls in pieces
    for (const std::pair<const long long, Clipper2Lib::PathsD>& floor : slot.plans)
        for (const Clipper2Lib::PathD& path :
             Clipper2Lib::Union(floor.second, Clipper2Lib::FillRule::NonZero, 6)) {
            std::vector<std::array<double, 2>> outline;
            for (const Clipper2Lib::PointD& point : path)
                if (outline.empty() || std::hypot(point.x - outline.back()[0], point.y - outline.back()[1]) >= 1e-5)
                    outline.push_back({point.x, point.y});
            if (std::hypot(outline.back()[0] - outline[0][0], outline.back()[1] - outline[0][1]) < 1e-5)
                outline.pop_back();
            joint->cutters[0].push_back(head_prism(
                outline,
                origin,
                x_axis,
                y_axis,
                z,
                floor.first * 1e-3 - top,
                cut_high
            ));
        }

    // the posts: what the slot leaves of the column's head, one each between two neighbouring beams, cut prism by prism: the joined outline can leave a split post touching itself
    double highest_floor = -column_axis.length();
    for (const HeadBeam& beam : beams)
        highest_floor = std::max(highest_floor, beam.low);
    const double head_low = highest_floor - top + 1.0;
    const std::vector<std::array<double, 2>> square = head_region(size, {});
    const std::array<Polyline, 2> slab = head_prism(
        square,
        origin,
        x_axis,
        y_axis,
        z,
        head_low,
        cut_high
    );
    Mesh head_solid = solid_boolean(
        column.element_geometry_mesh(),
        Mesh::loft({slab[0]}, {slab[1]}, true),
        SolidOperation::intersect
    );
    for (const std::array<Polyline, 2>& prism : slot.prisms)
        head_solid = solid_boolean(
            head_solid, Mesh::loft({prism[0]}, {prism[1]}, true), SolidOperation::subtract
        );
    const std::vector<Mesh> posts = solid_pieces(head_solid);
    const double post_height = -top - head_low;
    for (const Mesh& post : posts) {
        const double area = compute_volume(post) / post_height;
        if (area < min_post * main_width * main_width) {
            const Vector place = post.centroid() - origin;
            const HeadBeam* nearest = secondaries[place.dot(y_axis) > 0.0 ? 0 : 1];
            const double angle =
                std::acos(std::min(1.0, std::abs(nearest->out.dot(x_axis)))) * Tolerance::TO_DEGREES;
            throw std::invalid_argument(fmt::format(
                "column_head: beam {}, {:.1f} degrees off the main line, leaves a post of only {:.0f} mm2",
                nearest->beam->name,
                angle,
                area
            ));
        }
    }
    if (posts.size() != 4)
        throw std::invalid_argument(fmt::format(
            "column_head: the beams leave {} posts around the column, not 4", posts.size()
        ));

    return joint;
}

namespace {

/// Local frame and key taper of a keyed_box connector.
struct KeyedBoxFrame {
    Point origin; // Contact centroid.
    Vector x; // Normal from plate a into plate b.
    Vector y; // Key insertion direction.
    Vector z; // Cross axis in the contact plane.
    double key_width = 0.0; // Key width factor in plate-thickness units.
    double unit = 0.0; // Reference thickness (`a.thickness`).
    double key_taper = 0.0; // Key flank slope.
    double half_width = 0.0; // Half of box width in mm.
};

/// Outer flank offset of a key at `height` relative to the box middle.
double keyed_box_flank(const KeyedBoxFrame& frame, double height) {
    return frame.key_width * frame.unit + frame.key_taper * (height - frame.half_width);
}

/// Pair of loops at `-half` and `+half` along z from a 2D plan in `(x, y)`.
std::array<Polyline, 2>
keyed_box_slab(const KeyedBoxFrame& frame, const std::vector<std::array<double, 2>>& plan, double half) {
    return head_prism(
        plan,
        frame.origin,
        frame.x,
        frame.y,
        frame.z,
        -half,
        half
    );
}

}

std::shared_ptr<JointBeamElement> JointBeamElement::keyed_box(
    const FacePlanarElement& a,
    const FacePlanarElement& b,
    const InteractionContactFace& contact,
    double box_width,
    double box_depth,
    double mortise,
    double key_width,
    double key_taper,
    double key_proud,
    double head
) {

    // the frame: at the contact's centre, x through the plates towards the second, y the way the keys come out: straight up where the plates stand, along the contact's longest edge where they lie flat
    const std::vector<Point> points = merge_collinear(contact.polygon);
    const Point origin = Point::centroid(points);
    Vector x = compute_newell(points).normalized();
    if ((b.element_geometry_mesh().centroid() - origin).dot(x) < 0.0)
        x = x * -1.0;
    Vector y = Vector::z_axis() - x * x[2];
    y = y.magnitude() > Tolerance::APPROXIMATION ? y.normalized()
                                                 : x.cross(top_edge(points).to_vector()).normalized();
    const Vector z = x.cross(y);

    // the sizes in millimetres; a key's outer flank at height h is its width less the taper below the box's face
    const double unit = a.thickness;
    const double half_width = 0.5 * box_width * unit;
    const double half_depth = 0.5 * box_depth * unit;
    const double half_mortise = 0.5 * mortise * unit;
    const double proud = key_proud * unit;
    const double reach = proud + 0.1 * unit;
    const KeyedBoxFrame box_frame{
        origin,
        x,
        y,
        z,
        key_width,
        unit,
        key_taper,
        half_width
    };
    if (half_mortise >= half_depth || keyed_box_flank(box_frame, -half_width - proud) <= 0.0 ||
        key_taper <= 0.0)
        return nullptr;

    // the box's corners must pass through both plates, or its mortise breaks their edges
    for (const double high : {-half_width, half_width})
        for (const double wide : {-half_depth, half_depth}) {
            const Point corner = origin + y * high + z * wide;
            const Line line = Line::from_points(
                corner - x * (2.0 * a.thickness), corner + x * (2.0 * b.thickness)
            );
            if (inside_stretches(a.element_geometry_mesh(), line).empty() ||
                inside_stretches(b.element_geometry_mesh(), line).empty())
                return nullptr;
        }

    const double near_face = -a.thickness;
    const double far_face = b.thickness;
    const double box_start = near_face - key_width * unit - head * unit;
    const double box_end = far_face + key_width * unit + head * unit;

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = connector_name(contact, "keyed_box");
    joint->is_visible = true;
    joint->targets = {a.guid(), b.guid()};
    joint->insertions = pulled_apart(a, b, contact);
    joint->insertions.push_back(y);
    joint->insertions.push_back(y);

    // the box, and the two keys, each with its straight flank on a plate's outer face
    joint->parts.push_back(keyed_box_slab(
        box_frame,
        {{box_start, -half_width},
         {box_end, -half_width},
         {box_end, half_width},
         {box_start, half_width}},
        half_depth
    ));
    const double key_top = half_width + proud;
    const double key_bottom = -half_width - proud;
    joint->parts.push_back(keyed_box_slab(
        box_frame,
        {{far_face, key_bottom},
         {far_face + keyed_box_flank(box_frame, key_bottom), key_bottom},
         {far_face + keyed_box_flank(box_frame, key_top), key_top},
         {far_face, key_top}},
        half_mortise
    ));
    joint->parts.push_back(keyed_box_slab(
        box_frame,
        {{near_face - keyed_box_flank(box_frame, key_bottom), key_bottom},
         {near_face, key_bottom},
         {near_face, key_top},
         {near_face - keyed_box_flank(box_frame, key_top), key_top}},
        half_mortise
    ));

    // the box's one long mortise, its ends leaning with the keys' outer flanks
    const double low = -half_width - reach;
    const double high = half_width + reach;
    const std::array<Polyline, 2> long_mortise = keyed_box_slab(
        box_frame,
        {{near_face - keyed_box_flank(box_frame, low), low},
         {far_face + keyed_box_flank(box_frame, low), low},
         {far_face + keyed_box_flank(box_frame, high), high},
         {near_face - keyed_box_flank(box_frame, high), high}},
        half_mortise
    );
    joint->solid_features.push_back(InteractionFeatureSolid(
        Mesh::loft({long_mortise[0]}, {long_mortise[1]}, true), SolidOperation::subtract
    ));

    // the same mortise through each plate, as big as the box's section
    const double through = 0.1 * unit;
    const std::array<Polyline, 2> hole = keyed_box_slab(
        box_frame,
        {{near_face - through, -half_width},
         {far_face + through, -half_width},
         {far_face + through, half_width},
         {near_face - through, half_width}},
        half_depth
    );
    joint->cutters = {{hole}, {hole}};

    return joint;
}

/// Returns the largest inset polygon in frame coordinates, without a closing point.
static std::vector<std::array<double, 2>> inset_polygon(
    const std::vector<Point>& points,
    const Point& origin,
    const Vector& x,
    const Vector& y,
    double offset
) {

    const double SCALE = 1000.0;
    Clipper2Lib::Path64 path;

    for (const Point& point : points) {
        const Vector offset_from_origin = point - origin;
        path.emplace_back(
            static_cast<int64_t>(std::llround(offset_from_origin.dot(x) * SCALE)),
            static_cast<int64_t>(std::llround(offset_from_origin.dot(y) * SCALE))
        );
    }

    const Clipper2Lib::Paths64 inset = Clipper2Lib::InflatePaths(
        {path}, -offset * SCALE, Clipper2Lib::JoinType::Miter, Clipper2Lib::EndType::Polygon
    );
    const Clipper2Lib::Path64* best = nullptr;

    for (const Clipper2Lib::Path64& ring : inset)
        if (!best || std::abs(Clipper2Lib::Area(ring)) > std::abs(Clipper2Lib::Area(*best)))
            best = &ring;

    std::vector<std::array<double, 2>> result;

    if (best)
        for (const Clipper2Lib::Point64& point : *best)
            result.push_back({point.x / SCALE, point.y / SCALE});

    return result;
}

/// The ring's corners for the pins.
static std::vector<std::array<double, 2>>
extreme_corners(const std::vector<std::array<double, 2>>& ring) {

    if (ring.size() <= 4)
        return ring;

    std::vector<bool> taken(ring.size(), false);
    std::vector<std::array<double, 2>> corners;

    for (const std::array<double, 2>& diagonal :
         {std::array<double, 2>{-1.0, -1.0},
          std::array<double, 2>{1.0, -1.0},
          std::array<double, 2>{1.0, 1.0},
          std::array<double, 2>{-1.0, 1.0}}) {
        size_t best = ring.size();

        for (size_t i = 0; i < ring.size(); i++)
            if (!taken[i] && (best == ring.size() ||
                              ring[i][0] * diagonal[0] + ring[i][1] * diagonal[1] >
                                  ring[best][0] * diagonal[0] + ring[best][1] * diagonal[1]))
                best = i;

        taken[best] = true;
        corners.push_back(ring[best]);
    }

    return corners;
}

/// The pins.
std::shared_ptr<JointBeamElement> JointBeamElement::centred_pins(
    const Element& a,
    const Element& b,
    const InteractionContactFace& contact,
    double radius,
    double length,
    double offset,
    double overshoot,
    int pin_sides
) {

    const std::vector<Point> points = merge_collinear(contact.polygon);
    const Point origin = Point::centroid(points);
    Vector normal = compute_newell(points).normalized();

    if ((b.model_geometry_mesh().centroid() - origin).dot(normal) < 0.0)
        normal = -normal;

    const Vector x = top_edge(points).to_vector().normalized();
    const Vector y = normal.cross(x).normalized();
    const std::vector<std::array<double, 2>> ring = inset_polygon(points, origin, x, y, offset);

    if (ring.size() < 3)
        return nullptr;

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = connector_name(contact, "pins");
    joint->is_visible = true;
    joint->targets = {a.guid(), b.guid()};
    joint->insertions = pulled_apart(a, b, contact);
    joint->cutters = {{}, {}};

    for (const std::array<double, 2>& corner : extreme_corners(ring)) {
        const Point station = origin + x * corner[0] + y * corner[1];
        joint->drill_lines.push_back(
            Line::from_points(station - normal * (0.5 * length), station + normal * (0.5 * length))
        );
    }

    joint->line_radius = radius;
    joint->chord_tolerance = sides_tolerance(radius, pin_sides);
    joint->drill_overshoot = overshoot;

    return joint;
}

/// Where a pin line leaves the far face of the member it passes through.
static Point
pin_head(const Element& through, const Point& station, const Vector& direction, double reach) {

    const Line back = Line::from_points(station - direction * reach, station);
    const std::vector<std::array<double, 2>> inside =
        inside_stretches(through.element_geometry_mesh(), back);
    double start = reach;
    double end = -1.0;

    for (const std::array<double, 2>& stretch : inside)
        if (stretch[1] > end) {
            end = stretch[1];
            start = stretch[0];
        }

    return back.start() + direction * start;
}

/// A beam's axis made level and unit, empty for an element without an axis or a vertical one.
static std::optional<Vector> level_axis(const Element& element) {

    const EdgeElement* edge = dynamic_cast<const EdgeElement*>(&element);

    if (!edge)
        return std::nullopt;

    Vector axis = edge->chord().to_vector();
    axis = Vector(axis[0], axis[1], 0.0);

    if (axis.magnitude() < 1e-9)
        return std::nullopt;

    return axis.normalized();
}

std::shared_ptr<JointBeamElement> JointBeamElement::keyed_lierne(
    const Element& lierne,
    const std::vector<const Element*>& boards,
    const Plane& arch,
    const Vector& through,
    double thickness,
    const std::array<double, 2>& section,
    const std::array<double, 3>& key,
    double clearance,
    double pin_radius,
    double pin_offset,
    int pin_sides
) {

    // the frame: x along the arch, y out of it, the lierne's axis through it
    const Vector x = arch.x_axis().normalized();
    const Vector y = arch.y_axis().normalized();
    const Vector normal = x.cross(y).normalized();
    Vector axis = through.normalized();
    if (axis.dot(normal) < 0.0)
        axis = -axis;
    const double square = axis.dot(normal);

    if (square < 1e-3)
        return nullptr;

    // a box around the lierne's axis: its rectangle across x and y, from start to end along the axis
    const Point& origin = arch.origin();
    const auto box = [&](double half_x, double half_y, double centre, double start, double end) {
        std::array<Polyline, 2> loops;
        const std::array<double, 2> stations = {start, end};
        for (size_t k = 0; k < 2; k++) {
            const Point middle = origin + y * centre + axis * stations[k];
            loops[k] = Polyline({
                middle - x * half_x - y * half_y,
                middle + x * half_x - y * half_y,
                middle + x * half_x + y * half_y,
                middle - x * half_x + y * half_y,
            }).closed();
        }
        return loops;
    };

    // the arch's faces along the lierne, and the keys bearing on them
    const double face = 0.5 * thickness / square;
    const std::array<double, 2> keys = {-face - 0.5 * key[2], face + 0.5 * key[2]};

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = "connector_lierne";
    joint->is_visible = true;
    joint->targets = {lierne.guid()};
    for (const Element* board : boards)
        joint->targets.push_back(board->guid());

    // the keys: a box through the lierne's slot along y, as long as the arch is deep, bearing on its face
    for (double station : keys)
        joint->parts.push_back(box(0.5 * key[1], 0.5 * key[0], 0.0, station - 0.5 * key[2], station + 0.5 * key[2]));

    // the lierne's two slots, one per key, through its height
    std::vector<std::array<Polyline, 2>> slots;
    for (double station : keys)
        slots.push_back(box(0.5 * key[1] + clearance, 0.5 * section[1] + clearance, 0.0, station - 0.5 * key[2], station + 0.5 * key[2]));
    joint->cutters.push_back(slots);

    // every board's mortise: the lierne's section and the clearance, through the arch along the lierne
    const std::array<Polyline, 2> mortise =
        box(0.5 * section[0] + clearance, 0.5 * section[1] + clearance, 0.0, -face - clearance, face + clearance);
    for (size_t b = 0; b < boards.size(); b++)
        joint->cutters.push_back({mortise});

    // the pins through every ply, either side of the lierne, a clearance proud of both faces so no hole ends on one
    for (double side : {-1.0, 1.0}) {
        const Point station = origin + x * (side * (0.5 * section[0] + pin_offset));
        joint->drill_lines.push_back(Line::from_points(
            station - normal * (0.5 * thickness + clearance), station + normal * (0.5 * thickness + clearance)
        ));
    }
    joint->line_radius = pin_radius;
    joint->chord_tolerance = sides_tolerance(pin_radius, pin_sides);

    // the lierne slides out along its axis, the boards off it the other way, the keys out of the arch
    joint->insertions = {axis};
    for (size_t b = 0; b < boards.size(); b++)
        joint->insertions.push_back(-axis);
    joint->insertions.push_back(y);
    joint->insertions.push_back(y);

    return joint;
}

std::shared_ptr<JointBeamElement> JointBeamElement::skewed_pins(
    const Element& a,
    const Element& b,
    const InteractionContactFace& contact,
    double radius,
    double depth,
    double lean,
    double offset,
    double overshoot,
    int pin_sides,
    bool highest
) {

    const std::vector<Point> points = merge_collinear(contact.polygon);
    const Point origin = Point::centroid(points);
    Vector normal = compute_newell(points).normalized();

    if ((b.model_geometry_mesh().centroid() - origin).dot(normal) < 0.0)
        normal = -normal;

    // x along the contact's top edge, or its highest one on a contact taller than wide, y from the contact's middle to that edge
    Line top = top_edge(points);

    for (size_t i = 0; highest && i < points.size(); i++) {
        const Line edge = Line::from_points(points[i], points[(i + 1) % points.size()]);

        if (edge.center()[2] > top.center()[2] + 1e-6)
            top = edge;
    }

    const Vector x = top.to_vector().normalized();
    Vector y = normal.cross(x).normalized();

    if ((top.center() - origin).dot(y) < 0.0)
        y = -y;

    const std::vector<std::array<double, 2>> ring = inset_polygon(points, origin, x, y, offset);

    if (ring.size() < 3)
        return nullptr;

    double x_min = 1e300;
    double x_max = -1e300;

    for (const std::array<double, 2>& corner : ring) {
        x_min = std::min(x_min, corner[0]);
        x_max = std::max(x_max, corner[0]);
    }

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = connector_name(contact, "pins");
    joint->is_visible = true;
    joint->targets = {a.guid(), b.guid()};
    joint->insertions = pulled_apart(a, b, contact);
    joint->cutters = {{}, {}};

    // every pin from where its line comes out of a's top down across the contact into b
    const double radians = lean * Tolerance::TO_RADIANS;
    const Vector direction = normal * std::cos(radians) - y * std::sin(radians);
    const double reach = AABB::from_mesh(a.element_geometry_mesh()).diagonal();

    for (const double side : {x_min, x_max}) {
        const Point station = origin + x * side;
        joint->drill_lines.push_back(Line::from_points(pin_head(a, station, direction, reach), station + direction * depth));
    }

    joint->line_radius = radius;
    joint->chord_tolerance = sides_tolerance(radius, pin_sides);
    joint->drill_overshoot = overshoot;

    return joint;
}

std::shared_ptr<JointBeamElement> JointBeamElement::headed_pins(
    const Element& a,
    const Element& b,
    const InteractionContactFace& contact,
    PinLayout layout,
    size_t count,
    double offset,
    double shift,
    double radius,
    double length,
    int sides
) {

    const std::vector<Point> points = merge_collinear(contact.polygon);
    const Point origin = Point::centroid(points);
    Vector normal = compute_newell(points).normalized();

    const std::optional<Vector> axis_a = level_axis(a);
    const std::optional<Vector> axis_b = level_axis(b);
    const double end_a = axis_a ? std::abs(axis_a->dot(normal)) : 0.0;
    const double end_b = axis_b ? std::abs(axis_b->dot(normal)) : 0.0;
    const bool a_ends = end_a > end_b && end_a > 0.5;
    const Element& through = a_ends ? b : a;
    const Element& into = a_ends ? a : b;
    const double end = a_ends ? end_a : end_b;
    Vector direction = end > 0.5 ? (a_ends ? *axis_a : *axis_b) : normal;

    if ((into.model_geometry_mesh().centroid() - origin).dot(normal) < 0.0)
        normal = -normal;

    if (direction.dot(normal) < 0.0)
        direction = -direction;

    const Vector level = Vector::z_axis().cross(normal);
    const Vector x =
        level.magnitude() > 1e-9 ? level.normalized() : top_edge(points).to_vector().normalized();
    const Vector y = normal.cross(x).normalized();
    const std::vector<std::array<double, 2>> ring = inset_polygon(points, origin, x, y, offset);

    if (ring.size() < 3)
        return nullptr;

    double x_min = ring[0][0];
    double x_max = ring[0][0];
    double y_min = ring[0][1];
    double y_max = ring[0][1];

    for (const std::array<double, 2>& corner : ring) {
        x_min = std::min(x_min, corner[0]);
        x_max = std::max(x_max, corner[0]);
        y_min = std::min(y_min, corner[1]);
        y_max = std::max(y_max, corner[1]);
    }

    // the stations on the contact: its inset corners, a column across its height or a row along it, moved by shift
    std::vector<std::array<double, 2>> stations;

    if (layout == PinLayout::corners)
        stations = extreme_corners(ring);

    for (size_t i = 0; layout != PinLayout::corners && i < count; i++) {
        const double t = count == 1 ? 0.5 : static_cast<double>(i) / static_cast<double>(count - 1);

        if (layout == PinLayout::vertical)
            stations.push_back({shift, y_min + (y_max - y_min) * t});
        else
            stations.push_back({x_min + (x_max - x_min) * t, shift});
    }

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = connector_name(contact, "pins");
    joint->is_visible = true;
    joint->pre_drill = true;
    joint->targets = {a.guid(), b.guid()};
    joint->insertions = pulled_apart(a, b, contact);

    for (const std::array<double, 2>& station : stations) {
        const Point point = origin + x * station[0] + y * station[1];
        const Point head = pin_head(through, point, direction, length);
        joint->drill_lines.push_back(Line::from_points(head, head + direction * length));
    }

    joint->line_radius = radius;
    joint->chord_tolerance = sides_tolerance(radius, sides);

    return joint;
}

/// A member's wall on a seam: its outward normal, the way down it from the seam and how far it reaches that way.
struct SeamWall {
    Vector normal;
    Vector down;
    double height = 0.0;
    std::vector<Point> outline;
};

/// How far a wall reaches down from a point on its seam: where the line down from it leaves the wall's outline.
static double depth_at(const SeamWall& wall, const Point& station) {

    const Vector side = wall.normal.cross(wall.down).normalized();
    double reach = 0.0;
    for (size_t k = 0; k < wall.outline.size(); k++) {
        const Vector a = wall.outline[k] - station;
        const Vector b = wall.outline[(k + 1) % wall.outline.size()] - station;
        const double sa = a.dot(side);
        const double sb = b.dot(side);
        if ((sa > 1e-9) == (sb > 1e-9))
            continue;
        const double t = sa / (sa - sb);
        reach = std::max(reach, a.dot(wall.down) + (b.dot(wall.down) - a.dot(wall.down)) * t);
    }

    return reach;
}

/// Every face of member whose plane holds the seam and whose outline runs along it: its walls and its caps on the seam.
static std::vector<SeamWall> seam_faces(const Element& member, const Line& seam) {

    const Mesh& mesh = member.model_geometry_mesh();
    const Point centre = mesh.centroid();
    const Vector along = seam.to_vector().normalized();
    const double tolerance = 1e-3 * std::max(1.0, seam.length());
    std::vector<SeamWall> found;

    for (const size_t face : mesh.faces()) {
        const std::optional<std::vector<Point>> points = mesh.face_points(face);
        const std::optional<Vector> normal = mesh.face_normal(face);
        if (!points || points->size() < 3 || !normal)
            continue;

        // the seam in the face's plane and along one of its edges
        Vector outward = normal->normalized();
        const Point origin = (*points)[0];
        if (std::abs((seam.start() - origin).dot(outward)) > tolerance || std::abs((seam.end() - origin).dot(outward)) > tolerance)
            continue;
        bool on_edge = false;
        for (size_t k = 0; k < points->size() && !on_edge; k++) {
            const Line edge = Line::from_points((*points)[k], (*points)[(k + 1) % points->size()]);
            on_edge = std::abs(std::abs(edge.to_vector().normalized().dot(along)) - 1.0) < 1e-6 &&
                      edge.closest_point(seam.point_at(0.5)).second.distance(seam.point_at(0.5)) < tolerance;
        }
        if (!on_edge)
            continue;

        // outward from the member, down from the seam into the face, as deep as the face reaches
        if ((Point::centroid(*points) - centre).dot(outward) < 0.0)
            outward = outward * -1.0;
        Vector down = outward.cross(along).normalized();
        if ((Point::centroid(*points) - seam.start()).dot(down) < 0.0)
            down = down * -1.0;
        double height = 0.0;
        for (const Point& point : *points)
            height = std::max(height, (point - seam.start()).dot(down));
        found.push_back(SeamWall{outward, down, height, *points});
    }

    return found;
}

std::shared_ptr<JointBeamElement> JointBeamElement::seam_pins(
    const Element& a, const Element& b, const Line& seam, double spacing, double radius, double length, int sides
) {

    // the two walls on the seam: of the faces of a and b on it, the two that stand back to back
    std::optional<SeamWall> wall_a;
    std::optional<SeamWall> wall_b;
    double facing = 0.0;
    for (const SeamWall& face_a : seam_faces(a, seam))
        for (const SeamWall& face_b : seam_faces(b, seam))
            if (face_a.normal.dot(face_b.normal) < facing) {
                facing = face_a.normal.dot(face_b.normal);
                wall_a = face_a;
                wall_b = face_b;
            }
    if (!wall_a || !wall_b || seam.length() <= 2.0 * radius)
        return nullptr;

    // the stations: the seam divided every spacing, the count from the seam's length alone, never fewer than one pin
    const size_t divisions = std::max<size_t>(2, static_cast<size_t>(std::llround(seam.length() / spacing)));
    const Vector across = (wall_a->normal - wall_b->normal).normalized();

    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = "seam_pins";
    joint->is_visible = true;
    joint->pre_drill = true;
    joint->targets = {a.guid(), b.guid()};
    joint->insertions = {across * -1.0, across};

    // a pin per station: halfway down the shallower wall there, through the hole that station gives on each wall, half its
    // length into each panel past both holes: across the gap where the walls open apart, past the overlap where they cross
    for (size_t i = 1; i < divisions; i++) {
        const Point station = seam.point_at(static_cast<double>(i) / static_cast<double>(divisions));
        const double here = 0.5 * std::min(depth_at(*wall_a, station), depth_at(*wall_b, station));
        const Point on_a = station + wall_a->down * here;
        const Point on_b = station + wall_b->down * here;
        const Vector gap = on_b - on_a;
        const double apart = gap.dot(across);
        const Vector way = apart > 1.0 ? gap.normalized() : across;
        const Point start = apart > 1.0 ? on_a : (apart < -1.0 ? on_b : Point::mid_point(on_a, on_b));
        const Point end = apart > 1.0 ? on_b : (apart < -1.0 ? on_a : Point::mid_point(on_a, on_b));
        joint->drill_lines.push_back(Line::from_points(start - way * (0.5 * length), end + way * (0.5 * length)));
    }

    joint->line_radius = radius;
    joint->chord_tolerance = sides_tolerance(radius, sides);

    return joint;
}

/// A straight member's two section axes, unit, and half its section along each.
static std::pair<std::array<Vector, 2>, std::array<double, 2>> section_axes(const EdgeStraightElement& member) {

    const std::vector<Polyline> rings = member.sections();
    if (member.axis.segment_count() != 1 || rings.empty() || rings[0].point_count() < 4)
        throw std::invalid_argument(fmt::format("{}: needs one straight segment and a rectangular section", member.name));

    const Vector x = rings[0].get_point(1) - rings[0].get_point(0);
    const Vector y = rings[0].get_point(2) - rings[0].get_point(1);

    return {{x.normalized(), y.normalized()}, {0.5 * x.magnitude(), 0.5 * y.magnitude()}};
}

/// Where the axis of member meets the axis of carrier, and member's axis away from there; throws when they do not meet.
static std::pair<Point, Vector> end_on(const EdgeStraightElement& member, const EdgeStraightElement& carrier) {

    const Line axis = Line::from_points(member.axis.get_point(0), member.axis.get_point(1));
    const Line carrier_axis = Line::from_points(carrier.axis.get_point(0), carrier.axis.get_point(1));
    double t_member = 0.0;
    double t_carrier = 0.0;
    if (!Intersection::line_line_parameters(axis, carrier_axis, t_member, t_carrier, 1.0, false, false))
        throw std::invalid_argument(fmt::format("{} and {}: their axes do not meet", member.name, carrier.name));

    const Vector up = axis.to_vector().normalized() * (t_member < 0.5 ? 1.0 : -1.0);

    return {carrier_axis.point_at(t_carrier), up};
}

/// The closed box between the coordinates x, y and z of the frame at origin.
static Mesh frame_solid(
    const Point& origin,
    const std::array<Vector, 3>& axes,
    const std::array<double, 2>& x,
    const std::array<double, 2>& y,
    const std::array<double, 2>& z
) {

    const Point centre = frame_point(origin, axes, 0.0, 0.5 * (y[0] + y[1]), 0.0);
    const std::array<Polyline, 2> loops = frame_box(centre, axes, x[0], x[1], y[1] - y[0], z[0], z[1]);

    return Mesh::loft({loops[0]}, {loops[1]}, true);
}

/// Radial cutter clearance of a member: `overshoot` for milled stock, widened past bark and knots for an EdgeRawElement.
static double member_overshoot(const EdgeStraightElement& member, double overshoot) {

    const EdgeRawElement* raw = dynamic_cast<const EdgeRawElement*>(&member);

    return raw && raw->has_raw_mesh() ? std::max(overshoot, raw->raw_overshoot(overshoot + 15.0))
                                      : overshoot;
}

/// Axial end extension of a member: `member.extension`, or the full overhanging log end of an EdgeRawElement.
static double member_end_extension(const EdgeStraightElement& member, double overshoot) {

    const EdgeRawElement* raw = dynamic_cast<const EdgeRawElement*>(&member);

    return raw && raw->has_raw_mesh() ? std::max(member.extension, raw->raw_end_extension(overshoot))
                                      : member.extension;
}

/// How far along up the member's axis reaches back past node, its extension and overshoot included: where its end box starts.
static double end_reach(const EdgeStraightElement& member, const Point& node, const Vector& up, double overshoot) {

    const double start = (member.axis.get_point(0) - node).dot(up);
    const double end = (member.axis.get_point(1) - node).dot(up);

    return std::min(start, end) - member_end_extension(member, overshoot) - overshoot;
}

/// The parts of text between commas outside brackets, spaces trimmed.
static std::vector<std::string> split_top(const std::string& text, char separator) {

    std::vector<std::string> parts(1);
    int depth = 0;
    for (const char c : text) {
        depth += c == '(' ? 1 : c == ')' ? -1 : 0;
        if (c == separator && depth == 0)
            parts.emplace_back();
        else
            parts.back() += c;
    }
    for (std::string& part : parts) {
        part.erase(0, part.find_first_not_of(' '));
        part.erase(part.find_last_not_of(' ') + 1);
    }

    return parts;
}

std::shared_ptr<JointBeamElement> JointBeamElement::from_library(
    const std::string& design,
    const EdgeStraightElement& a,
    const EdgeStraightElement& b,
    const std::map<std::string, double>& parameters,
    double overshoot,
    const std::vector<const EdgeStraightElement*>& more
) {

    LibraryRecord record = library_record(design);
    const bool crossing = record.fields.at("category") == "cross";
    if (!crossing && record.fields.at("category") != "side_end" && record.fields.at("category") != "end_end_inplane")
        throw std::invalid_argument(fmt::format("from_library: {} is {}, only side_end, end_end_inplane and cross are read yet", design, record.fields.at("category")));

    const Point origin(0.0, 0.0, 0.0);
    std::map<std::string, LibraryValue> names;
    std::map<std::string, Mesh> boxes;
    double aw = 0.0;
    double bw = 0.0;

    // a splice: a and b on one line, overlapping; O the middle of the overlap, u along a away from b, p the section axis of a
    // nearest the vertical, w across both, L half the overlap; a_end and b_end the boxes around it
    if (record.fields.at("family") == "splicing") {
        const Point a_first = a.axis.get_point(0);
        const Point a_last = a.axis.get_point(a.axis.point_count() - 1);
        const Point b_first = b.axis.get_point(0);
        const Point b_last = b.axis.get_point(b.axis.point_count() - 1);
        const Point a_middle = a_first + (a_last - a_first) * 0.5;
        const Point b_middle = b_first + (b_last - b_first) * 0.5;
        const bool a_starts = Point::distance(a_first, b_middle) < Point::distance(a_last, b_middle);
        const Point a_near = a_starts ? a_first : a_last;
        const Point a_far = a_starts ? a_last : a_first;
        const Point b_near = Point::distance(b_first, a_middle) < Point::distance(b_last, a_middle) ? b_first : b_last;
        const Point centre = a_near + (b_near - a_near) * 0.5;
        const Vector u = (a_far - a_near).normalized();
        std::pair<std::array<Vector, 2>, std::array<double, 2>> a_section = section_axes(a);
        if (a.round_radius > 0.0) {
            const Vector ref = std::abs(u.dot(Vector::z_axis())) < 0.99 ? Vector::z_axis() : Vector::x_axis();
            const Vector up = (ref - u * ref.dot(u)).normalized();
            a_section = {{up, u.cross(up).normalized()}, {a.round_radius, a.round_radius}};
        }
        const size_t j = std::abs(a_section.first[0].dot(Vector::z_axis())) >= std::abs(a_section.first[1].dot(Vector::z_axis())) ? 0 : 1;
        const Vector p = a_section.first[j] * (a_section.first[j].dot(Vector::z_axis()) < 0.0 ? -1.0 : 1.0);
        const Vector w = u.cross(p).normalized();
        const double ah = a_section.second[j];
        aw = a_section.second[1 - j];
        bw = aw;
        const double half_lap = 0.5 * Point::distance(a_near, b_near);
        names = {
            {"O", {0.0, centre - origin, true}}, {"u", {0.0, u, true}}, {"p", {0.0, p, true}}, {"w", {0.0, w, true}},
            {"ah", {ah}}, {"aw", {aw}}, {"L", {half_lap}},
        };
        for (const std::string& line : record.lists["parameters"]) {
            const std::vector<std::string> pair = split_top(line, '=');
            names[pair[0]] = {parameters.count(pair[0]) ? parameters.at(pair[0]) : evaluate(pair[1], names).number};
        }
        // a repeat writes the record's braced lines once per unit, as many as the joint's size gives
        library_repeat(record, names);
        const double over_ab = std::max(member_overshoot(a, overshoot), member_overshoot(b, overshoot));
        const double end_ext = std::max(member_end_extension(a, overshoot), member_end_extension(b, overshoot));
        double reach = half_lap + ah + aw + end_ext;
        for (const std::string& line : record.lists["points"]) {
            const std::vector<std::string> pair = split_top(line, '=');
            names[pair[0]] = evaluate(pair[1], names);
            reach = std::max(reach, std::abs((origin + names[pair[0]].vector - centre).dot(u)) + ah);
        }
        boxes["a_end"] = frame_solid(centre, {u, w, p}, {-reach - over_ab, reach + over_ab}, {-aw - over_ab, aw + over_ab}, {-ah - over_ab, ah + over_ab});
        boxes["b_end"] = boxes["a_end"];
    }
    else {
        // the frame: where a meets b, b's face a is on, the way a leans along or across b, across both; a's end on b, or a passing over b
        const Line a_axis = Line::from_points(a.axis.get_point(0), a.axis.get_point(a.axis.point_count() - 1));
        const Line b_axis = Line::from_points(b.axis.get_point(0), b.axis.get_point(b.axis.point_count() - 1));
        double t_a = 0.0;
        double t_b = 0.0;
        if (!Intersection::line_line_parameters(a_axis, b_axis, t_a, t_b, 0.0, false, false))
            throw std::invalid_argument(fmt::format("{}: {} runs parallel to {}", design, a.name, b.name));
        const Point on_a = a_axis.point_at(t_a);
        const Point node = b_axis.point_at(t_b);
        // a record's member_shift sets a beside b's axis on purpose (a post wider than its beam, flush with one face)
        bool member_shifted = false;
        for (const std::string& line : record.lists["parameters"])
            member_shifted = member_shifted || split_top(line, '=')[0] == "member_shift";
        if (!crossing && !member_shifted && Point::distance(on_a, node) > 1.0)
            throw std::invalid_argument(fmt::format("{}: the axes of {} and {} do not meet", design, a.name, b.name));

        Vector u = a_axis.to_vector().normalized() * (crossing || t_a < 0.5 ? 1.0 : -1.0);
        // a crossing's member lies over the carrier; when the axes meet (a cross lap) it lies over it along their common normal,
        // turned up (world up for beams crossing in plan, the plane's normal for members crossing in a truss)
        Vector common = a_axis.to_vector().cross(b_axis.to_vector());
        common = common.magnitude() > 1e-9 ? common.normalized() : Vector::z_axis();
        const double upward = std::abs(common[2]) > 1e-9 ? common[2] : std::abs(common[1]) > 1e-9 ? common[1] : common[0];
        common = upward < 0.0 ? common * -1.0 : common;
    const Vector toward = !crossing ? u : Point::distance(on_a, node) > 1e-6 ? (on_a - node).normalized() : common;
        std::pair<std::array<Vector, 2>, std::array<double, 2>> b_section = section_axes(b);
        std::pair<std::array<Vector, 2>, std::array<double, 2>> a_section = section_axes(a);
        if (b.round_radius > 0.0) {
            const Vector b_dir = b_axis.to_vector().normalized();
            const Vector b_perp = toward - b_dir * toward.dot(b_dir);
            const Vector b_up = b_perp.magnitude() > 1e-6 ? b_perp.normalized() : Plane::from_point_normal(node, b_dir).x_axis();
            b_section = {{b_up, b_dir.cross(b_up).normalized()}, {b.round_radius, b.round_radius}};
        }
        // a record's roll turned both sections about their axes (a diagonal puzzle): the frame is taken from them turned back
        for (const std::string& line : record.lists["parameters"]) {
            const std::vector<std::string> pair = split_top(line, '=');
            if (pair[0] != "roll")
                continue;
            const double roll = parameters.count("roll") ? parameters.at("roll") : std::stod(pair[1]);
            const Xform back_a = Xform::rotation(a_axis.to_vector().normalized(), -roll, true);
            const Xform back_b = Xform::rotation(b_axis.to_vector().normalized(), -roll, true);
            for (size_t i = 0; i < 2; i++) {
                a_section.first[i] = a_section.first[i].transformed(back_a);
                b_section.first[i] = b_section.first[i].transformed(back_b);
            }
        }
        const size_t k = std::abs(b_section.first[0].dot(toward)) >= std::abs(b_section.first[1].dot(toward)) ? 0 : 1;
        const Vector n = b_section.first[k] * (b_section.first[k].dot(toward) > 0.0 ? 1.0 : -1.0);
        // a level member (pitch 0) keeps its own direction: rounding noise in the dot must not turn the frame
        if (crossing && u.dot(n) < -1e-9)
            u = u * -1.0;

        const Vector along_b = b_axis.to_vector().normalized();
        const Vector lean = u * -1.0 + n * u.dot(n);
        const Vector t = lean.magnitude() > 1e-6 ? lean.normalized() : along_b;
        const Vector w = n.cross(t).normalized();
        const Vector p = w.cross(u).normalized();
        if (a.round_radius > 0.0)
            a_section = {{w, p}, {a.round_radius, a.round_radius}};
        const size_t j = std::abs(a_section.first[0].dot(w)) >= std::abs(a_section.first[1].dot(w)) ? 0 : 1;
        // a record's member_turn turns a's square section on purpose (a post set diagonally under a beam)
        bool member_turned = false;
        for (const std::string& line : record.lists["parameters"])
            member_turned = member_turned || split_top(line, '=')[0] == "member_turn";
        if (!member_turned && std::abs(a_section.first[j].dot(w)) < 0.95)
            throw std::invalid_argument(fmt::format("{}: the section of {} is turned against {}", design, a.name, b.name));

        // sizes: half of a across and along the lean, half of b's depth, its width across the joint and along the lean
        const bool along = std::abs(t.dot(along_b)) > 0.9;
        const double ah = a_section.second[1 - j];
        aw = a_section.second[j];
        const double bh = b_section.second[k];
        bw = along ? b_section.second[1 - k] : 0.5 * b_axis.length();
        const double bt = along ? 0.5 * b_axis.length() : b_section.second[1 - k];
        // the frame stays on a's axis: a shifted member's O is where its own axis meets b's face
        const Point beside = member_shifted ? node + (on_a - node) - u * (on_a - node).dot(u) : node;
        const Point face = crossing ? node + n * bh : beside + u * (bh / u.dot(n));
        names = {
            {"O", {0.0, face - origin, true}}, {"u", {0.0, u, true}}, {"n", {0.0, n, true}}, {"t", {0.0, t, true}}, {"w", {0.0, w, true}},
            {"p", {0.0, p, true}}, {"c", {0.0, along_b, true}}, {"R", {0.0, on_a - origin, true}}, {"ah", {ah}}, {"aw", {aw}}, {"bh", {bh}}, {"bw", {bw}}, {"bt", {bt}},
        };

        // parameters, given ones first; then the points, every one also widening the boxes
        for (const std::string& line : record.lists["parameters"]) {
            const std::vector<std::string> pair = split_top(line, '=');
            names[pair[0]] = {parameters.count(pair[0]) ? parameters.at(pair[0]) : evaluate(pair[1], names).number};
        }
        // a repeat writes the record's braced lines once per unit, as many as the joint's size gives
        library_repeat(record, names);

        // the boxes reach over the member's whole footprint on the face, whatever points the record names
        double reach = (face - node).dot(u) + ah * std::abs(p.dot(n)) / std::max(u.dot(n), 1e-6);
        double span = std::abs((face - node).dot(t)) + ah / std::max(u.dot(n), 1e-6);
        for (const std::string& line : record.lists["points"]) {
            const std::vector<std::string> pair = split_top(line, '=');
            names[pair[0]] = evaluate(pair[1], names);
            reach = std::max(reach, (origin + names[pair[0]].vector - node).dot(u));
            span = std::max(span, std::abs((origin + names[pair[0]].vector - node).dot(t)));
        }

        // the boxes the steps cut from: the end of a or a around the crossing, b around the node through its width or as wide as a
        const double over_a = member_overshoot(a, overshoot);
        const double over_b = member_overshoot(b, overshoot);
        const bool raw_pair = dynamic_cast<const EdgeRawElement*>(&a) != nullptr ||
                              dynamic_cast<const EdgeRawElement*>(&b) != nullptr;
        bool open_w = false;
        if (raw_pair && !crossing) {
            for (const std::string& pl : record.lists["planes"]) {
                const std::string pname = split_top(pl, '=')[0];
                if (pname == "mid" || pname == "lap" || pname == "tine_1" || pname == "tine_in_1")
                    open_w = true;
            }
        }
        const double lateral = (aw >= bw - 1e-6 || open_w) ? std::max(aw, bw) + over_b : aw;
        // across b the box reaches over the footprint of a on b, measured along t: longer where a crosses b obliquely in plan
    const double sine = std::max(t.cross(along_b).magnitude(), 0.2);
    const double t_extent = along ? span + ah + aw + over_b : (bt + aw * std::abs(t.dot(along_b))) / sine + over_b;
        const double around = 4.0 * (ah + bh) + 2.0 * bt + over_a;
        boxes["b_node"] = frame_solid(node, {t, w, n}, {-t_extent, t_extent}, {-lateral, lateral}, {-bh - over_b, bh + over_b});
        if (crossing)
            boxes["a_node"] = frame_solid(on_a, {u, w, p}, {-around, around}, {-aw - over_a, aw + over_a}, {-ah - over_a, ah + over_a});
        else
            boxes["a_end"] = frame_solid(beside, {u, w, p}, {end_reach(a, beside, u, over_a), reach + over_a}, {-aw - over_a, aw + over_a}, {-ah - over_a, ah + over_a});
    }

    // more members: each a box over its whole length, named by its letter after b (c, d, ...), its axis named by its letter and u (cu);
    // a_all and b_all the like boxes over a and b
    std::vector<const EdgeStraightElement*> whole = {&a, &b};
    whole.insert(whole.end(), more.begin(), more.end());
    for (size_t k = 0; k < whole.size(); k++) {
        const EdgeStraightElement& member = *whole[k];
        const double over_m = member_overshoot(member, overshoot);
        const std::pair<std::array<Vector, 2>, std::array<double, 2>> section = section_axes(member);
        const Point start = member.axis.get_point(0);
        const Point end = member.axis.get_point(member.axis.point_count() - 1);
        const Vector along = (end - start).normalized();
        const double half_length = 0.5 * Point::distance(start, end) + member_end_extension(member, over_m) + over_m;
        const std::string letter(1, static_cast<char>('a' + k));
        if (k >= 2)
            names[letter + "u"] = {0.0, along, true};
        boxes[k < 2 ? letter + "_all" : letter] = frame_solid(start + (end - start) * 0.5, {along, section.first[0], section.first[1]}, {-half_length, half_length}, {-section.second[0] - over_m, section.second[0] + over_m}, {-section.second[1] - over_m, section.second[1] + over_m});
    }

    // planes through a point, their normals turned away from the kept point
    std::map<std::string, Plane> planes;
    for (const std::string& line : record.lists["planes"]) {
        const std::vector<std::string> pair = split_top(line, '=');
        const std::vector<std::string> terms = split_top(pair[1], ',');
        const Point at = origin + evaluate(terms[0], names).vector;
        Vector normal = evaluate(terms[1], names).vector.normalized();
        if ((origin + evaluate(terms[2], names).vector - at).dot(normal) > 0.0)
            normal = normal * -1.0;
        planes[pair[0]] = Plane::from_point_normal(at, normal);
        names[pair[0]] = {0.0, normal, true};
    }

    // the parts: square pegs and keys, or wedges of a rectangular section narrowing from start to end, between two points;
    // each also a box the steps cut its hole with, the hole past the ends that leave the wood by its own size, so an end
    // that leaves through a face at a slant leaves no sliver
    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    const double part_over = std::max(member_overshoot(a, overshoot), member_overshoot(b, overshoot));
    std::vector<Vector> part_axes;
    for (const std::string& line : record.lists["parts"]) {
        const std::vector<std::string> pair = split_top(line, '=');
        const std::vector<std::string> terms = split_top(pair[1], ',');

        // a prism: its section through three or more named points, swept along a vector; its hole runs past its open ends like a peg's
        std::istringstream corners(terms[0]);
        std::vector<Point> section;
        std::string corner;
        bool named = true;
        while (corners >> corner) {
            named = named && names.count(corner) > 0;
            if (named)
                section.push_back(origin + names.at(corner).vector);
        }
        if (named && section.size() >= 3) {
            const Vector sweep = evaluate(terms[1], names).vector;
            const Vector axis = sweep.normalized();
            if (compute_newell(section).dot(axis) < 0.0)
                std::reverse(section.begin(), section.end());
            const std::string through = terms.size() > 2 ? terms[2] : "both";
            const double before = through == "both" || through == "start" ? part_over + 1.0 : 0.0;
            const double after = through == "both" || through == "end" ? part_over + 1.0 : 0.0;
            const Polyline start_section = Polyline(section).closed();
            const Polyline end_section = start_section.transformed(Xform::translation(sweep[0], sweep[1], sweep[2]));
            joint->parts.push_back({start_section, end_section});
            const Vector back = axis * -before;
            const Vector out = sweep + axis * after;
            boxes[pair[0]] = Mesh::loft({start_section.transformed(Xform::translation(back[0], back[1], back[2]))}, {start_section.transformed(Xform::translation(out[0], out[1], out[2]))}, true);
            part_axes.push_back(axis);
            continue;
        }

        const Point start = origin + evaluate(terms[0], names).vector;
        const Point end = origin + evaluate(terms[1], names).vector;
        const Vector up = evaluate(terms[2], names).vector;
        const bool tapered = terms.size() > 5;
        const double half_up = evaluate(terms[3], names).number;
        const double side_start = tapered ? evaluate(terms[4], names).number : half_up;
        const double side_end = tapered ? evaluate(terms[5], names).number : half_up;
        const Vector axis = (end - start).normalized();
        const std::string through = terms.size() > (tapered ? 6 : 4) ? terms[tapered ? 6 : 4] : "both";
        const double reach_out = part_over + std::max({half_up, side_start, side_end});
        const double before = through == "both" || through == "start" ? reach_out : 0.0;
        const double after = through == "both" || through == "end" ? reach_out : 0.0;
        // a folding wedge keeps the face looking along its last term flat: each section moves by what it narrows
        Vector flat(0.0, 0.0, 0.0);
        if (tapered && terms.size() > 7) {
            const Vector rise = (up - axis * up.dot(axis)).normalized();
            const Vector side = rise.cross(axis).normalized();
            flat = side * (side.dot(evaluate(terms[7], names).vector) < 0.0 ? -1.0 : 1.0);
        }
        const Vector shift_end = flat * (side_start - side_end);
        const Polyline start_section = rectangle_section(start, axis, up, half_up, side_start);
        const Polyline end_section = rectangle_section(end + shift_end, axis, up, half_up, side_end);
        joint->parts.push_back({start_section, end_section});

        // a straight part's hole is its loft run past its open ends; a wedge's is its own loft with a straight piece of its end's
        // section past each open end, since running the taper on would widen the hole along the whole wedge
        if (!tapered)
            boxes[pair[0]] = Mesh::loft({rectangle_section(start - axis * before, axis, up, half_up, side_start)}, {rectangle_section(end + axis * after, axis, up, half_up, side_end)}, true);
        else {
            std::vector<Mesh> pieces = {Mesh::loft({start_section}, {end_section}, true)};
            if (before > 0.0)
                pieces.push_back(Mesh::loft({rectangle_section(start - axis * before, axis, up, half_up, side_start)}, {rectangle_section(start + axis * 1.0, axis, up, half_up, side_start)}, true));
            if (after > 0.0)
                pieces.push_back(Mesh::loft({rectangle_section(end + shift_end - axis * 1.0, axis, up, half_up, side_end)}, {rectangle_section(end + shift_end + axis * after, axis, up, half_up, side_end)}, true));
            boxes[pair[0]] = shells_side_by_side(pieces);
        }
        part_axes.push_back(axis);
    }

    // the steps: each region its box cut by its planes, the regions of a step side by side
    for (const std::string& line : record.lists["steps"]) {
        JointCutStep step;
        step.label = line.substr(0, line.find(' '));
        step.target = static_cast<size_t>(step.label[0] - 'A');
        std::vector<Mesh> regions;
        for (const std::string& region : split_top(line.substr(line.find(' ') + 1), ';')) {
            std::istringstream tokens(region);
            std::string box;
            std::string name;
            tokens >> box;
            Mesh removal = boxes.count(box) ? boxes.at(box) : Mesh();
            while (tokens >> name) {
                if (!planes.count(name[0] == '-' ? name.substr(1) : name))
                    throw std::invalid_argument(fmt::format("{}: step {} names no plane {}", design, step.label, name));
                const Plane& plane = planes.at(name[0] == '-' ? name.substr(1) : name);
                const Plane cut = name[0] == '-' ? Plane::from_point_normal(plane.origin(), plane.z_axis() * -1.0) : plane;
                step.planes.push_back(cut);
                if (removal.number_of_faces() > 0)
                    removal = removal.cut_by_plane(cut);
            }
            regions.push_back(removal);
        }
        step.removal = shells_side_by_side(regions);
        // a step labelled P cuts the parts: a key's hole through a spline, each part keeping what another part's box leaves of it
        if (step.label[0] == 'P') {
            joint->solid_features.push_back(InteractionFeatureSolid(step.removal, SolidOperation::subtract));
            continue;
        }
        joint->steps.push_back(step);
    }

    // raw roundwood joint-zone surfacing & squared end cheeks (PhD Fig. 5.41 D & Fig. A.6)
    const EdgeRawElement* raw_a = dynamic_cast<const EdgeRawElement*>(&a);
    const EdgeRawElement* raw_b = dynamic_cast<const EdgeRawElement*>(&b);
    if (!crossing && record.fields.at("family") != "splicing" && (raw_a != nullptr || raw_b != nullptr)) {
        const Point face_pt = origin + names.at("O").vector;
        const Vector u_vec = names.at("u").vector.normalized();
        const Vector n_out = names.at("n").vector.normalized();
        const Vector t_vec = names.at("t").vector.normalized();
        const Vector w_vec = names.at("w").vector.normalized();
        const Vector p_vec = names.at("p").vector.normalized();
        const double ah_val = names.at("ah").number;
        const double bh_val = names.at("bh").number;
        const double sin_un = std::max(std::abs(u_vec.dot(n_out)), 0.25);
        const double t_span = ah_val / sin_un + 24.0;
        const double w_span = aw + 18.0;

        if (raw_b != nullptr && raw_b->using_raw_mesh()) {
            const Point sh_pt = planes.count("shoulder") ? planes.at("shoulder").origin() : face_pt;
            JointCutStep surf;
            surf.label = "B_raw_shoulder";
            surf.target = 1;
            surf.planes = {Plane::from_point_normal(sh_pt, n_out)};
            surf.removal = frame_solid(sh_pt, {t_vec, w_vec, n_out}, {-t_span, t_span}, {-w_span, w_span}, {0.0, part_over + 25.0});
            joint->steps.push_back(surf);

            if (planes.count("end") && (face_pt - planes.at("end").origin()).dot(n_out) >= 2.0 * bh_val - 1.0) {
                const Point exit_pt = face_pt - u_vec * (2.0 * bh_val / sin_un);
                const Vector n_back = n_out * -1.0;
                JointCutStep back_surf;
                back_surf.label = "B_raw_exit";
                back_surf.target = 1;
                back_surf.planes = {Plane::from_point_normal(exit_pt, n_back)};
                back_surf.removal = frame_solid(exit_pt, {t_vec, w_vec, n_back}, {-t_span, t_span}, {-w_span, w_span}, {0.0, part_over + 25.0});
                joint->steps.push_back(back_surf);
            }
        }

        if (raw_a != nullptr && raw_a->using_raw_mesh()) {
            const double u_min = end_reach(a, face_pt, u_vec, part_over);
            const double u_entry = ah_val * std::abs(p_vec.dot(n_out)) / sin_un + 16.0;
            if (u_entry > u_min + 1.0) {
                const double ext = part_over + 25.0;
                const std::vector<Mesh> slabs = {
                    frame_solid(face_pt, {u_vec, w_vec, p_vec}, {u_min, u_entry}, {aw, aw + ext}, {-ah_val - ext, ah_val + ext}),
                    frame_solid(face_pt, {u_vec, w_vec, p_vec}, {u_min, u_entry}, {-aw - ext, -aw}, {-ah_val - ext, ah_val + ext}),
                    frame_solid(face_pt, {u_vec, w_vec, p_vec}, {u_min, u_entry}, {-aw - ext, aw + ext}, {ah_val, ah_val + ext}),
                    frame_solid(face_pt, {u_vec, w_vec, p_vec}, {u_min, u_entry}, {-aw - ext, aw + ext}, {-ah_val - ext, -ah_val}),
                };
                JointCutStep trim_a;
                trim_a.label = "A_raw_trim";
                trim_a.target = 0;
                trim_a.removal = shells_side_by_side(slabs);
                joint->steps.push_back(trim_a);
            }
        }
    }

    // the ways a goes in, across only when it is as wide as b; b the opposite ways; "v; m1; m2" approaches along v, then makes
    // the moves m1, m2 (in, then along the slot), b the same moves undone; a move "turn P, d, degrees" turns the piece about the
    // line through P along d
    joint->target_insertions = {{}, {}};
    joint->target_legs = {{}, {}};
    // the ways the member goes in, the carrier the opposite ways; "part = v" gives a part its way in instead of its axis
    std::map<std::string, Vector> part_ways;
    std::map<std::string, std::vector<JointMove>> part_legs;
    for (const std::string& line : record.lists["insertions"]) {
        const bool named = line.find('=') != std::string::npos;
        const std::vector<std::string> pair = split_top(line, '=');
        const std::vector<std::string> moves = split_top(named ? pair[1] : line, ';');
        std::vector<JointMove> legs;
        for (size_t m = 1; m < moves.size(); m++) {
            const std::string& move = moves[m];
            if (move.rfind("turn ", 0) != 0) {
                legs.push_back(JointMove::slide(evaluate(move, names).vector));
                continue;
            }
            const std::vector<std::string> terms = split_top(move.substr(5), ',');
            if (terms.size() != 3)
                throw std::invalid_argument(fmt::format("{}: a turn is \"turn point, direction, degrees\", not \"{}\"", design, move));
            const Point pivot = origin + evaluate(terms[0], names).vector;
            legs.push_back(JointMove::turn(Line::from_points(pivot, pivot + evaluate(terms[1], names).vector.normalized()), evaluate(terms[2], names).number));
        }
        if (named) {
            part_ways[pair[0]] = evaluate(moves[0], names).vector.normalized();
            part_legs[pair[0]] = legs;
            continue;
        }
        const bool through = moves[0].rfind("through ", 0) == 0;
        if (through && aw < bw - 1e-6)
            continue;
        const Vector direction = evaluate(through ? moves[0].substr(8) : moves[0], names).vector.normalized();
        bool repeated = false;
        for (const Vector& known : joint->target_insertions[0])
            repeated = repeated || known.dot(direction) > 0.9999;
        if (repeated && legs.empty())
            continue;
        std::vector<JointMove> turned;
        for (const JointMove& leg : legs)
            turned.push_back(leg.reversed());
        joint->target_insertions[0].push_back(direction);
        joint->target_insertions[1].push_back(direction * -1.0);
        joint->target_legs[0].push_back(legs);
        joint->target_legs[1].push_back(turned);
    }

    // "a = v" and "b = v" give the member and the carrier their own ways in, each against a base the record names
    for (size_t k = 0; k < 2; k++) {
        const std::string letter(1, static_cast<char>('a' + k));
        if (!part_ways.count(letter))
            continue;
        joint->target_insertions[k] = {part_ways.at(letter)};
        joint->target_legs[k] = {part_legs.at(letter)};
    }

    // more members go in along the way their letter names ("c = v")
    for (size_t k = 0; k < more.size(); k++) {
        const std::string letter(1, static_cast<char>('c' + k));
        joint->target_insertions.push_back(part_ways.count(letter) ? std::vector<Vector>{part_ways.at(letter)} : std::vector<Vector>{});
        joint->target_legs.push_back(part_legs.count(letter) ? std::vector<std::vector<JointMove>>{part_legs.at(letter)} : std::vector<std::vector<JointMove>>{});
    }

    for (size_t k = 0; k < part_axes.size(); k++) {
        const std::string part = split_top(record.lists["parts"][k], '=')[0];
        if (part_ways.count(part))
            joint->target_insertions.push_back({part_ways.at(part)});
        else
            joint->target_insertions.push_back({part_axes[k], part_axes[k] * -1.0});
        joint->target_legs.push_back(part_legs.count(part) ? std::vector<std::vector<JointMove>>{part_legs.at(part)} : std::vector<std::vector<JointMove>>{});
    }

    // round posts a member's cut keeps: "letter = start, end, radius", an exact cylinder from start to end
    joint->target_posts.assign(2 + more.size(), {});
    for (const std::string& line : record.lists["posts"]) {
        const std::vector<std::string> pair = split_top(line, '=');
        const std::vector<std::string> terms = split_top(pair[1], ',');
        if (pair.size() != 2 || pair[0].size() != 1 || terms.size() != 3 || static_cast<size_t>(pair[0][0] - 'a') >= joint->target_posts.size())
            throw std::invalid_argument(fmt::format("{}: a post is \"letter = start, end, radius\", not \"{}\"", design, line));
        joint->target_posts[static_cast<size_t>(pair[0][0] - 'a')].push_back(Line::from_points(origin + evaluate(terms[0], names).vector, origin + evaluate(terms[1], names).vector));
        joint->post_radius = evaluate(terms[2], names).number;
    }

    joint->name = design;
    joint->design = design;
    joint->targets = {a.guid(), b.guid()};
    for (const EdgeStraightElement* member : more)
        joint->targets.push_back(member->guid());
    for (int category = 0; category <= static_cast<int>(JointCategory::end_top); category++)
        if (to_string(static_cast<JointCategory>(category)) == record.fields.at("category"))
            joint->category = static_cast<JointCategory>(category);
    for (int family = 0; family <= static_cast<int>(JointFamily::lap); family++)
        if (to_string(static_cast<JointFamily>(family)) == record.fields.at("family"))
            joint->family = static_cast<JointFamily>(family);

    return joint;
}

// ═══════════════════════════════════════════════════════════════════════════
// Geometry
// ═══════════════════════════════════════════════════════════════════════════
bool JointBeamElement::is_connector() const {
    return !parts.empty() || !cutters.empty() || pre_drill;
}

Vector JointBeamElement::insertion(size_t target) const {

    if (is_connector())
        return target < insertions.size() ? insertions[target] : Vector(0.0, 0.0, 0.0);

    const std::array<Point, 2> centres = {
        Point::centroid(
            {feature.volumes[0][0],
             feature.volumes[0][2],
             feature.volumes[1][0],
             feature.volumes[1][2]}
        ),
        Point::centroid(
            {feature.volumes[2][0],
             feature.volumes[2][2],
             feature.volumes[3][0],
             feature.volumes[3][2]}
        ),
    };
    const size_t other = target == 0 ? 1 : 0;
    const Vector away = centres[target] - centres[other];

    Vector direction = feature.normal;
    if (feature.end_type != 0)
        direction = std::abs(feature.axes[0].dot(away)) >= std::abs(feature.axes[1].dot(away))
                        ? feature.axes[0]
                        : feature.axes[1];
    if (direction.dot(away) < 0.0)
        direction = direction * -1.0;

    return direction.normalized();
}

std::vector<Vector> JointBeamElement::insertion_directions(size_t target) const {

    if (!target_insertions.empty() || !is_connector() || insertion(target).magnitude() == 0.0)
        return JointElement::insertion_directions(target);

    return {insertion(target) * -1.0};
}

std::shared_ptr<Interaction> JointBeamElement::interaction(size_t target) const {

    // a joint with a procedure: its steps' removals on this target
    if (!steps.empty())
        return JointElement::interaction(target);

    // a butt: the block this target gains or loses
    if (is_butt)
        return std::make_shared<InteractionFeatureSolid>(butt_solids.at(target));

    // pins: their holes are pre-drilled lines the targets read, nothing is cut
    if (pre_drill)
        return std::make_shared<InteractionFeaturePlateBeam>();

    // a connector: the cutters for this target lofted into one solid, and its pins
    if (is_connector()) {
        Mesh mesh;

        if (target < cutters.size())
            for (const std::array<Polyline, 2>& cutter : cutters[target])
                append_mesh(mesh, Mesh::loft({cutter[0]}, {cutter[1]}, true));

        const std::shared_ptr<InteractionFeatureSolid> cut =
            std::make_shared<InteractionFeatureSolid>();
        cut->mesh = mesh;
        cut->drills = drill_lines;
        cut->drill_radius = line_radius;
        cut->drill_tolerance = chord_tolerance;

        return cut;
    }

    // a beam-to-beam joint: its four volumes, male and female corners swapped for the second target
    const std::shared_ptr<InteractionFeatureBeam> volumes =
        std::make_shared<InteractionFeatureBeam>(feature);
    volumes->guid() = ::guid();

    if (target == 1) {
        std::swap(volumes->volumes[0], volumes->volumes[2]);
        std::swap(volumes->volumes[1], volumes->volumes[3]);
        std::swap(volumes->axes[0], volumes->axes[1]);
    }

    return volumes;
}

Mesh JointBeamElement::part_mesh(size_t index) const {
    return Mesh::loft({parts.at(index)[0]}, {parts.at(index)[1]}, true);
}

std::vector<InteractionFeatureSolid> JointBeamElement::part_features(size_t index) const {

    const Mesh part = part_mesh(index);
    std::vector<InteractionFeatureSolid> cuts;

    // a cut that would leave nothing of this part is another part's: a key sits inside its box's mortise
    for (const InteractionFeatureSolid& cut : solid_features) {
        const Mesh left = solid_difference(part, {cut.mesh});
        if (left.number_of_faces() > 0 && compute_volume(left) > 1e-6 * compute_volume(part))
            cuts.push_back(cut);
    }

    InteractionFeatureSolid bores;

    for (const Line& pin : drill_lines)
        if (!inside_stretches(part, pin).empty())
            bores.drills.push_back(pin);

    if (!bores.drills.empty()) {
        bores.drill_radius = line_radius;
        bores.drill_tolerance = chord_tolerance;
        cuts.push_back(bores);
    }

    return cuts;
}

BRep JointBeamElement::part_brep(size_t index) const {

    const std::vector<InteractionFeatureSolid> cuts = part_features(index);

    return cuts.empty() ? brep_between_loops({parts[index][0]}, {parts[index][1]})
                        : solid_features_brep(part_mesh(index), cuts);
}

std::vector<std::shared_ptr<JointElement>> JointBeamElement::children() const {

    std::vector<std::shared_ptr<JointElement>> result;

    for (size_t i = 0; i < parts.size(); i++)
        result.push_back(std::make_shared<JointConnectorPartElement>(
            *this, i, parts.size() == 1 ? name + "_part" : fmt::format("{}_part_{}", name, i)
        ));

    for (size_t i = 0; i < drill_lines.size(); i++) {
        result.push_back(std::make_shared<JointPinElement>(drill_lines[i], line_radius, chord_tolerance));
        result.back()->name = fmt::format("{}_pin_{}", name, i);
    }

    return result;
}

const Mesh& JointBeamElement::element_geometry_mesh() const {

    if (!is_connector())
        return JointElement::element_geometry_mesh();

    if (!mesh_)
        mesh_ = Mesh();

    return *mesh_;
}

const BRep& JointBeamElement::element_geometry_brep() const {

    if (!is_connector())
        return JointElement::element_geometry_brep();

    if (!brep_)
        brep_ = BRep();

    return *brep_;
}

std::vector<std::array<Polyline, 2>> JointBeamElement::bodies() const {

    if (!parts.empty())
        return parts;

    std::vector<std::array<Polyline, 2>> result;

    for (int k = 0; k < 4; k += 2)
        if (feature.volumes[k].point_count() >= 4 && feature.volumes[k + 1].point_count() >= 4)
            result.push_back({feature.volumes[k], feature.volumes[k + 1]});

    return result;
}

// ═══════════════════════════════════════════════════════════════════════════
// Transformation
// ═══════════════════════════════════════════════════════════════════════════
void JointBeamElement::place(const Xform& xform) {

    JointElement::place(xform);

    for (Polyline& volume : feature.volumes)
        volume = volume.transformed(xform);
    feature.normal = feature.normal.transformed(xform);
    for (Vector& axis : feature.axes)
        axis = axis.transformed(xform);
    for (Vector& insertion : insertions)
        insertion = insertion.transformed(xform);

    for (std::array<Polyline, 2>& part : parts)
        part = {part[0].transformed(xform), part[1].transformed(xform)};

    for (std::vector<std::array<Polyline, 2>>& target : cutters)
        for (std::array<Polyline, 2>& cutter : target)
            cutter = {cutter[0].transformed(xform), cutter[1].transformed(xform)};

    for (Mesh& gain : gains)
        gain = gain.transformed(xform);

    for (InteractionFeatureSolid& cut : solid_features)
        cut = cut.transformed(xform);
}

// ═══════════════════════════════════════════════════════════════════════════
// Protobuf
// ═══════════════════════════════════════════════════════════════════════════
void JointBeamElement::write_proto(wood_proto::JointElement& proto) const {

    JointElement::write_proto(proto);

    if (!proto.mutable_beam_feature()->ParseFromString(feature.pb_dumps()))
        throw std::runtime_error("Invalid beam feature");

    for (const std::array<Polyline, 2>& part : parts)
        for (const Polyline& loop : part)
            if (!proto.add_parts()->ParseFromString(loop.pb_dumps()))
                throw std::runtime_error("Invalid connector part");

    proto.set_drill_overshoot(drill_overshoot);
    proto.set_pre_drill(pre_drill);

    for (const Vector& insertion : insertions)
        if (!proto.add_insertions()->ParseFromString(insertion.pb_dumps()))
            throw std::runtime_error("Invalid connector insertion");

    for (const InteractionFeatureSolid& cut : solid_features)
        if (!proto.add_solid_features()->ParseFromString(cut.pb_dumps()))
            throw std::runtime_error("Invalid connector cut");

    for (const std::vector<std::array<Polyline, 2>>& target : cutters) {
        wood_proto::JointCutter* cutter = proto.add_cutters();

        for (const std::array<Polyline, 2>& pair : target)
            for (const Polyline& loop : pair)
                if (!cutter->add_loops()->ParseFromString(loop.pb_dumps()))
                    throw std::runtime_error("Invalid connector cutter");
    }
}

void JointBeamElement::read_proto(const wood_proto::JointElement& proto) {

    JointElement::read_proto(proto);

    for (int i = 0; i + 1 < proto.parts_size(); i += 2) {
        const Polyline bottom_loop = Polyline::pb_loads(proto.parts(i).SerializeAsString());
        const Polyline top_loop = Polyline::pb_loads(proto.parts(i + 1).SerializeAsString());
        parts.push_back({bottom_loop, top_loop});
    }

    drill_overshoot = proto.drill_overshoot();
    pre_drill = proto.pre_drill();

    for (const laika_proto::Vector& insertion : proto.insertions())
        insertions.push_back(Vector::pb_loads(insertion.SerializeAsString()));

    for (const wood_proto::InteractionFeatureSolid& cut : proto.solid_features())
        solid_features.push_back(InteractionFeatureSolid::pb_loads(cut.SerializeAsString()));

    for (const wood_proto::JointCutter& cutter : proto.cutters()) {
        cutters.push_back({});

        for (int i = 0; i + 1 < cutter.loops_size(); i += 2) {
            const Polyline bottom_loop = Polyline::pb_loads(cutter.loops(i).SerializeAsString());
            const Polyline top_loop = Polyline::pb_loads(cutter.loops(i + 1).SerializeAsString());
            cutters.back().push_back({bottom_loop, top_loop});
        }
    }

    if (!proto.has_beam_feature())
        return;

    const std::shared_ptr<Interaction> loaded =
        Interaction::pb_loads(proto.beam_feature().SerializeAsString());

    const std::shared_ptr<InteractionFeatureBeam> feature =
        std::dynamic_pointer_cast<InteractionFeatureBeam>(loaded);

    if (!feature)
        throw std::runtime_error("Invalid beam joint feature");

    this->feature = *feature;
}

}
