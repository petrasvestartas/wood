#include "pch.h"
#include "tiling.h"
#include "wood_element_geometry.h"
#include "closest.h"
#include "boolean_polyline.h"

namespace wood_tiling {

using Flat = std::array<double, 2>;

// ═══════════════════════════════════════════════════════════════════════════
// Tiles in their planes
// ═══════════════════════════════════════════════════════════════════════════

/// The corners of a tile, counter-clockwise about its normal.
static std::array<Point, 4> corners(const Tile& tile) {

    const Vector along = tile.x * (0.5 * tile.length);
    const Vector across = tile.y * (0.5 * tile.width);

    return {tile.origin - along - across, tile.origin + along - across, tile.origin + along + across, tile.origin - along + across};
}

/// A point in a tile's plane, by its coordinates along the tile's axes from its origin.
static Flat in_plane(const Tile& tile, const Point& point) {

    const Vector offset = point - tile.origin;

    return {offset.dot(tile.x), offset.dot(tile.y)};
}

/// How far apart two tiles are, measured in the plane of the first: positive a gap, negative an overlap, along the axis that
/// separates them most (separating axes of two convex polygons), and that axis, from the first toward the second.
static std::pair<double, Flat> separation(const Tile& a, const Tile& b) {

    std::array<Flat, 4> first;
    std::array<Flat, 4> second;
    const std::array<Point, 4> corners_a = corners(a);
    const std::array<Point, 4> corners_b = corners(b);
    for (size_t k = 0; k < 4; k++) {
        first[k] = in_plane(a, corners_a[k]);
        second[k] = in_plane(a, corners_b[k]);
    }

    double best = -std::numeric_limits<double>::infinity();
    Flat axis = {1.0, 0.0};
    for (int side = 0; side < 2; side++) {
        const std::array<Flat, 4>& edges = side == 0 ? first : second;
        for (size_t k = 0; k < 4; k++) {
            const Flat& start = edges[k];
            const Flat& end = edges[(k + 1) % 4];
            const double length = std::hypot(end[0] - start[0], end[1] - start[1]);
            const Flat normal = {(end[1] - start[1]) / length, -(end[0] - start[0]) / length};
            double low_a = std::numeric_limits<double>::infinity();
            double high_a = -low_a;
            double low_b = low_a;
            double high_b = -low_a;
            for (size_t m = 0; m < 4; m++) {
                const double on_a = first[m][0] * normal[0] + first[m][1] * normal[1];
                const double on_b = second[m][0] * normal[0] + second[m][1] * normal[1];
                low_a = std::min(low_a, on_a);
                high_a = std::max(high_a, on_a);
                low_b = std::min(low_b, on_b);
                high_b = std::max(high_b, on_b);
            }
            if (low_b - high_a > best) {
                best = low_b - high_a;
                axis = normal;
            }
            if (low_a - high_b > best) {
                best = low_a - high_b;
                axis = {-normal[0], -normal[1]};
            }
        }
    }

    return {best, axis};
}

/// A polygon of the plane as a closed polyline at z 0.
static Polyline ring(const std::vector<Flat>& polygon) {

    std::vector<Point> points;
    for (const Flat& point : polygon)
        points.push_back(Point(point[0], point[1], 0.0));

    return Polyline(points).closed();
}

/// The largest region of a boolean, as a polygon of the plane, empty when none.
static std::vector<Flat> largest(const std::vector<Polyline>& regions) {

    std::vector<Flat> best;
    double best_area = 0.0;
    for (const Polyline& region : regions) {
        std::vector<Point> points = region.get_points();
        if (points.size() > 1 && points.front().distance(points.back()) < 1e-9)
            points.pop_back();
        double area = 0.0;
        for (size_t k = 0; k < points.size(); k++)
            area += points[k][0] * points[(k + 1) % points.size()][1] - points[(k + 1) % points.size()][0] * points[k][1];
        if (std::abs(area) > best_area) {
            best_area = std::abs(area);
            best.clear();
            for (const Point& point : points)
                best.push_back({point[0], point[1]});
        }
    }

    return best;
}

/// About how wide a polygon of the plane is: twice its area over its perimeter, the width of a long strip.
static double narrowness(const std::vector<Flat>& polygon) {

    double area = 0.0;
    double perimeter = 0.0;
    for (size_t k = 0; k < polygon.size(); k++) {
        const Flat& a = polygon[k];
        const Flat& b = polygon[(k + 1) % polygon.size()];
        area += a[0] * b[1] - b[0] * a[1];
        perimeter += std::hypot(b[0] - a[0], b[1] - a[1]);
    }

    return perimeter > 0.0 ? std::abs(area) / perimeter : 0.0;
}

// ═══════════════════════════════════════════════════════════════════════════
// TilingGuide
// ═══════════════════════════════════════════════════════════════════════════

TilingGuide TilingGuide::oculus_vault() {

    TilingGuide guide;
    const std::filesystem::path folder = config::session_data_dir() / "templates";
    const nlohmann::json tiling = nlohmann::json::parse(std::ifstream(folder / "tiling_vault_du.json"));
    for (const nlohmann::json& point : tiling["vertices"])
        guide.quad_points.push_back(Point(point[0].get<double>(), point[1].get<double>(), point[2].get<double>()));
    for (const nlohmann::json& face : tiling["faces"])
        guide.quad_faces.push_back({face[0].get<size_t>(), face[1].get<size_t>(), face[2].get<size_t>(), face[3].get<size_t>()});
    for (const nlohmann::json& pair : tiling["pairs"])
        guide.pairs.push_back({pair[0].get<size_t>(), pair[1].get<size_t>()});

    // the surface scaled about the origin to the span the quads were made on
    guide.surface = Mesh::file_json_load((folder / "tiling_vault_surface.json").string());
    double low = std::numeric_limits<double>::infinity();
    double high = -low;
    for (const size_t vertex : guide.surface.vertices()) {
        low = std::min(low, (*guide.surface.vertex_point(vertex))[0]);
        high = std::max(high, (*guide.surface.vertex_point(vertex))[0]);
    }
    guide.surface.transform(Xform::scale_uniform(Point(0.0, 0.0, 0.0), tiling["span"].get<double>() / (high - low)));

    return guide;
}

// ═══════════════════════════════════════════════════════════════════════════
// TilingVault
// ═══════════════════════════════════════════════════════════════════════════

TilingVault::TilingVault(const TilingGuide& guide, const std::string& name)
    : WoodSession(name), guide(guide), up(compute_up(guide.surface)) {

    // surface: the vault form found with compas_tna, without thickness
    add_mesh(guide.surface, add_group("surface"));

    // quadrangulation: step 1, near-square quads of half a tile and a joint over the vault
    add_quadrangulation();

    // matching: step 2, the quads paired, one pair per tile, in herringbone
    add_matching();

    // tiles: step 3, a rigid tile on every pair, at the middle of its quads' centres, along them, on the plane fitting their
    // corners; a half tile on every quad left single
    const std::vector<Tile> placed = compute_tiles();
    add_placed(placed);

    // neighbours: every two tiles on quads side by side
    const std::vector<size_t> quad_tiles = compute_quad_tiles();
    const std::vector<std::array<size_t, 2>> neighbours = compute_neighbours(quad_tiles);

    // relaxed: every tile slid on the vault and turned a little, toward a joint to every neighbour
    const std::vector<Tile> relaxed = compute_relaxed(placed, neighbours);

    // outlines: every tile cut on the open edge, and a joint off a neighbour it still overlaps
    const std::vector<std::vector<Flat>> outlines = compute_outlines(relaxed, neighbours);

    // tiles: each flat, its thickness up from the vault
    add_tiles(relaxed, outlines);
}

const TilingMetrics& TilingVault::metrics() const {
    return _metrics;
}

double TilingVault::compute_up(const Mesh& surface) {

    double rise = 0.0;
    for (const size_t face : surface.faces())
        rise += surface.face_normal(face)->dot(Vector(0.0, 0.0, 1.0));

    return rise < 0.0 ? -1.0 : 1.0;
}

std::pair<Point, Vector> TilingVault::on_surface(const Point& point) const {

    const std::tuple<Point, size_t, double> closest = Closest::mesh_point_aabb(guide.surface, point);
    const Vector normal = guide.surface.face_normal(std::get<1>(closest))->normalized() * up;

    return {std::get<0>(closest), normal};
}

Point TilingVault::quad_centre(size_t q) const {

    const std::array<size_t, 4>& face = guide.quad_faces[q];

    return Point::centroid({guide.quad_points[face[0]], guide.quad_points[face[1]], guide.quad_points[face[2]], guide.quad_points[face[3]]});
}

void TilingVault::add_quadrangulation() {

    std::vector<std::vector<size_t>> faces;
    for (const std::array<size_t, 4>& face : guide.quad_faces)
        faces.push_back({face[0], face[1], face[2], face[3]});
    add_mesh(Mesh::from_vertices_and_faces(guide.quad_points, faces), add_group("quadrangulation"));
}

void TilingVault::add_matching() {

    const std::shared_ptr<TreeNode> group = add_group("matching");
    for (const std::array<size_t, 2>& pair : guide.pairs)
        add_line(Line::from_points(quad_centre(pair[0]), quad_centre(pair[1])), group);
}

void TilingVault::add_placed(const std::vector<Tile>& placed) {

    const std::shared_ptr<TreeNode> group = add_group("placed");
    for (const Tile& tile : placed) {
        const std::array<Point, 4> outline = corners(tile);
        add_polyline(Polyline({outline[0], outline[1], outline[2], outline[3]}).closed(), group);
    }
}

std::vector<Tile> TilingVault::compute_tiles() const {

    std::vector<Tile> tiles;
    std::vector<bool> paired(guide.quad_faces.size(), false);
    for (const std::array<size_t, 2>& pair : guide.pairs) {
        Vector normal(0.0, 0.0, 0.0);
        for (const size_t q : pair) {
            std::vector<Point> quad;
            for (const size_t corner : guide.quad_faces[q])
                quad.push_back(guide.quad_points[corner]);
            normal = normal + compute_newell(quad).normalized();
        }
        const Point first = quad_centre(pair[0]);
        const Point second = quad_centre(pair[1]);
        const std::pair<Point, Vector> under = on_surface(Point::mid_point(first, second));
        normal = normal.dot(under.second) < 0.0 ? -normal.normalized() : normal.normalized();
        Vector x = second - first;
        x = (x - normal * x.dot(normal)).normalized();
        tiles.push_back({under.first, x, normal.cross(x), normal, guide.tile_length, guide.tile_width});
        paired[pair[0]] = true;
        paired[pair[1]] = true;
    }
    for (size_t q = 0; q < guide.quad_faces.size(); q++) {
        if (paired[q])
            continue;
        const std::array<size_t, 4>& face = guide.quad_faces[q];
        const std::pair<Point, Vector> under = on_surface(quad_centre(q));
        Vector normal = compute_newell({guide.quad_points[face[0]], guide.quad_points[face[1]], guide.quad_points[face[2]], guide.quad_points[face[3]]}).normalized();
        normal = normal.dot(under.second) < 0.0 ? -normal : normal;
        Vector x = guide.quad_points[face[1]] - guide.quad_points[face[0]];
        x = (x - normal * x.dot(normal)).normalized();
        tiles.push_back({under.first, x, normal.cross(x), normal, guide.tile_width, guide.tile_width});
    }

    return tiles;
}

std::vector<size_t> TilingVault::compute_quad_tiles() const {

    std::vector<size_t> quad_tiles(guide.quad_faces.size(), 0);
    std::vector<bool> paired(guide.quad_faces.size(), false);
    for (size_t t = 0; t < guide.pairs.size(); t++) {
        quad_tiles[guide.pairs[t][0]] = t;
        quad_tiles[guide.pairs[t][1]] = t;
        paired[guide.pairs[t][0]] = true;
        paired[guide.pairs[t][1]] = true;
    }
    size_t next = guide.pairs.size();
    for (size_t q = 0; q < guide.quad_faces.size(); q++)
        if (!paired[q])
            quad_tiles[q] = next++;

    return quad_tiles;
}

std::vector<std::array<size_t, 2>> TilingVault::compute_neighbours(const std::vector<size_t>& quad_tiles) const {

    std::map<std::pair<size_t, size_t>, size_t> edge_quads;
    for (size_t q = 0; q < guide.quad_faces.size(); q++)
        for (size_t k = 0; k < 4; k++)
            edge_quads[{guide.quad_faces[q][k], guide.quad_faces[q][(k + 1) % 4]}] = q;
    std::set<std::array<size_t, 2>> neighbours;
    for (const std::pair<const std::pair<size_t, size_t>, size_t>& edge : edge_quads) {
        const std::map<std::pair<size_t, size_t>, size_t>::const_iterator twin = edge_quads.find({edge.first.second, edge.first.first});
        if (twin == edge_quads.end())
            continue;
        const size_t a = quad_tiles[edge.second];
        const size_t b = quad_tiles[twin->second];
        if (a != b)
            neighbours.insert({std::min(a, b), std::max(a, b)});
    }

    return std::vector<std::array<size_t, 2>>(neighbours.begin(), neighbours.end());
}

std::vector<Tile> TilingVault::compute_relaxed(const std::vector<Tile>& placed, const std::vector<std::array<size_t, 2>>& neighbours) const {

    std::vector<Tile> tiles = placed;
    const double max_turn = guide.max_turn_degrees * Tolerance::PI / 180.0;
    std::vector<double> turned(tiles.size(), 0.0);
    for (int step = 0; step < guide.relaxation; step++) {

        // every neighbour pair pushed apart or pulled together along the axis between them, half each, and turned about the
        // point where they meet
        std::vector<Vector> moves(tiles.size(), Vector(0.0, 0.0, 0.0));
        std::vector<double> turns(tiles.size(), 0.0);
        std::vector<double> counts(tiles.size(), 0.0);
        for (const std::array<size_t, 2>& pair : neighbours) {
            const Tile& a = tiles[pair[0]];
            const Tile& b = tiles[pair[1]];
            const std::pair<double, Flat> apart = separation(a, b);
            const double push = guide.joint - apart.first;
            const Flat shift = {apart.second[0] * push, apart.second[1] * push};
            moves[pair[0]] = moves[pair[0]] - (a.x * shift[0] + a.y * shift[1]);
            moves[pair[1]] = moves[pair[1]] + (a.x * shift[0] + a.y * shift[1]);
            counts[pair[0]] += 1.0;
            counts[pair[1]] += 1.0;
            const std::array<Point, 4> corners_a = corners(a);
            const std::array<Point, 4> corners_b = corners(b);
            Flat deepest_a = in_plane(a, corners_a[0]);
            Flat deepest_b = in_plane(a, corners_b[0]);
            for (size_t k = 1; k < 4; k++) {
                const Flat corner_a = in_plane(a, corners_a[k]);
                const Flat corner_b = in_plane(a, corners_b[k]);
                if (corner_a[0] * apart.second[0] + corner_a[1] * apart.second[1] > deepest_a[0] * apart.second[0] + deepest_a[1] * apart.second[1])
                    deepest_a = corner_a;
                if (corner_b[0] * apart.second[0] + corner_b[1] * apart.second[1] < deepest_b[0] * apart.second[0] + deepest_b[1] * apart.second[1])
                    deepest_b = corner_b;
            }
            const Flat contact = {0.5 * (deepest_a[0] + deepest_b[0]), 0.5 * (deepest_a[1] + deepest_b[1])};
            const Flat from_b = {contact[0] - (b.origin - a.origin).dot(a.x), contact[1] - (b.origin - a.origin).dot(a.y)};
            const double inertia_a = (a.length * a.length + a.width * a.width) / 12.0;
            const double inertia_b = (b.length * b.length + b.width * b.width) / 12.0;
            turns[pair[0]] += (contact[0] * -shift[1] - contact[1] * -shift[0]) / inertia_a;
            turns[pair[1]] += (from_b[0] * shift[1] - from_b[1] * shift[0]) / inertia_b;
        }

        // every tile moved by half its mean push and turned within max_turn, back on the vault, or on its tangent plane past
        // the open edge so the tiles there slide off rather than press the rest together, its axes in its plane
        for (size_t t = 0; t < tiles.size(); t++) {
            if (counts[t] == 0.0)
                continue;
            Tile& tile = tiles[t];
            const double turn = std::clamp(turned[t] + 0.5 * turns[t] / counts[t], -max_turn, max_turn) - turned[t];
            turned[t] += turn;
            const Vector x = tile.x * std::cos(turn) + tile.y * std::sin(turn);
            const Point moved = tile.origin + moves[t] * (0.5 / counts[t]);
            const std::pair<Point, Vector> under = on_surface(moved);
            const Vector offset = moved - under.first;
            const Vector past = offset - under.second * offset.dot(under.second);
            tile.origin = past.magnitude() > 1.0 ? under.first + past : under.first;
            tile.normal = under.second;
            tile.x = (x - under.second * x.dot(under.second)).normalized();
            tile.y = under.second.cross(tile.x);
        }
    }

    return tiles;
}

std::vector<std::vector<Flat>> TilingVault::compute_outlines(const std::vector<Tile>& relaxed, const std::vector<std::array<size_t, 2>>& neighbours) {

    // every tile its rectangle
    std::vector<std::vector<Flat>> outlines;
    for (const Tile& tile : relaxed)
        outlines.push_back({{-0.5 * tile.length, -0.5 * tile.width}, {0.5 * tile.length, -0.5 * tile.width}, {0.5 * tile.length, 0.5 * tile.width}, {-0.5 * tile.length, 0.5 * tile.width}});

    // the open edge: a tile with a corner off the vault kept where the vault's faces around it, laid into its plane, are
    for (size_t t = 0; t < relaxed.size(); t++) {
        const Tile& tile = relaxed[t];
        bool off = false;
        for (const Point& corner : corners(tile)) {
            const std::pair<Point, Vector> under = on_surface(corner);
            const Vector offset = corner - under.first;
            off = off || (offset - under.second * offset.dot(under.second)).magnitude() > 1.0;
        }
        if (!off)
            continue;
        std::vector<Polyline> vault;
        for (const size_t face : guide.surface.faces()) {
            if (guide.surface.face_centroid(face)->distance(tile.origin) > tile.length)
                continue;
            std::vector<Flat> polygon;
            for (const Point& point : *guide.surface.face_points(face))
                polygon.push_back(in_plane(tile, point));
            vault.push_back(ring(polygon));
        }
        outlines[t] = largest(BooleanPolyline::compute_regions({ring(outlines[t])}, vault, 0));
        _metrics.edge_cuts++;
    }

    // the joints, and a joint cut off the higher of two tiles that still overlap, a half tile before a whole one
    std::vector<double> joints;
    for (const std::array<size_t, 2>& pair : neighbours) {
        const std::pair<double, Flat> apart = separation(relaxed[pair[0]], relaxed[pair[1]]);
        joints.push_back(apart.first);
        if (apart.first >= -1.0 || outlines[pair[1]].empty() || outlines[pair[0]].empty())
            continue;
        _metrics.deepest_overlap = std::max(_metrics.deepest_overlap, -apart.first);
        const Tile& keep = relaxed[pair[0]];
        const Tile& cut = relaxed[pair[1]];
        Tile grown = keep;
        grown.length += 2.0 * guide.joint;
        grown.width += 2.0 * guide.joint;
        std::vector<Flat> clear;
        for (const Point& corner : corners(grown))
            clear.push_back(in_plane(cut, corner));
        outlines[pair[1]] = largest(BooleanPolyline::compute_regions({ring(outlines[pair[1]])}, {ring(clear)}, 2));
        _metrics.seam_cuts++;
    }
    std::sort(joints.begin(), joints.end());
    _metrics.median_joint = joints.empty() ? 0.0 : joints[joints.size() / 2];
    _metrics.joint_95 = joints.empty() ? 0.0 : joints[joints.size() * 95 / 100];
    for (const double joint : joints)
        _metrics.wide_joints += joint > 2.0 * guide.joint;

    // pieces too narrow to cut left out
    for (std::vector<Flat>& outline : outlines)
        if (!outline.empty() && narrowness(outline) < guide.min_piece_width) {
            outline.clear();
            _metrics.left_out++;
        }

    return outlines;
}

void TilingVault::add_tiles(const std::vector<Tile>& relaxed, const std::vector<std::vector<Flat>>& outlines) {

    const std::shared_ptr<TreeNode> group = add_group("tiles");
    for (size_t t = 0; t < relaxed.size(); t++) {
        const std::vector<Flat>& outline = outlines[t];
        if (outline.empty())
            continue;
        const Tile& tile = relaxed[t];
        const bool half = t >= guide.pairs.size();
        const bool whole = outline.size() == 4 && std::abs(narrowness(outline) - tile.length * tile.width / (tile.length + tile.width)) < 1e-6;
        std::string name = fmt::format("{}_{}", half ? "half_tile" : "tile", t);
        if (!whole)
            name = fmt::format("cut_tile_{}", t);
        _metrics.tiles += whole && !half;
        _metrics.half_tiles += whole && half;

        // the outline on the tile's plane, raised where the vault bulges above it so the tile rests on it
        std::vector<Point> bottom;
        double lift = 0.0;
        for (const Flat& point : outline) {
            bottom.push_back(tile.origin + tile.x * point[0] + tile.y * point[1]);
            lift = std::max(lift, (on_surface(bottom.back()).first - bottom.back()).dot(tile.normal));
        }
        const size_t count = bottom.size();
        std::vector<Point> points;
        for (const Point& point : bottom)
            points.push_back(point + tile.normal * lift);
        for (const Point& point : bottom)
            points.push_back(point + tile.normal * (lift + guide.thickness));
        std::vector<std::vector<size_t>> faces;
        std::vector<size_t> under;
        std::vector<size_t> over;
        for (size_t k = 0; k < count; k++) {
            under.push_back(count - 1 - k);
            over.push_back(count + k);
            faces.push_back({k, (k + 1) % count, count + (k + 1) % count, count + k});
        }
        faces.push_back(under);
        faces.push_back(over);
        add(std::make_shared<NodeBlockElement>(Mesh::from_vertices_and_faces(points, faces), name), group);
    }
}

} // namespace wood_tiling
