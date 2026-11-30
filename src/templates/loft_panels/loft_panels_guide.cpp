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

/// The unit directions of a polygon's edges.
static std::vector<Vector> edge_directions(const std::vector<Point>& polygon) {

    std::vector<Vector> directions;
    for (size_t k = 0; k < polygon.size(); k++)
        directions.push_back((polygon[(k + 1) % polygon.size()] - polygon[k]).normalized());

    return directions;
}

LoftPanelsGuide::LoftPanelsGuide(const std::vector<Polyline>& top, const std::vector<Polyline>& bottom, double merge_precision)
    : WoodSession("loft_panels_guide"), top(top), bottom(bottom), merge_precision(merge_precision) {

    // offsets: every top polygon's own bottom polygon, parallel to it, made from its neighbours where the file has none
    const std::vector<std::vector<Point>> matched = compute_matched();
    for (size_t i = 0; i < matched.size(); i++) {
        if (!matched[i].empty()) {
            offsets.push_back(Polyline(matched[i]).closed());
            continue;
        }
        const std::vector<Point> made = compute_missing(matched, i);
        offsets.push_back(Polyline(made).closed());
        completed.push_back(i);
    }

    // panels: every top polygon lofted onto its bottom polygon
    const LoftResult panels = compute_loft();
    loft = panels;

    // seams: every two walls that face each other along one line of the original surface, and where they overlap
    const std::vector<PanelSeam> facing = compute_seams();
    seams = facing;

    // surfaces: the original and the offset outlines, each in its group
    const std::shared_ptr<TreeNode> top_group = add_group("top_polylines");
    for (const Polyline& outline : top)
        add_polyline(outline, top_group);
    const std::shared_ptr<TreeNode> bottom_group = add_group("bottom_polylines");
    for (const Polyline& outline : offsets)
        add_polyline(outline, bottom_group);
}

std::vector<std::vector<Point>> LoftPanelsGuide::compute_matched() const {

    // a bottom polygon can be a top polygon's offset when their planes are parallel, every top edge has a parallel bottom
    // edge (a wall cuts two parallel planes in parallel lines) and every other bottom edge is a split corner, shorter than
    // twice the depth (not a neighbour's offset joined to it); the nearest such pairs taken first
    const std::vector<std::vector<Point>> tops = open_points(top);
    const std::vector<std::vector<Point>> bottoms = open_points(bottom);
    std::vector<std::tuple<double, size_t, size_t>> candidates;
    for (size_t i = 0; i < tops.size(); i++) {
        const Vector normal = compute_newell(tops[i]).normalized();
        const std::vector<Vector> top_edges = edge_directions(tops[i]);
        for (size_t b = 0; b < bottoms.size(); b++) {
            if (std::abs(normal.dot(compute_newell(bottoms[b]).normalized())) < PARALLEL_FACES)
                continue;
            const double depth = std::abs((Point::centroid(bottoms[b]) - Point::centroid(tops[i])).dot(normal));
            const std::vector<Vector> bottom_edges = edge_directions(bottoms[b]);
            size_t parallel = 0;
            for (const Vector& edge : top_edges) {
                bool found = false;
                for (const Vector& other : bottom_edges)
                    found = found || std::abs(edge.dot(other)) > PARALLEL_EDGES;
                parallel += found;
            }
            bool split_corners = true;
            for (size_t k = 0; k < bottom_edges.size(); k++) {
                bool found = false;
                for (const Vector& edge : top_edges)
                    found = found || std::abs(edge.dot(bottom_edges[k])) > PARALLEL_EDGES;
                split_corners = split_corners && (found || bottoms[b][k].distance(bottoms[b][(k + 1) % bottoms[b].size()]) < 2.0 * depth);
            }
            if (parallel == top_edges.size() && split_corners)
                candidates.push_back({Point::centroid(tops[i]).distance(Point::centroid(bottoms[b])), i, b});
        }
    }
    std::sort(candidates.begin(), candidates.end());

    std::vector<std::vector<Point>> matched(tops.size());
    std::vector<bool> bottom_used(bottoms.size(), false);
    for (const std::tuple<double, size_t, size_t>& candidate : candidates) {
        const size_t i = std::get<1>(candidate);
        const size_t b = std::get<2>(candidate);
        if (!matched[i].empty() || bottom_used[b])
            continue;
        matched[i] = bottoms[b];
        bottom_used[b] = true;
    }

    return matched;
}

std::vector<Point> LoftPanelsGuide::compute_missing(const std::vector<std::vector<Point>>& matched, size_t face) const {

    // the normal of a face pointing from its offset to it, and its depth, from a face that has its offset
    const std::vector<std::vector<Point>> tops = open_points(top);
    const auto upward = [&](size_t i) {
        const Vector normal = compute_newell(tops[i]).normalized();
        return normal.dot(Point::centroid(tops[i]) - Point::centroid(matched[i])) < 0.0 ? normal * -1.0 : normal;
    };

    // the neighbours across each edge, sharing both its corners
    const std::vector<Point>& polygon = tops[face];
    const size_t count = polygon.size();
    std::vector<std::optional<size_t>> across(count);
    for (size_t k = 0; k < count; k++)
        for (size_t j = 0; j < tops.size(); j++) {
            if (j == face || matched[j].empty())
                continue;
            size_t shared = 0;
            for (const Point& corner : tops[j])
                shared += corner.distance(polygon[k]) < 0.01 || corner.distance(polygon[(k + 1) % count]) < 0.01;
            if (shared >= 2)
                across[k] = j;
        }

    // its normal turned as its neighbours' and their mean depth
    Vector normal = compute_newell(polygon).normalized();
    Vector side(0.0, 0.0, 0.0);
    double depth = 0.0;
    size_t neighbours = 0;
    for (const std::optional<size_t>& j : across)
        if (j) {
            side = side + upward(*j);
            depth += std::abs((Point::centroid(matched[*j]) - Point::centroid(tops[*j])).dot(upward(*j)));
            neighbours++;
        }
    if (neighbours == 0)
        throw std::runtime_error(fmt::format("top polygon {} has no offset and no neighbour that has one", face));
    if (normal.dot(side) < 0.0)
        normal = normal * -1.0;
    depth /= static_cast<double>(neighbours);

    // the corners where the offset plane meets the mitre planes of the two edges at each corner
    const Plane offset_plane = Plane::from_point_normal(polygon[0] - normal * depth, normal);
    std::vector<Plane> mitres;
    for (size_t k = 0; k < count; k++) {
        const Vector edge = polygon[(k + 1) % count] - polygon[k];
        const Vector cut = across[k] ? (normal - upward(*across[k])).normalized() : normal.cross(edge).normalized();
        mitres.push_back(Plane::from_point_normal(polygon[k], cut));
    }
    std::vector<Point> corners;
    for (size_t k = 0; k < count; k++) {
        const std::optional<Point> corner = Intersection::plane_plane_plane(offset_plane, mitres[(k + count - 1) % count], mitres[k]);
        corners.push_back(corner ? *corner : polygon[k] - normal * depth);
    }

    return corners;
}

LoftResult LoftPanelsGuide::compute_loft() const {
    return Mesh::loft_panels(open_points(top), open_points(offsets), merge_precision);
}

std::vector<PanelSeam> LoftPanelsGuide::compute_seams() const {

    // every quad wall's top edge
    struct TopEdge {
        size_t panel;
        size_t wall;
        Point start;
        Point end;
    };
    std::vector<TopEdge> edges;
    for (size_t p = 0; p < loft.panels.size(); p++) {
        const LoftPanel& panel = loft.panels[p];
        for (size_t w = 0; w < panel.wall_faces.size(); w++) {
            const LoftWallFace& wall = panel.wall_faces[w];
            if (wall.is_quad)
                edges.push_back({p, w, *panel.mesh.vertex_point(panel.orig_top_to_local.at(wall.top_v0)), *panel.mesh.vertex_point(panel.orig_top_to_local.at(wall.top_v1))});
        }
    }

    // two edges of two panels on one line, overlapping by half the shorter: the seam is the overlap on the first
    std::vector<PanelSeam> found;
    for (size_t i = 0; i < edges.size(); i++)
        for (size_t j = i + 1; j < edges.size(); j++) {
            if (edges[i].panel == edges[j].panel)
                continue;
            const Vector along = edges[i].end - edges[i].start;
            const double length = along.magnitude();
            const Vector unit = along.normalized();
            if (std::abs(unit.dot((edges[j].end - edges[j].start).normalized())) < PARALLEL_EDGES)
                continue;
            const Line line = Line::from_points(edges[i].start, edges[i].end);
            if (line.closest_point(edges[j].start, false).second.distance(edges[j].start) > SEAM_TOLERANCE ||
                line.closest_point(edges[j].end, false).second.distance(edges[j].end) > SEAM_TOLERANCE)
                continue;
            const double t0 = (edges[j].start - edges[i].start).dot(unit);
            const double t1 = (edges[j].end - edges[i].start).dot(unit);
            const double from = std::max(0.0, std::min(t0, t1));
            const double to = std::min(length, std::max(t0, t1));
            if (to - from < 0.5 * std::min(length, edges[j].start.distance(edges[j].end)))
                continue;
            found.push_back({{edges[i].panel, edges[i].wall, edges[j].panel, edges[j].wall}, Line::from_points(edges[i].start + unit * from, edges[i].start + unit * to)});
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
