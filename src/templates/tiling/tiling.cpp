#include "pch.h"
#include "tiling.h"
#include "wood_element_geometry.h"
#include "closest.h"
#include "intersection.h"

namespace wood_tiling {

// ═══════════════════════════════════════════════════════════════════════════
// Plane polygons
// ═══════════════════════════════════════════════════════════════════════════

using Flat = std::array<double, 2>;

/// Twice the signed area of a polygon of the plane, positive counter-clockwise.
static double twice_area(const std::vector<Flat>& polygon) {

    double area = 0.0;
    for (size_t k = 0; k < polygon.size(); k++) {
        const Flat& a = polygon[k];
        const Flat& b = polygon[(k + 1) % polygon.size()];
        area += a[0] * b[1] - b[0] * a[1];
    }

    return area;
}

/// Whether a point of the plane lies inside a polygon.
static bool inside(const std::vector<Flat>& polygon, const Flat& point) {

    bool in = false;
    for (size_t k = 0, j = polygon.size() - 1; k < polygon.size(); j = k++) {
        const Flat& a = polygon[k];
        const Flat& b = polygon[j];
        if ((a[1] > point[1]) != (b[1] > point[1]) && point[0] < (b[0] - a[0]) * (point[1] - a[1]) / (b[1] - a[1]) + a[0])
            in = !in;
    }

    return in;
}

/// The part of a polygon inside a convex counter-clockwise one, without repeated points.
static std::vector<Flat> clip(const std::vector<Flat>& polygon, const std::vector<Flat>& convex) {

    std::vector<Flat> result = polygon;
    for (size_t k = 0; k < convex.size() && !result.empty(); k++) {
        const Flat& a = convex[k];
        const Flat& b = convex[(k + 1) % convex.size()];
        const auto side = [&](const Flat& q) { return (b[0] - a[0]) * (q[1] - a[1]) - (b[1] - a[1]) * (q[0] - a[0]); };
        std::vector<Flat> kept;
        for (size_t j = 0; j < result.size(); j++) {
            const Flat& p = result[j];
            const Flat& q = result[(j + 1) % result.size()];
            const double sp = side(p);
            const double sq = side(q);
            if (sp >= 0.0)
                kept.push_back(p);
            if ((sp >= 0.0) != (sq >= 0.0)) {
                const double t = sp / (sp - sq);
                kept.push_back({p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t});
            }
        }
        result = kept;
    }
    std::vector<Flat> distinct;
    for (size_t j = 0; j < result.size(); j++)
        if (std::hypot(result[j][0] - result[(j + 1) % result.size()][0], result[j][1] - result[(j + 1) % result.size()][1]) > 1e-6)
            distinct.push_back(result[j]);

    return distinct;
}

/// A polygon of the plane with points on every side at most step apart, so it bends with the vault once mapped.
static std::vector<Flat> densified(const std::vector<Flat>& polygon, double step) {

    std::vector<Flat> points;
    for (size_t k = 0; k < polygon.size(); k++) {
        const Flat& a = polygon[k];
        const Flat& b = polygon[(k + 1) % polygon.size()];
        const int count = std::max(1, static_cast<int>(std::ceil(std::hypot(b[0] - a[0], b[1] - a[1]) / step)));
        for (int j = 0; j < count; j++)
            points.push_back({a[0] + (b[0] - a[0]) * j / count, a[1] + (b[1] - a[1]) * j / count});
    }

    return points;
}

// ═══════════════════════════════════════════════════════════════════════════
// TilingGuide
// ═══════════════════════════════════════════════════════════════════════════

TilingGuide TilingGuide::oculus_vault(double span) {

    TilingGuide guide;
    const std::filesystem::path folder = config::session_data_dir() / "templates";
    const nlohmann::json network = nlohmann::json::parse(std::ifstream(folder / "tiling_vault_thrust_network.json"));
    for (const nlohmann::json& node : network["vertices"])
        guide.network.push_back(Point(node[0].get<double>(), node[1].get<double>(), node[2].get<double>()));
    guide.radials = network["radials"].get<int>();
    guide.rings = network["rings"].get<int>();
    guide.per_side = network["per_side"].get<int>();
    guide.drop_down = network["supports"].back().get<int>() % guide.radials;
    guide.surface = Mesh::file_json_load((folder / "tiling_vault_surface.json").string());

    // the network and its surface scaled about the origin to span, a form found in compression stays one scaled
    double low = guide.network[0][0];
    double high = guide.network[0][0];
    for (const Point& node : guide.network) {
        low = std::min(low, node[0]);
        high = std::max(high, node[0]);
    }
    const Xform scale = Xform::scale_uniform(Point(0.0, 0.0, 0.0), span / (high - low));
    for (Point& node : guide.network)
        node.transform(scale);
    guide.surface.transform(scale);

    return guide;
}

// ═══════════════════════════════════════════════════════════════════════════
// PatchMap
// ═══════════════════════════════════════════════════════════════════════════

PatchMap::PatchMap(const std::vector<std::vector<Point>>& grid)
    : grid(grid) {

    const size_t columns = grid.size();
    const size_t rows = grid[0].size();

    // the plane's first guess: the grid's triangles unrolled column by column, each node at its lengths from two placed ones
    flat.assign(columns, std::vector<Flat>(rows, {0.0, 0.0}));
    const auto unrolled = [&](size_t a0, size_t m0, size_t a1, size_t m1, size_t a, size_t m, double side) {
        const Flat& p = flat[a0][m0];
        const Flat& q = flat[a1][m1];
        const double base = std::max(1e-9, std::hypot(q[0] - p[0], q[1] - p[1]));
        const double r0 = grid[a][m].distance(grid[a0][m0]);
        const double r1 = grid[a][m].distance(grid[a1][m1]);
        const double along = (base * base + r0 * r0 - r1 * r1) / (2.0 * base);
        const double off = side * std::sqrt(std::max(0.0, r0 * r0 - along * along));
        const Flat e = {(q[0] - p[0]) / base, (q[1] - p[1]) / base};
        flat[a][m] = {p[0] + e[0] * along - e[1] * off, p[1] + e[1] * along + e[0] * off};
    };
    const size_t middle = columns / 2 - 1;
    flat[middle + 1][0] = {grid[middle + 1][0].distance(grid[middle][0]), 0.0};
    flat[middle][0] = {0.0, 0.0};
    for (size_t m = 1; m < rows; m++) {
        unrolled(middle, m - 1, middle + 1, m - 1, middle, m, 1.0);
        unrolled(middle, m, middle + 1, m - 1, middle + 1, m, 1.0);
    }
    for (size_t a = middle + 2; a < columns; a++) {
        unrolled(a - 1, 0, a - 1, 1, a, 0, -1.0);
        for (size_t m = 1; m < rows; m++)
            unrolled(a - 1, m, a, m - 1, a, m, 1.0);
    }
    for (size_t a = middle; a-- > 0;) {
        unrolled(a + 1, 0, a + 1, 1, a, 0, 1.0);
        for (size_t m = 1; m < rows; m++)
            unrolled(a + 1, m, a, m - 1, a, m, -1.0);
    }

    // flattened: the grid's edges and diagonals relaxed to their lengths on the vault, and no triangle of a cell let shrink
    // below half its area on the vault, so no cell turns over
    std::vector<std::array<size_t, 4>> springs;
    std::vector<double> lengths;
    for (size_t a = 0; a < columns; a++)
        for (size_t m = 0; m < rows; m++)
            for (const std::array<int, 2>& step : std::vector<std::array<int, 2>>{{1, 0}, {0, 1}, {1, 1}, {1, -1}}) {
                const int b = static_cast<int>(a) + step[0];
                const int n = static_cast<int>(m) + step[1];
                if (b >= static_cast<int>(columns) || n < 0 || n >= static_cast<int>(rows))
                    continue;
                springs.push_back({a, m, static_cast<size_t>(b), static_cast<size_t>(n)});
                lengths.push_back(grid[a][m].distance(grid[b][n]));
            }
    std::vector<std::array<std::array<size_t, 2>, 3>> triangles;
    std::vector<double> areas;
    for (size_t a = 0; a + 1 < columns; a++)
        for (size_t m = 0; m + 1 < rows; m++) {
            const std::array<std::array<size_t, 2>, 4> corners = {{{a, m}, {a + 1, m}, {a + 1, m + 1}, {a, m + 1}}};
            for (size_t j = 0; j < 4; j++) {
                const std::array<std::array<size_t, 2>, 3> triangle = {corners[j], corners[(j + 1) % 4], corners[(j + 2) % 4]};
                const Vector e1 = grid[triangle[1][0]][triangle[1][1]] - grid[triangle[0][0]][triangle[0][1]];
                const Vector e2 = grid[triangle[2][0]][triangle[2][1]] - grid[triangle[0][0]][triangle[0][1]];
                triangles.push_back(triangle);
                areas.push_back(e1.cross(e2).magnitude());
            }
        }
    for (int iteration = 0; iteration < 3000; iteration++) {
        std::vector<std::vector<Flat>> move(columns, std::vector<Flat>(rows, {0.0, 0.0}));
        std::vector<std::vector<int>> count(columns, std::vector<int>(rows, 0));
        for (size_t k = 0; k < springs.size(); k++) {
            const std::array<size_t, 4>& spring = springs[k];
            Flat& p = flat[spring[0]][spring[1]];
            Flat& q = flat[spring[2]][spring[3]];
            const double dx = q[0] - p[0];
            const double dy = q[1] - p[1];
            const double d = std::max(1e-9, std::hypot(dx, dy));
            const double pull = 0.5 * (d - lengths[k]) / d;
            move[spring[0]][spring[1]][0] += dx * pull;
            move[spring[0]][spring[1]][1] += dy * pull;
            move[spring[2]][spring[3]][0] -= dx * pull;
            move[spring[2]][spring[3]][1] -= dy * pull;
            count[spring[0]][spring[1]]++;
            count[spring[2]][spring[3]]++;
        }
        for (size_t k = 0; k < triangles.size(); k++) {
            const std::array<std::array<size_t, 2>, 3>& triangle = triangles[k];
            const Flat& p0 = flat[triangle[0][0]][triangle[0][1]];
            const Flat& p1 = flat[triangle[1][0]][triangle[1][1]];
            const Flat& p2 = flat[triangle[2][0]][triangle[2][1]];
            const double shortfall = 0.5 * areas[k] - twice_area({p0, p1, p2});
            if (shortfall <= 0.0)
                continue;
            const std::array<Flat, 3> gradient = {{{p1[1] - p2[1], p2[0] - p1[0]}, {p2[1] - p0[1], p0[0] - p2[0]}, {p0[1] - p1[1], p1[0] - p0[0]}}};
            double norm = 1e-9;
            for (const Flat& g : gradient)
                norm += g[0] * g[0] + g[1] * g[1];
            for (size_t j = 0; j < 3; j++) {
                move[triangle[j][0]][triangle[j][1]][0] += gradient[j][0] * shortfall / norm;
                move[triangle[j][0]][triangle[j][1]][1] += gradient[j][1] * shortfall / norm;
                count[triangle[j][0]][triangle[j][1]]++;
            }
        }
        for (size_t a = 0; a < columns; a++)
            for (size_t m = 0; m < rows; m++) {
                flat[a][m][0] += move[a][m][0] / count[a][m];
                flat[a][m][1] += move[a][m][1] / count[a][m];
            }
    }

    // the cells bucketed on a grid of the plane
    low = flat[0][0];
    Flat high = flat[0][0];
    double edge = 0.0;
    for (size_t a = 0; a < columns; a++)
        for (size_t m = 0; m < rows; m++) {
            low = {std::min(low[0], flat[a][m][0]), std::min(low[1], flat[a][m][1])};
            high = {std::max(high[0], flat[a][m][0]), std::max(high[1], flat[a][m][1])};
        }
    for (const double length : lengths)
        edge += length / static_cast<double>(lengths.size());
    cell = 2.0 * edge;
    cells = {static_cast<int>((high[0] - low[0]) / cell) + 1, static_cast<int>((high[1] - low[1]) / cell) + 1};
    buckets.assign(static_cast<size_t>(cells[0] * cells[1]), {});
    for (size_t a = 0; a + 1 < columns; a++)
        for (size_t m = 0; m + 1 < rows; m++) {
            Flat lo = flat[a][m];
            Flat hi = flat[a][m];
            for (const Flat& corner : {flat[a + 1][m], flat[a + 1][m + 1], flat[a][m + 1]}) {
                lo = {std::min(lo[0], corner[0]), std::min(lo[1], corner[1])};
                hi = {std::max(hi[0], corner[0]), std::max(hi[1], corner[1])};
            }
            for (int i = static_cast<int>((lo[0] - low[0]) / cell); i <= static_cast<int>((hi[0] - low[0]) / cell); i++)
                for (int j = static_cast<int>((lo[1] - low[1]) / cell); j <= static_cast<int>((hi[1] - low[1]) / cell); j++)
                    if (i >= 0 && j >= 0 && i < cells[0] && j < cells[1])
                        buckets[static_cast<size_t>(i * cells[1] + j)].push_back({a, m});
        }
}

std::vector<Flat> PatchMap::outline(double inset) const {

    // the patch's sides node by node, counter-clockwise, each node with its neighbour one step into the patch
    const size_t columns = flat.size();
    const size_t rows = flat[0].size();
    std::vector<std::array<size_t, 4>> sides;
    for (size_t a = 0; a + 1 < columns; a++)
        sides.push_back({a, 0, std::max<size_t>(a, 1), 1});
    for (size_t m = 0; m + 1 < rows; m++)
        sides.push_back({columns - 1, m, columns - 2, std::max<size_t>(m, 1)});
    for (size_t a = columns - 1; a > 0; a--)
        sides.push_back({a, rows - 1, std::min(a, columns - 2), rows - 2});
    for (size_t m = rows - 1; m > 0; m--)
        sides.push_back({0, m, 1, std::min(m, rows - 2)});
    const size_t count = sides.size();
    const double turn = twice_area([&] {
        std::vector<Flat> polygon;
        for (const std::array<size_t, 4>& side : sides)
            polygon.push_back(flat[side[0]][side[1]]);
        return polygon;
    }()) < 0.0 ? -1.0 : 1.0;

    // every side moved in by inset on the vault, none on the open edge: the flat's own scale across the side at each node, the
    // height of its inner neighbour over the side in the plane against the same height on the vault
    std::vector<double> scales(count);
    for (size_t k = 0; k < count; k++) {
        const std::array<size_t, 4>& before = sides[(k + count - 1) % count];
        const std::array<size_t, 4>& node = sides[k];
        const std::array<size_t, 4>& after = sides[(k + 1) % count];
        const Flat& p = flat[before[0]][before[1]];
        const Flat& q = flat[after[0]][after[1]];
        const Flat& inner = flat[node[2]][node[3]];
        const double chord = std::max(1e-9, std::hypot(q[0] - p[0], q[1] - p[1]));
        const double height = std::abs((q[0] - p[0]) * (inner[1] - p[1]) - (q[1] - p[1]) * (inner[0] - p[0])) / chord;
        const Vector side = grid[after[0]][after[1]] - grid[before[0]][before[1]];
        const Vector rise = grid[node[2]][node[3]] - grid[before[0]][before[1]];
        const double height_3d = std::max(1e-9, side.cross(rise).magnitude() / std::max(1e-9, side.magnitude()));
        scales[k] = std::clamp(height / height_3d, 0.1, 10.0);
    }
    std::vector<Flat> normals(count);
    std::vector<double> distances(count);
    for (size_t k = 0; k < count; k++) {
        const std::array<size_t, 4>& node = sides[k];
        const std::array<size_t, 4>& after = sides[(k + 1) % count];
        const Flat& a = flat[node[0]][node[1]];
        const Flat& b = flat[after[0]][after[1]];
        const double length = std::max(1e-9, std::hypot(b[0] - a[0], b[1] - a[1]));
        normals[k] = {-turn * (b[1] - a[1]) / length, turn * (b[0] - a[0]) / length};
        const bool open = node[1] == rows - 1 && after[1] == rows - 1;
        distances[k] = open ? 0.0 : inset * 0.5 * (scales[k] + scales[(k + 1) % count]);
    }
    std::vector<Flat> polygon(count);
    for (size_t k = 0; k < count; k++) {
        const Flat& point = flat[sides[k][0]][sides[k][1]];
        const Flat& n0 = normals[(k + count - 1) % count];
        const Flat& n1 = normals[k];
        const double d0 = distances[(k + count - 1) % count];
        const double d1 = distances[k];
        const double det = n0[0] * n1[1] - n0[1] * n1[0];
        if (std::abs(det) < 0.2) {
            polygon[k] = {point[0] + 0.5 * (n0[0] * d0 + n1[0] * d1), point[1] + 0.5 * (n0[1] * d0 + n1[1] * d1)};
            continue;
        }
        polygon[k] = {point[0] + (d0 * n1[1] - d1 * n0[1]) / det, point[1] + (n0[0] * d1 - n1[0] * d0) / det};
    }
    if (turn < 0.0)
        std::reverse(polygon.begin(), polygon.end());

    return polygon;
}

Point PatchMap::map(const Flat& point) const {

    // the cell holding the point, by its bilinear coordinates solved by Newton's method; the nearest cell when none holds it
    const int i = std::clamp(static_cast<int>((point[0] - low[0]) / cell), 0, cells[0] - 1);
    const int j = std::clamp(static_cast<int>((point[1] - low[1]) / cell), 0, cells[1] - 1);
    double best = 1e18;
    Point found = grid[0][0];
    for (int di = -1; di <= 1; di++)
        for (int dj = -1; dj <= 1; dj++) {
            const int bi = i + di;
            const int bj = j + dj;
            if (bi < 0 || bj < 0 || bi >= cells[0] || bj >= cells[1])
                continue;
            for (const std::array<size_t, 2>& c : buckets[static_cast<size_t>(bi * cells[1] + bj)]) {
                const Flat& p00 = flat[c[0]][c[1]];
                const Flat& p10 = flat[c[0] + 1][c[1]];
                const Flat& p11 = flat[c[0] + 1][c[1] + 1];
                const Flat& p01 = flat[c[0]][c[1] + 1];
                double u = 0.5;
                double v = 0.5;
                for (int k = 0; k < 12; k++) {
                    const double fx = (1 - u) * (1 - v) * p00[0] + u * (1 - v) * p10[0] + u * v * p11[0] + (1 - u) * v * p01[0] - point[0];
                    const double fy = (1 - u) * (1 - v) * p00[1] + u * (1 - v) * p10[1] + u * v * p11[1] + (1 - u) * v * p01[1] - point[1];
                    const double xu = (1 - v) * (p10[0] - p00[0]) + v * (p11[0] - p01[0]);
                    const double yu = (1 - v) * (p10[1] - p00[1]) + v * (p11[1] - p01[1]);
                    const double xv = (1 - u) * (p01[0] - p00[0]) + u * (p11[0] - p10[0]);
                    const double yv = (1 - u) * (p01[1] - p00[1]) + u * (p11[1] - p10[1]);
                    const double det = xu * yv - xv * yu;
                    if (std::abs(det) < 1e-12)
                        break;
                    u -= (fx * yv - fy * xv) / det;
                    v -= (xu * fy - yu * fx) / det;
                }
                const double rx = (1 - u) * (1 - v) * p00[0] + u * (1 - v) * p10[0] + u * v * p11[0] + (1 - u) * v * p01[0] - point[0];
                const double ry = (1 - u) * (1 - v) * p00[1] + u * (1 - v) * p10[1] + u * v * p11[1] + (1 - u) * v * p01[1] - point[1];
                if (!std::isfinite(u) || !std::isfinite(v) || std::hypot(rx, ry) > 1e-3)
                    continue;
                const double outside = std::max({0.0, -u, u - 1.0, -v, v - 1.0});
                if (outside < best) {
                    best = outside;
                    const double cu = std::clamp(u, 0.0, 1.0);
                    const double cv = std::clamp(v, 0.0, 1.0);
                    const Point& g00 = grid[c[0]][c[1]];
                    const Point& g10 = grid[c[0] + 1][c[1]];
                    const Point& g11 = grid[c[0] + 1][c[1] + 1];
                    const Point& g01 = grid[c[0]][c[1] + 1];
                    found = Point(
                        (1 - cu) * (1 - cv) * g00[0] + cu * (1 - cv) * g10[0] + cu * cv * g11[0] + (1 - cu) * cv * g01[0],
                        (1 - cu) * (1 - cv) * g00[1] + cu * (1 - cv) * g10[1] + cu * cv * g11[1] + (1 - cu) * cv * g01[1],
                        (1 - cu) * (1 - cv) * g00[2] + cu * (1 - cv) * g10[2] + cu * cv * g11[2] + (1 - cu) * cv * g01[2]
                    );
                }
                if (best <= 1e-9)
                    return found;
            }
        }

    return found;
}

// ═══════════════════════════════════════════════════════════════════════════
// TilingVault
// ═══════════════════════════════════════════════════════════════════════════

TilingVault::TilingVault(const TilingGuide& guide, const std::string& name)
    : WoodSession(name), guide(guide) {

    // surface: the vault as the thrust network subdivided, without thickness, its normals turned up, drawn a tile's thickness
    // under the tiles' bed, the mortar a flat tile's edge sinks into where the vault bends
    double rise = 0.0;
    for (const size_t face : guide.surface.faces())
        rise += guide.surface.face_normal(face)->dot(Vector(0.0, 0.0, 1.0));
    up = rise < 0.0 ? -1.0 : 1.0;
    Mesh bed = guide.surface;
    const std::map<size_t, Vector> normals = guide.surface.vertex_normals();
    for (std::pair<const size_t, VertexData>& entry : bed.vertex)
        entry.second.set_position(entry.second.position() - normals.at(entry.first) * (up * guide.thickness));
    add(std::make_shared<NodeBlockElement>(bed, "vault_surface"), add_group("surface"));

    // band: running-bond courses around the oculus, between offsets of its edge a course apart
    const std::vector<std::vector<Point>> band = compute_band();
    add_band(band);

    // field: patches side by side between the corner radials out to the open edge, each flattened and laid in herringbone
    const int width = guide.per_side / guide.patches_per_side;
    for (int c = 0; c < 4 * guide.patches_per_side; c++) {
        const PatchMap patch(compute_patch(band, c * width, c + 1 < 4 * guide.patches_per_side ? width : guide.per_side * 4 - c * width));
        add_patch(patch, c);
    }
}

const TilingMetrics& TilingVault::metrics() const {
    return _metrics;
}

std::pair<Point, Vector> TilingVault::on_surface(const Point& point) const {

    const std::tuple<Point, size_t, double> closest = Closest::mesh_point_aabb(guide.surface, point);
    const Vector normal = guide.surface.face_normal(std::get<1>(closest))->normalized() * up;

    return {std::get<0>(closest), normal};
}

std::vector<std::vector<Point>> TilingVault::compute_band() const {

    // the oculus edge, sampled
    const int n = guide.radials;
    std::vector<std::vector<Point>> curves(1);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < guide.sampling; k++) {
            const Point& a = guide.network[i];
            const Point& b = guide.network[(i + 1) % n];
            curves[0].push_back(on_surface(a + (b - a) * (static_cast<double>(k) / guide.sampling)).first);
        }

    // every next curve half a course farther: each point walked on the vault straight away from its closest point of the edge,
    // off the edge toward the next ring of the network, until it is that far from the edge; the curves meet in a corner where
    // the oculus comes down to the ground instead of looping
    const double half = 0.5 * (guide.tile_width + guide.joint);
    std::vector<Point> closed = curves[0];
    closed.push_back(closed[0]);
    const Polyline edge(closed);
    for (int j = 1; j <= 2 * guide.band_courses; j++) {
        std::vector<Point> next = curves.back();
        for (size_t i = 0; i < next.size(); i++)
            for (int step = 0; step < 40; step++) {
                const std::tuple<Point, double, double> closest = Closest::polyline_point(edge, next[i]);
                const double remaining = j * half - std::get<2>(closest);
                if (std::abs(remaining) < 0.05)
                    break;
                const Vector normal = on_surface(next[i]).second;
                Vector away = next[i] - std::get<0>(closest);
                if (std::get<2>(closest) < 1e-6) {
                    const size_t radial = i / guide.sampling;
                    const double share = static_cast<double>(i % guide.sampling) / guide.sampling;
                    const Point root = guide.network[radial] + (guide.network[(radial + 1) % n] - guide.network[radial]) * share;
                    const Point ring = guide.network[n + radial] + (guide.network[n + (radial + 1) % n] - guide.network[n + radial]) * share;
                    away = ring - root;
                }
                away = (away - normal * away.dot(normal)).normalized();
                next[i] = on_surface(next[i] + away * std::clamp(remaining, -15.0, 15.0)).first;
            }
        curves.push_back(next);
    }

    return curves;
}

void TilingVault::add_band(const std::vector<std::vector<Point>>& band) {

    const std::shared_ptr<TreeNode> group = add_group("band");
    const size_t count = band[0].size();
    const double height = guide.tile_width + guide.joint;
    const double pitch = guide.tile_length + guide.joint;

    // the mitre at the drop-down: the line the courses' two ends meet on, from the oculus up the valley, with the vault's
    // normal; a tile within a pitch of it, on either end of its course, is trimmed half a joint off it
    const size_t tip = static_cast<size_t>(guide.drop_down * guide.sampling);
    const Point foot = band[0][tip];
    const Point head = band.back()[tip];
    Vector facing = (head - foot).cross(on_surface(foot + (head - foot) * 0.5).second).normalized();
    if ((band[0][(tip + 2 * guide.sampling) % count] - foot).dot(facing) < 0.0)
        facing = facing * -1.0;

    for (int k = 0; k < guide.band_courses; k++) {
        const std::vector<Point>& inner = band[2 * k];
        const std::vector<Point>& middle = band[2 * k + 1];
        const std::vector<Point>& outer = band[2 * k + 2];

        // the course's length along it, step by step the longer of its two curves, so no tile and no joint is longer on
        // either side than the standard tile and the joint, even where the curves fan out around the drop-down
        std::vector<double> along(count + 1, 0.0);
        for (size_t i = 1; i <= count; i++)
            along[i] = along[i - 1] + std::max(outer[i % count].distance(outer[i - 1]), inner[i % count].distance(inner[i - 1]));
        const double length = along[count];
        const double seam = along[static_cast<size_t>(guide.drop_down * guide.sampling)];
        const auto mitre = [&](double s) -> std::optional<Plane> {
            if (s - seam > pitch && seam + length - s > pitch)
                return std::nullopt;
            return Plane::from_point_normal(foot, s - seam < 0.5 * length ? facing : facing * -1.0);
        };

        // a point of the course at length s along it and t across it
        const auto map = [&](const Flat& point) {
            double s = std::fmod(point[0], length);
            if (s < 0.0)
                s += length;
            const size_t i = static_cast<size_t>(std::upper_bound(along.begin(), along.end(), s) - along.begin()) - 1;
            const double f = (s - along[i]) / std::max(1e-9, along[i + 1] - along[i]);
            const auto at = [&](const std::vector<Point>& curve) { return curve[i % count] + (curve[(i + 1) % count] - curve[i % count]) * f; };
            const double t = std::clamp(point[1], 0.0, height);
            const Point point_3d = t <= 0.5 * height ? at(inner) + (at(middle) - at(inner)) * (t / (0.5 * height))
                                                     : at(middle) + (at(outer) - at(middle)) * ((t - 0.5 * height) / (0.5 * height));
            return on_surface(point_3d).first;
        };

        // the course from the drop-down round to it again: on every other course first half a tile, then standard tiles a
        // pitch apart, what is left one or two cut tiles before the drop-down, so no tile runs across it
        const auto rectangle = [&](double s0, double s1) {
            return std::array<Flat, 4>{
                Flat{s0 + 0.5 * guide.joint, 0.5 * guide.joint},
                Flat{s1 - 0.5 * guide.joint, 0.5 * guide.joint},
                Flat{s1 - 0.5 * guide.joint, height - 0.5 * guide.joint},
                Flat{s0 + 0.5 * guide.joint, height - 0.5 * guide.joint},
            };
        };
        const double half = (k % 2) * 0.5 * pitch;
        int whole = static_cast<int>(std::floor((length - half) / pitch));
        double rest = length - half - whole * pitch;
        if (rest < 2.0 * guide.joint + 60.0 && whole > 0) {
            whole--;
            rest += pitch;
        }
        std::vector<std::array<double, 2>> cuts;
        if (half > 0.0)
            cuts.push_back({seam, seam + half});
        const int pieces = rest > pitch ? 2 : 1;
        for (int piece = 0; piece < pieces; piece++)
            cuts.push_back({seam + half + whole * pitch + piece * rest / pieces, seam + half + whole * pitch + (piece + 1) * rest / pieces});
        for (int m = 0; m < whole; m++) {
            _metrics.band_tiles += add_tile(map, rectangle(seam + half + m * pitch, seam + half + (m + 1) * pitch), {}, fmt::format("band_{}_{}", k, m), group, mitre(seam + half + (m + 0.5) * pitch));
        }
        for (size_t piece = 0; piece < cuts.size(); piece++) {
            const std::array<Flat, 4> cut = rectangle(cuts[piece][0], cuts[piece][1]);
            _metrics.band_tiles += add_tile(map, cut, std::vector<Flat>(cut.begin(), cut.end()), fmt::format("band_{}_cut_{}", k, piece), group, mitre(0.5 * (cuts[piece][0] + cuts[piece][1])));
        }
    }
}

std::vector<std::vector<Point>> TilingVault::compute_patch(const std::vector<std::vector<Point>>& band, int first, int count) const {

    const int n = guide.radials;
    const int columns = count * guide.sampling + 1;
    const int rows = 4 * guide.rings;
    const std::vector<Point>& edge = band.back();

    // a polyline resampled at count points evenly by its length
    const auto resampled = [](const std::vector<Point>& polyline, int samples) {
        std::vector<double> along(polyline.size(), 0.0);
        for (size_t k = 1; k < polyline.size(); k++)
            along[k] = along[k - 1] + polyline[k].distance(polyline[k - 1]);
        std::vector<Point> points;
        for (int m = 0; m < samples; m++) {
            const double s = along.back() * m / (samples - 1);
            const size_t k = std::min(polyline.size() - 2, static_cast<size_t>(std::upper_bound(along.begin(), along.end(), s) - along.begin()) - 1);
            points.push_back(polyline[k] + (polyline[k + 1] - polyline[k]) * ((s - along[k]) / std::max(1e-9, along[k + 1] - along[k])));
        }
        return points;
    };

    // where a radial of the network crosses the band's outer curve: the index along the curve, with its share of the next
    // segment, and the radial from there out to the edge
    const auto crossing = [&](int radial) {
        std::vector<Point> line;
        for (int j = 0; j <= guide.rings; j++)
            line.push_back(guide.network[j * n + radial % n]);
        double nearest = 1e18;
        std::pair<double, std::vector<Point>> found;
        for (size_t k = 0; k + 1 < line.size(); k++)
            for (size_t i = 0; i < edge.size(); i++) {
                const Line along = Line::from_points(line[k], line[k + 1]);
                const Line curve = Line::from_points(edge[i], edge[(i + 1) % edge.size()]);
                double t0 = 0.0;
                double t1 = 0.0;
                if (curve.length() < 1e-9 || !Intersection::line_line_parameters(along, curve, t0, t1, 0.0, true, true))
                    continue;
                const double distance = along.point_at(t0).distance(curve.point_at(t1));
                if (distance < nearest) {
                    nearest = distance;
                    found.first = static_cast<double>(i) + t1;
                    found.second = {curve.point_at(t1)};
                    for (size_t r = k + 1; r < line.size(); r++)
                        found.second.push_back(line[r]);
                }
            }
        return found;
    };

    // the four sides: the band's outer curve between the two radials, the open edge laid on the surface's own edge, the two
    // radials, each resampled
    const std::pair<double, std::vector<Point>> start = crossing(first);
    const std::pair<double, std::vector<Point>> end = crossing(first + count);
    double stop = end.first;
    if (stop <= start.first)
        stop += static_cast<double>(edge.size());
    std::vector<Point> inner = {start.second[0]};
    for (int k = static_cast<int>(std::floor(start.first)) + 1; k < stop; k++)
        inner.push_back(edge[static_cast<size_t>(k) % edge.size()]);
    inner.push_back(end.second[0]);
    std::vector<Point> outer;
    for (int k = 0; k <= count; k++)
        outer.push_back(guide.network[guide.rings * n + (first + k) % n]);
    const std::vector<Point> bottom = resampled(inner, columns);
    std::vector<Point> top = resampled(outer, columns);
    std::vector<Line> boundary;
    for (const std::pair<size_t, size_t>& edge_keys : guide.surface.naked_edges())
        boundary.push_back(Line::from_points(*guide.surface.vertex_point(edge_keys.first), *guide.surface.vertex_point(edge_keys.second)));
    for (Point& point : top) {
        double nearest = 1e18;
        Point snapped = point;
        for (const Line& line : boundary) {
            const Point closest = line.closest_point(point).second;
            if (closest.distance(point) < nearest) {
                nearest = closest.distance(point);
                snapped = closest;
            }
        }
        point = snapped;
    }
    std::vector<Point> left = resampled(start.second, rows);
    std::vector<Point> right = resampled(end.second, rows);
    for (int m = 1; m + 1 < rows; m++) {
        left[static_cast<size_t>(m)] = on_surface(left[static_cast<size_t>(m)]).first;
        right[static_cast<size_t>(m)] = on_surface(right[static_cast<size_t>(m)]).first;
    }

    // the patch between them, a Coons patch laid on the vault
    std::vector<std::vector<Point>> grid(static_cast<size_t>(columns), std::vector<Point>(static_cast<size_t>(rows)));
    for (int q = 0; q < columns; q++)
        for (int m = 0; m < rows; m++) {
            const double u = static_cast<double>(q) / (columns - 1);
            const double v = static_cast<double>(m) / (rows - 1);
            const Point o(0.0, 0.0, 0.0);
            const Vector blend = (bottom[q] - o) * (1 - v) + (top[q] - o) * v + (left[m] - o) * (1 - u) + (right[m] - o) * u -
                                 ((bottom[0] - o) * ((1 - u) * (1 - v)) + (bottom[columns - 1] - o) * (u * (1 - v)) +
                                  (top[0] - o) * ((1 - u) * v) + (top[columns - 1] - o) * (u * v));
            grid[static_cast<size_t>(q)][static_cast<size_t>(m)] =
                m == 0 ? bottom[q] : (m == rows - 1 ? top[q] : (q == 0 ? left[m] : (q == columns - 1 ? right[m] : on_surface(o + blend).first)));
        }

    return grid;
}

void TilingVault::add_patch(const PatchMap& patch, int c) {

    // the patch flat, its outline moved in half a joint so the tiles cut at a seam keep a joint to the next patch
    const std::shared_ptr<TreeNode> group = add_group(fmt::format("patch_{}", c));
    const std::vector<Flat> outline = patch.outline(0.5 * guide.joint);
    const auto map = [&](const Flat& point) { return on_surface(patch.map(point)).first; };
    Flat centre = {0.0, 0.0};
    for (const Flat& point : outline)
        centre = {centre[0] + point[0] / outline.size(), centre[1] + point[1] / outline.size()};
    double reach = 0.0;
    for (const Flat& point : outline)
        reach = std::max(reach, std::hypot(point[0] - centre[0], point[1] - centre[1]));

    // the herringbone: a tile along x at m (a, a) + k (-(length + width + 2 joint), length - width), a = width + joint, and one
    // along y at its end, (length + joint, width - length) from it, so every two tiles meet a joint apart; turned from the
    // patch's inner edge and shifted by shift, a share of each of the two steps
    const double length = guide.tile_length;
    const double width = guide.tile_width;
    const double joint = guide.joint;
    const Flat up = {width + joint, width + joint};
    const Flat over = {-(length + width + 2.0 * joint), length - width};
    const double angle = guide.herringbone_degrees * Tolerance::PI / 180.0;
    const Flat x = {std::cos(angle), std::sin(angle)};
    const Flat y = {-x[1], x[0]};
    const int span = static_cast<int>(reach / (width + joint)) + 4;
    const auto herringbone = [&](const Flat& shift) {
        std::vector<std::array<Flat, 4>> rectangles;
        for (int m = -span; m <= span; m++)
            for (int k = -span; k <= span; k++)
                for (int brick = 0; brick < 2; brick++) {
                    const double bx = m * up[0] + k * over[0] + shift[0] * up[0] + shift[1] * over[0] + (brick == 1 ? length + joint : 0.0);
                    const double by = m * up[1] + k * over[1] + shift[0] * up[1] + shift[1] * over[1] + (brick == 1 ? width - length : 0.0);
                    const double x1 = bx + (brick == 0 ? length : width);
                    const double y1 = by + (brick == 0 ? width : length);
                    if (std::hypot(0.5 * (bx + x1), 0.5 * (by + y1)) > reach + length)
                        continue;
                    const std::array<Flat, 4> local = brick == 0 ? std::array<Flat, 4>{Flat{bx, by}, Flat{x1, by}, Flat{x1, y1}, Flat{bx, y1}}
                                                                 : std::array<Flat, 4>{Flat{x1, by}, Flat{x1, y1}, Flat{bx, y1}, Flat{bx, by}};
                    std::array<Flat, 4> rectangle;
                    for (size_t j = 0; j < 4; j++)
                        rectangle[j] = {centre[0] + x[0] * local[j][0] + y[0] * local[j][1], centre[1] + x[1] * local[j][0] + y[1] * local[j][1]};
                    rectangles.push_back(rectangle);
                }
        return rectangles;
    };
    const auto whole = [&](const std::array<Flat, 4>& rectangle) {
        return inside(outline, rectangle[0]) && inside(outline, rectangle[1]) && inside(outline, rectangle[2]) && inside(outline, rectangle[3]);
    };

    // what is left of a tile cut by the patch's outline, and how narrow it is
    const auto piece = [&](const std::array<Flat, 4>& rectangle) {
        const std::vector<Flat> cut = clip(outline, std::vector<Flat>(rectangle.begin(), rectangle.end()));
        double perimeter = 0.0;
        for (size_t j = 0; j < cut.size(); j++)
            perimeter += std::hypot(cut[(j + 1) % cut.size()][0] - cut[j][0], cut[(j + 1) % cut.size()][1] - cut[j][1]);
        return std::pair<std::vector<Flat>, double>(cut, cut.size() < 3 ? 0.0 : std::abs(twice_area(cut)) / std::max(1e-9, perimeter));
    };

    // the shift over one period of the herringbone that leaves the most tiles whole, less three for every piece narrower than
    // twice min_cut_width
    Flat best = {0.0, 0.0};
    int most = std::numeric_limits<int>::min();
    for (int i = 0; i < 6; i++)
        for (int j = 0; j < 6; j++) {
            const Flat shift = {i / 6.0, j / 6.0};
            int score = 0;
            for (const std::array<Flat, 4>& rectangle : herringbone(shift)) {
                if (whole(rectangle)) {
                    score++;
                    continue;
                }
                const std::pair<std::vector<Flat>, double> cut = piece(rectangle);
                if (cut.first.size() >= 3 && cut.second < 2.0 * guide.min_cut_width)
                    score -= 3;
            }
            if (score > most) {
                most = score;
                best = shift;
            }
        }

    // every tile whole inside the patch, or cut by its seams and edges, none past them and no piece narrower than min_cut_width
    int index = 0;
    for (const std::array<Flat, 4>& rectangle : herringbone(best)) {
        std::vector<Flat> cut;
        if (!whole(rectangle)) {
            const std::pair<std::vector<Flat>, double> left = piece(rectangle);
            if (left.first.size() < 3 || left.second < guide.min_cut_width)
                continue;
            cut = left.first;
        }
        _metrics.field_tiles += add_tile(map, rectangle, cut, fmt::format("patch_{}_{}", c, index), group);
        index++;
    }
}

bool TilingVault::add_tile(
    const std::function<Point(const Flat&)>& map,
    const std::array<Flat, 4>& rectangle,
    const std::vector<Flat>& cut,
    const std::string& name,
    const std::shared_ptr<TreeNode>& group,
    const std::optional<Plane>& mitre
) {

    // the tile's centre and long axis on the vault
    const Flat centre = {0.25 * (rectangle[0][0] + rectangle[1][0] + rectangle[2][0] + rectangle[3][0]),
                         0.25 * (rectangle[0][1] + rectangle[1][1] + rectangle[2][1] + rectangle[3][1])};
    const std::pair<Point, Vector> middle = on_surface(map(centre));
    const Vector normal = middle.second;
    const Point start = map({0.5 * (rectangle[0][0] + rectangle[3][0]), 0.5 * (rectangle[0][1] + rectangle[3][1])});
    const Point end = map({0.5 * (rectangle[1][0] + rectangle[2][0]), 0.5 * (rectangle[1][1] + rectangle[2][1])});
    Vector along = end - start;
    along = (along - normal * along.dot(normal)).normalized();
    Vector across = normal.cross(along);
    if ((map(rectangle[3]) - map(rectangle[0])).dot(across) < 0.0)
        across = across * -1.0;
    const double length = std::hypot(rectangle[1][0] - rectangle[0][0], rectangle[1][1] - rectangle[0][1]);
    const double width = std::hypot(rectangle[3][0] - rectangle[0][0], rectangle[3][1] - rectangle[0][1]);

    // the outline: the standard tile where it lands on its mapped rectangle, else the mapped rectangle, or the mapped cut
    std::vector<Point> outline;
    std::string kind = "cut";
    double misfit = 0.0;
    if (cut.empty()) {
        const std::array<std::array<double, 2>, 4> signs = {{{-0.5, -0.5}, {0.5, -0.5}, {0.5, 0.5}, {-0.5, 0.5}}};
        std::vector<Point> standard;
        double rise = 0.0;
        for (size_t k = 0; k < 4; k++) {
            standard.push_back(middle.first + along * (signs[k][0] * length) + across * (signs[k][1] * width));
            const Point under = on_surface(standard.back()).first;
            misfit = std::max(misfit, under.distance(map(rectangle[k])));
            rise = std::max(rise, under.distance(standard.back()));
        }
        kind = misfit <= guide.fit_tolerance && rise <= guide.thickness ? "standard" : "fitted";
        if (kind == "standard")
            outline = standard;
        else
            for (const Flat& point : densified(std::vector<Flat>(rectangle.begin(), rectangle.end()), 30.0))
                outline.push_back(map(point));
    } else {
        std::vector<Flat> polygon = cut;
        if (twice_area(polygon) < 0.0)
            std::reverse(polygon.begin(), polygon.end());
        for (const Flat& point : densified(polygon, 30.0))
            outline.push_back(map(point));
    }

    // trimmed half a joint off the mitre, where a course meets its other end at the drop-down
    if (mitre) {
        const auto side = [&](const Point& point) { return (point - mitre->origin()).dot(mitre->z_axis()) - 0.5 * guide.joint; };
        std::vector<Point> kept;
        for (size_t k = 0; k < outline.size(); k++) {
            const Point& p = outline[k];
            const Point& q = outline[(k + 1) % outline.size()];
            if (side(p) >= 0.0)
                kept.push_back(p);
            if ((side(p) >= 0.0) != (side(q) >= 0.0))
                kept.push_back(p + (q - p) * (side(p) / (side(p) - side(q))));
        }
        bool trimmed = false;
        for (const Point& point : outline)
            trimmed = trimmed || side(point) < 0.0;
        if (kept.size() < 3)
            return false;
        if (trimmed)
            kind = "cut";
        outline = kept;
    }

    // cut in two across its length, a joint apart, where it bends off its plane by more than its thickness: each half lies flatter
    if (kind != "standard") {
        Point centroid(0.0, 0.0, 0.0);
        for (const Point& point : outline)
            centroid = centroid + (point - Point(0.0, 0.0, 0.0)) * (1.0 / static_cast<double>(outline.size()));
        const Vector fit = compute_newell(outline).normalized();
        double bend = 0.0;
        for (const Point& point : outline)
            bend = std::max(bend, std::abs((point - centroid).dot(fit)));
        if (bend > guide.thickness && length > 2.0 * guide.joint + 40.0) {
            const Flat a = rectangle[0];
            const Flat b = rectangle[1];
            const Flat c = rectangle[2];
            const Flat d = rectangle[3];
            const auto lerp = [](const Flat& p, const Flat& q, double t) { return Flat{p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t}; };
            const double share = 0.5 * guide.joint / length;
            const std::array<std::array<Flat, 4>, 2> halves = {{
                {a, lerp(a, b, 0.5 - share), lerp(d, c, 0.5 - share), d},
                {lerp(a, b, 0.5 + share), b, c, lerp(d, c, 0.5 + share)},
            }};
            const std::vector<Flat> polygon = cut.empty() ? std::vector<Flat>(rectangle.begin(), rectangle.end()) : cut;
            bool added = false;
            for (size_t h = 0; h < 2; h++) {
                const std::vector<Flat> part = clip(polygon, std::vector<Flat>(halves[h].begin(), halves[h].end()));
                if (part.size() >= 3)
                    added = add_tile(map, halves[h], part, fmt::format("{}_{}", name, h), group, mitre) || added;
            }
            return added;
        }
    }

    if (kind == "standard") {
        _metrics.standard_tiles++;
        _metrics.worst_misfit = std::max(_metrics.worst_misfit, misfit);
    }
    _metrics.fitted_tiles += kind == "fitted";
    _metrics.cut_tiles += kind == "cut";

    // the tile flat, as every tile is cut from a flat one: its outline without points closer than a millimetre where the map
    // gathers them, turned about the normal and laid into the plane that fits it best, raised where the vault bulges under its
    // middle so it rests there, lifted its thickness along that plane's normal
    std::vector<Point> spaced;
    for (const Point& point : outline)
        if (spaced.empty() || (point.distance(spaced.back()) > 1.0 && point.distance(spaced.front()) > 1.0))
            spaced.push_back(point);
    Vector fit = compute_newell(spaced).normalized();
    if (fit.dot(normal) < 0.0) {
        std::reverse(spaced.begin(), spaced.end());
        fit = fit * -1.0;
    }
    Point centroid(0.0, 0.0, 0.0);
    for (const Point& point : spaced)
        centroid = centroid + (point - Point(0.0, 0.0, 0.0)) * (1.0 / static_cast<double>(spaced.size()));
    const double lift = std::max(0.0, (on_surface(centroid).first - centroid).dot(fit));
    outline.clear();
    for (const Point& point : spaced)
        outline.push_back(point - fit * ((point - centroid).dot(fit) - lift));
    const size_t count = outline.size();
    std::vector<Point> points = outline;
    for (const Point& point : outline)
        points.push_back(point + fit * guide.thickness);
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

    return true;
}

} // namespace wood_tiling
