#include "pch.h"
#include "loft_panels_guide.h"
#include "wood_element_geometry.h"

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

    // strays: panels the loft paired with another face's offset because their own is missing
    const std::vector<size_t> lost = compute_strays();
    strays = lost;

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

std::vector<size_t> LoftPanelsGuide::compute_strays() const {

    // a panel's offset face lies under its own face: the offset's centre, dropped into the face's plane, falls inside it
    std::vector<size_t> found;
    for (size_t i = 0; i < loft.panels.size(); i++) {
        const LoftPanel& panel = loft.panels[i];
        std::vector<Point> top_points;
        std::vector<Point> bottom_points;
        for (const size_t key : panel.top_vertices)
            top_points.push_back(*panel.mesh.vertex_point(key));
        for (const size_t key : panel.bot_vertices)
            bottom_points.push_back(*panel.mesh.vertex_point(key));
        if (top_points.size() < 3 || bottom_points.size() < 3)
            continue;
        const Point origin = Point::centroid(top_points);
        const Vector normal = compute_newell(top_points);
        const Vector x = (top_points[0] - origin).normalized();
        const Vector y = normal.cross(x).normalized();
        const Vector below = Point::centroid(bottom_points) - origin;
        const double px = below.dot(x);
        const double py = below.dot(y);
        bool inside = false;
        for (size_t k = 0, j = top_points.size() - 1; k < top_points.size(); j = k++) {
            const double xk = (top_points[k] - origin).dot(x), yk = (top_points[k] - origin).dot(y);
            const double xj = (top_points[j] - origin).dot(x), yj = (top_points[j] - origin).dot(y);
            if ((yk > py) != (yj > py) && px < (xj - xk) * (py - yk) / (yj - yk) + xk)
                inside = !inside;
        }
        if (!inside)
            found.push_back(i);
    }

    return found;
}

LoftPanelsGuide LoftPanelsGuide::from_dataset(const std::string& name) {

    const std::filesystem::path path = config::session_data_dir() / "templates" / "loft_panels" / (name + ".json");
    const nlohmann::json data = nlohmann::json::parse(std::ifstream(path));
    std::array<std::vector<Polyline>, 2> sides;
    for (int side = 0; side < 2; side++)
        for (const nlohmann::json& polygon : data[side == 0 ? "top" : "bottom"]) {
            std::vector<Point> points;
            for (const nlohmann::json& point : polygon)
                points.push_back(Point(point[0].get<double>(), point[1].get<double>(), point[2].get<double>()));
            sides[side].push_back(Polyline(points).closed());
        }

    return LoftPanelsGuide(sides[0], sides[1]);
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
