#include "pch.h"
#include "loft_panels_guide.h"

namespace wood_loft_panels {

/// The polygons as point lists, closing points dropped, for the loft.
static std::vector<std::vector<Point>> open_points(const std::vector<Polyline>& polylines) {

    std::vector<std::vector<Point>> polygons;
    for (const Polyline& polyline : polylines) {
        std::vector<Point> points = polyline.get_points();
        if (points.size() > 1 && points.front().distance(points.back()) < 1e-9)
            points.pop_back();
        polygons.push_back(points);
    }

    return polygons;
}

LoftPanelsGuide::LoftPanelsGuide(const std::vector<Polyline>& top, const std::vector<Polyline>& bottom, double merge_precision)
    : WoodSession("loft_panels_guide"), top(top), bottom(bottom), merge_precision(merge_precision) {

    // panels: every polygon pair lofted, walls paired by the top edge they share
    const LoftResult panels = compute_loft();
    loft = panels;

    // surfaces: the original and the offset outlines, each in its group
    const std::shared_ptr<TreeNode> top_group = add_group("top_polylines");
    for (const Polyline& outline : top)
        add_polyline(outline, top_group);
    const std::shared_ptr<TreeNode> bottom_group = add_group("bottom_polylines");
    for (const Polyline& outline : bottom)
        add_polyline(outline, bottom_group);
}

LoftResult LoftPanelsGuide::compute_loft() const {
    return Mesh::loft_panels(open_points(top), open_points(bottom), merge_precision);
}

LoftPanelsGuide LoftPanelsGuide::offset(const Mesh& surface, double depth) {

    std::vector<Polyline> tops;
    std::vector<Polyline> bottoms;
    for (const size_t face : surface.faces()) {
        const std::vector<size_t> corners = *surface.face_vertices(face);
        const Vector normal = surface.face_normal(face)->normalized();
        const size_t count = corners.size();
        const Plane offset_plane = Plane::from_point_normal(*surface.vertex_point(corners[0]) - normal * depth, normal);

        // the mitre plane of every edge: through it, halving the angle to the neighbour, upright on a boundary edge
        std::vector<Plane> mitres;
        for (size_t k = 0; k < count; k++) {
            const Point start = *surface.vertex_point(corners[k]);
            const Point end = *surface.vertex_point(corners[(k + 1) % count]);
            const std::optional<size_t> neighbour = surface.halfedge_face({corners[(k + 1) % count], corners[k]});
            Vector across = normal.cross(end - start).normalized();
            if (neighbour)
                across = (normal - surface.face_normal(*neighbour)->normalized()).normalized();
            mitres.push_back(Plane::from_point_normal(start, across));
        }

        // the outlines: the face, and its offset corner by corner where the two mitres of the corner meet the offset plane
        std::vector<Point> top_points;
        std::vector<Point> bottom_points;
        for (size_t k = 0; k < count; k++) {
            top_points.push_back(*surface.vertex_point(corners[k]));
            const std::optional<Point> corner = Intersection::plane_plane_plane(offset_plane, mitres[(k + count - 1) % count], mitres[k]);
            bottom_points.push_back(corner ? *corner : top_points.back() - normal * depth);
        }
        tops.push_back(Polyline(top_points).closed());
        bottoms.push_back(Polyline(bottom_points).closed());
    }

    return LoftPanelsGuide(tops, bottoms);
}

} // namespace wood_loft_panels
