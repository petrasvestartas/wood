#include "pch.h"
#include "wood_element_geometry.h"
#include "wood_element_face_curved.h"
#include "primitives.h"
#include <map>

namespace wood_session {

/// The curve with its domain set to [0, 1], the parametrisation the ruled patches between the curves use.
static NurbsCurve unit_domain(const NurbsCurve& curve) {

    NurbsCurve unit = curve;
    unit.set_domain(0.0, 1.0);

    return unit;
}

/// The straight segment between two points as a degree one curve.
static NurbsCurve segment(const Point& from, const Point& to) {
    return NurbsCurve::create(false, 1, {from, to});
}

/// The index of the solid's vertex nearest the point: the corner of a patch found among the eight corners of the plate.
static int corner_vertex(const BRep& solid, const Point& point) {

    int nearest = 0;

    for (int i = 1; i < static_cast<int>(solid.m_vertices.size()); i++)
        if (solid.m_vertices[i].point.distance(point) <
            solid.m_vertices[nearest].point.distance(point))
            nearest = i;

    return nearest;
}

/// The edge between two of the solid's vertices, in the table keyed by the smaller then the larger vertex index.
static int edge_between(const std::map<std::pair<int, int>, int>& edges, int a, int b) {
    return edges.at({std::min(a, b), std::max(a, b)});
}

/// A face on the patch's whole domain.
static int patch_face(
    BRep& solid, const NurbsSurface& patch, const std::map<std::pair<int, int>, int>& edges
) {

    const std::pair<double, double> du = patch.domain(0);
    const std::pair<double, double> dv = patch.domain(1);
    const std::array<Point, 4> uv = {
        Point(du.first, dv.first, 0.0),
        Point(du.second, dv.first, 0.0),
        Point(du.second, dv.second, 0.0),
        Point(du.first, dv.second, 0.0),
    };
    const std::array<int, 4> corners = {
        corner_vertex(solid, patch.point_at_corner(0, 0)),
        corner_vertex(solid, patch.point_at_corner(1, 0)),
        corner_vertex(solid, patch.point_at_corner(1, 1)),
        corner_vertex(solid, patch.point_at_corner(0, 1)),
    };
    const int surface = solid.add_surface(patch);
    std::vector<BRepRef> wire;

    for (size_t k = 0; k < 4; k++) {
        const size_t next = (k + 1) % 4;
        const int edge = edge_between(edges, corners[k], corners[next]);
        const bool forward = solid.m_edges[edge].start_vertex == corners[k];
        solid.add_pcurve(
            edge,
            surface,
            solid.add_curve_2d(forward ? segment(uv[k], uv[next]) : segment(uv[next], uv[k]))
        );
        wire.push_back({edge, forward ? BRepOrientation::Forward : BRepOrientation::Reversed});
    }

    return solid.add_face(surface, {{solid.add_wire(wire), BRepOrientation::Forward}});
}

/// Whether the two curves lie in one plane: every control point of both within a micron of the plane through the first one's ends and
/// the second one's start.
static bool coplanar(const NurbsCurve& first, const NurbsCurve& second) {

    const Point a = first.point_at(first.domain_start());
    const Point b = first.point_at(first.domain_end());
    const Point c = second.point_at(second.domain_start());
    const Vector normal = (b - a).cross(c - a);
    if (normal.magnitude() < 1e-9)
        return false;
    const Vector unit = normal.normalized();
    for (const NurbsCurve* curve : {&first, &second})
        for (int i = 0; i < curve->cv_count(); i++)
            if (std::abs((curve->get_cv(i) - a).dot(unit)) > 1e-3)
                return false;

    return true;
}

/// A flat face through the loop of corners (vertices of the solid, in order around it): the plane as one patch over the box of its
/// edges' control points, and each edge's pcurve its 3D curve mapped into the patch's parameters, exact for arcs, so a cut through
/// the face meets a plane and not a ruled surface; the patch, wound so the loop runs counter-clockwise in its parameters, is
/// returned with the face.
static std::pair<int, NurbsSurface> plane_face(
    BRep& solid, std::array<int, 4> corners, const std::map<std::pair<int, int>, int>& edges
) {

    // the plane's frame: from the first corner along the first edge, and across it in the loop's plane
    const Point origin = solid.m_vertices[corners[0]].point;
    const Vector along = (solid.m_vertices[corners[1]].point - origin).normalized();
    const Vector normal = along.cross(solid.m_vertices[corners[3]].point - origin).normalized();
    const Vector across = normal.cross(along);

    // the box of every edge's control points in that frame, a little larger, as a ruled patch between two straight sides
    double low_u = std::numeric_limits<double>::infinity();
    double high_u = -low_u;
    double low_v = low_u;
    double high_v = -low_u;
    for (size_t k = 0; k < 4; k++) {
        const NurbsCurve& curve = solid.m_curves_3d[solid.m_edges[edge_between(edges, corners[k], corners[(k + 1) % 4])].curve_3d_index].nurbs();
        for (int i = 0; i < curve.cv_count(); i++) {
            const Vector offset = curve.get_cv(i) - origin;
            low_u = std::min(low_u, offset.dot(along));
            high_u = std::max(high_u, offset.dot(along));
            low_v = std::min(low_v, offset.dot(across));
            high_v = std::max(high_v, offset.dot(across));
        }
    }
    const double margin = 0.01 * std::max(high_u - low_u, high_v - low_v);
    low_u -= margin;
    high_u += margin;
    low_v -= margin;
    high_v += margin;
    const auto at = [&](double u, double v) { return origin + along * u + across * v; };
    const NurbsSurface patch = Primitives::create_ruled(segment(at(low_u, low_v), at(high_u, low_v)), segment(at(low_u, high_v), at(high_u, high_v)));

    // a point of the plane in the patch's parameters, from its corners: the patch is a rectangle
    const Point a = patch.point_at_corner(0, 0);
    const Vector side_u = patch.point_at_corner(1, 0) - a;
    const Vector side_v = patch.point_at_corner(0, 1) - a;
    const std::pair<double, double> du = patch.domain(0);
    const std::pair<double, double> dv = patch.domain(1);
    const auto parameters = [&](const Point& point) {
        const Vector offset = point - a;
        return Point(
            du.first + offset.dot(side_u) / side_u.dot(side_u) * (du.second - du.first),
            dv.first + offset.dot(side_v) / side_v.dot(side_v) * (dv.second - dv.first),
            0.0
        );
    };

    // the loop counter-clockwise in the parameters
    double area = 0.0;
    for (size_t k = 0; k < 4; k++) {
        const Point p = parameters(solid.m_vertices[corners[k]].point);
        const Point q = parameters(solid.m_vertices[corners[(k + 1) % 4]].point);
        area += p[0] * q[1] - q[0] * p[1];
    }
    if (area < 0.0)
        std::reverse(corners.begin(), corners.end());

    // every edge's pcurve: its 3D curve, every control point mapped into the parameters with its weight kept
    const int surface = solid.add_surface(patch);
    std::vector<BRepRef> wire;
    for (size_t k = 0; k < 4; k++) {
        const int edge = edge_between(edges, corners[k], corners[(k + 1) % 4]);
        const bool forward = solid.m_edges[edge].start_vertex == corners[k];
        NurbsCurve pcurve = solid.m_curves_3d[solid.m_edges[edge].curve_3d_index].nurbs();
        for (int i = 0; i < pcurve.cv_count(); i++) {
            const double weight = pcurve.weight(i);
            const Point mapped = parameters(pcurve.get_cv(i));
            pcurve.set_cv_4d(i, mapped[0] * weight, mapped[1] * weight, 0.0, weight);
        }
        solid.add_pcurve(edge, surface, solid.add_curve_2d(pcurve));
        wire.push_back({edge, forward ? BRepOrientation::Forward : BRepOrientation::Reversed});
    }

    return {solid.add_face(surface, {{solid.add_wire(wire), BRepOrientation::Forward}}), patch};
}

/// The point at the middle of the patch's domain.
static Point patch_centre(const NurbsSurface& patch) {

    const std::pair<double, double> du = patch.domain(0);
    const std::pair<double, double> dv = patch.domain(1);

    return patch.point_at(0.5 * (du.first + du.second), 0.5 * (dv.first + dv.second));
}

/// The patch's own normal at the middle of its domain.
static Vector patch_normal(const NurbsSurface& patch) {

    const std::pair<double, double> du = patch.domain(0);
    const std::pair<double, double> dv = patch.domain(1);

    return patch.normal_at(0.5 * (du.first + du.second), 0.5 * (dv.first + dv.second));
}

// ═══════════════════════════════════════════════════════════════════════════
// Constructors
// ═══════════════════════════════════════════════════════════════════════════
FaceCurvedElement::FaceCurvedElement(
    const NurbsCurve& outer_a,
    const NurbsCurve& outer_b,
    const NurbsCurve& inner_a,
    const NurbsCurve& inner_b,
    const std::string& name
)
    : FaceElement(name), outer_a(outer_a), outer_b(outer_b), inner_a(inner_a), inner_b(inner_b) {

    if (!outer_a.is_valid() || !outer_b.is_valid() || !inner_a.is_valid() || !inner_b.is_valid())
        throw std::invalid_argument("A curved plate needs four valid meridians");
}

// ═══════════════════════════════════════════════════════════════════════════
// Geometry
// ═══════════════════════════════════════════════════════════════════════════
std::array<NurbsSurface, 6> FaceCurvedElement::compute_patches() const {

    const NurbsCurve outer_start =
        segment(outer_a.point_at(outer_a.domain_start()), outer_b.point_at(outer_b.domain_start()));
    const NurbsCurve inner_start =
        segment(inner_a.point_at(inner_a.domain_start()), inner_b.point_at(inner_b.domain_start()));
    const NurbsCurve outer_end =
        segment(outer_a.point_at(outer_a.domain_end()), outer_b.point_at(outer_b.domain_end()));
    const NurbsCurve inner_end =
        segment(inner_a.point_at(inner_a.domain_end()), inner_b.point_at(inner_b.domain_end()));

    // every patch ruled between two boundary curves, the faces opposite each other in pairs: outer and inner, side a and side b, start cap and end cap
    return {
        Primitives::create_ruled(outer_a, outer_b),
        Primitives::create_ruled(inner_a, inner_b),
        Primitives::create_ruled(outer_a, inner_a),
        Primitives::create_ruled(outer_b, inner_b),
        Primitives::create_ruled(outer_start, inner_start),
        Primitives::create_ruled(outer_end, inner_end),
    };
}

BRep FaceCurvedElement::compute_solid(const std::array<NurbsSurface, 6>& patches) const {

    BRep solid;
    solid.name = name;

    // vertices: the eight corners, the start and the end of every meridian, vertex 2k and 2k + 1 of meridian k
    const std::array<NurbsCurve, 4> meridians = {outer_a, outer_b, inner_a, inner_b};

    for (const NurbsCurve& meridian : meridians) {
        solid.add_vertex(meridian.point_at(meridian.domain_start()));
        solid.add_vertex(meridian.point_at(meridian.domain_end()));
    }

    // edges: the four meridians on [0, 1] between their ends, then at each end the four rulings between the meridians' starts, then their ends: outer, inner, side a and side b
    const std::array<std::pair<int, int>, 4> rulings = {{{0, 2}, {4, 6}, {0, 4}, {2, 6}}};
    std::map<std::pair<int, int>, int> edges;

    for (int k = 0; k < 4; k++)
        edges[{2 * k, 2 * k + 1}] =
            solid.add_edge(solid.add_curve_3d(unit_domain(meridians[k])), 2 * k, 2 * k + 1);

    for (int end = 0; end < 2; end++)
        for (const std::pair<int, int>& ruling : rulings) {
            const int start = ruling.first + end;
            const int stop = ruling.second + end;
            const NurbsCurve line =
                segment(solid.m_vertices[start].point, solid.m_vertices[stop].point);
            edges[{start, stop}] = solid.add_edge(solid.add_curve_3d(line), start, stop);
        }

    // faces: every patch on its whole domain, bounded by the edges between its corners; a flat side, where its outer and inner
    // meridians lie in one plane, a plane trimmed by them instead of the ruled patch between them
    std::array<int, 6> faces;
    std::array<NurbsSurface, 6> surfaces = patches;
    const std::array<std::array<int, 4>, 2> sides = {{{0, 1, 5, 4}, {2, 3, 7, 6}}};

    for (size_t i = 0; i < 6; i++) {
        const bool side = i == 2 || i == 3;
        if (side && coplanar(meridians[i == 2 ? 0 : 1], meridians[i == 2 ? 2 : 3])) {
            const std::pair<int, NurbsSurface> flat = plane_face(solid, sides[i - 2], edges);
            faces[i] = flat.first;
            surfaces[i] = flat.second;
        } else {
            faces[i] = patch_face(solid, patches[i], edges);
        }
    }

    // shell: every face wound outwards, forward where the patch's own normal points away from the face opposite it
    std::vector<BRepRef> shell;

    for (size_t i = 0; i < 6; i++) {
        const Vector away = patch_centre(surfaces[i]) - patch_centre(surfaces[i ^ 1]);
        const bool outward = patch_normal(surfaces[i]).dot(away) > 0.0;
        shell.push_back({faces[i], outward ? BRepOrientation::Forward : BRepOrientation::Reversed});
    }

    solid.add_solid({{solid.add_shell(shell), BRepOrientation::Forward}});

    return solid;
}

const Mesh& FaceCurvedElement::element_geometry_mesh() const {

    if (!_element_geometry_mesh) {
        Mesh mesh;

        for (const Mesh& face : element_geometry_brep().face_meshes()) {
            std::map<size_t, size_t> keys;

            for (const std::pair<const size_t, std::vector<size_t>>& entry : face.face) {
                std::vector<size_t> corners;

                for (const size_t vertex : entry.second) {
                    if (!keys.count(vertex))
                        keys[vertex] = mesh.add_vertex(face.vertex.at(vertex).position());

                    corners.push_back(keys[vertex]);
                }

                mesh.add_face(corners);
            }
        }

        _element_geometry_mesh = mesh;
    }

    return *_element_geometry_mesh;
}

const BRep& FaceCurvedElement::element_geometry_brep() const {

    if (!_element_geometry_brep)
        _element_geometry_brep = compute_solid(compute_patches());

    return *_element_geometry_brep;
}

Mesh FaceCurvedElement::closed_mesh(size_t divisions) const {

    // per station its four corners, outer a, outer b, inner b, inner a
    const std::array<const NurbsCurve*, 4> meridians = {&outer_a, &outer_b, &inner_b, &inner_a};
    std::vector<Point> points;
    for (size_t k = 0; k <= divisions; k++)
        for (const NurbsCurve* meridian : meridians) {
            const double share = static_cast<double>(k) / static_cast<double>(divisions);
            points.push_back(meridian->point_at(meridian->domain_start() + (meridian->domain_end() - meridian->domain_start()) * share));
        }

    // two triangles per patch and division, both sides of a shared crease along the same diagonal, then the caps
    std::vector<std::vector<size_t>> faces = {{0, 2, 1}, {0, 3, 2}};
    for (size_t k = 0; k < divisions; k++)
        for (size_t side = 0; side < 4; side++) {
            const size_t a = 4 * k + side;
            const size_t b = 4 * k + (side + 1) % 4;
            faces.push_back({a, b, b + 4});
            faces.push_back({a, b + 4, a + 4});
        }
    const size_t last = 4 * divisions;
    faces.push_back({last, last + 1, last + 2});
    faces.push_back({last, last + 2, last + 3});
    const Mesh solid = Mesh::from_vertices_and_faces(points, faces);

    return cut_mesh(solid, feature_planes());
}

void FaceCurvedElement::place(const Xform& xform) {

    Element::place(xform);
    outer_a.transform(xform);
    outer_b.transform(xform);
    inner_a.transform(xform);
    inner_b.transform(xform);

    for (InteractionFeatureSolid& feature : solid_features)
        feature = feature.transformed(xform);

    for (InteractionFeaturePlane& feature : plane_features)
        feature = feature.transformed(xform);

    _element_geometry_mesh.reset();
    _element_geometry_brep.reset();
    _model_mesh_cache.reset();
    _model_brep_cache.reset();
}

const BRep& FaceCurvedElement::model_geometry_brep() const {

    if (plane_features.empty() && solid_features.empty())
        return WoodElement::model_geometry_brep();

    if (!_model_brep_cache)
        _model_brep_cache =
            exact_solid_features(cut_brep(element_geometry_brep(), feature_planes()), solid_features);

    return *_model_brep_cache;
}

Mesh FaceCurvedElement::trimmed_mesh() const {

    if (solid_features.empty())
        return stock_mesh();

    return element_geometry_brep().tessellate(1.0);
}

void FaceCurvedElement::compute_geometry_mesh_impl() {
    set_geometry(model_geometry_mesh());
    set_features(session_features(*this));
}

void FaceCurvedElement::compute_geometry_brep_impl() {
    set_geometry(model_geometry_brep());
    set_features(session_features(*this));
}

}
