#include "pch.h"
#include "src/templates/vault/calgary_vault.h"
#include <complex>
#include <deque>
#include "intersection.h"
#include "line.h"
#include "nurbscurve.h"
#include "plane.h"
#include "tolerance.h"
#include "wood_config.h"
#include "wood_element_geometry.h"

namespace wood_vault {

namespace {

Point closest_point_on_triangle(
    const Point& p,
    const Point& a,
    const Point& b,
    const Point& c,
    double& out_w0,
    double& out_w1,
    double& out_w2
) {

    const Vector ab = b - a;
    const Vector ac = c - a;
    const Vector ap = p - a;
    const double d1 = ab.dot(ap);
    const double d2 = ac.dot(ap);
    if (d1 <= 0.0 && d2 <= 0.0) {
        out_w0 = 1.0;
        out_w1 = 0.0;
        out_w2 = 0.0;
        return a;
    }

    const Vector bp = p - b;
    const double d3 = ab.dot(bp);
    const double d4 = ac.dot(bp);
    if (d3 >= 0.0 && d4 <= d3) {
        out_w0 = 0.0;
        out_w1 = 1.0;
        out_w2 = 0.0;
        return b;
    }

    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) {
        const double v = d1 / (d1 - d3);
        out_w0 = 1.0 - v;
        out_w1 = v;
        out_w2 = 0.0;
        return a + ab * v;
    }

    const Vector cp = p - c;
    const double d5 = ab.dot(cp);
    const double d6 = ac.dot(cp);
    if (d6 >= 0.0 && d5 <= d6) {
        out_w0 = 0.0;
        out_w1 = 0.0;
        out_w2 = 1.0;
        return c;
    }

    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) {
        const double w = d2 / (d2 - d6);
        out_w0 = 1.0 - w;
        out_w1 = 0.0;
        out_w2 = w;
        return a + ac * w;
    }

    const double va = d3 * d6 - d5 * d4;
    if (va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0) {
        const double w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        out_w0 = 0.0;
        out_w1 = 1.0 - w;
        out_w2 = w;
        return b + (c - b) * w;
    }

    const double denom = 1.0 / (va + vb + vc);
    const double v = vb * denom;
    const double w = vc * denom;
    out_w0 = 1.0 - v - w;
    out_w1 = v;
    out_w2 = w;

    return a + ab * v + ac * w;
}

struct SurfaceProjector {
    std::vector<Point> verts;
    std::vector<Vector> vnorms;
    std::vector<std::array<size_t, 3>> tris;
    Point min_pt = Point(0.0, 0.0, 0.0);
    double cell_size = 100.0;
    int nx = 1;
    int ny = 1;
    int nz = 1;
    std::vector<std::vector<size_t>> buckets;

    void build(
        const std::vector<Point>& in_verts,
        const std::vector<Vector>& in_norms,
        const std::vector<std::array<size_t, 3>>& in_tris
    ) {

        verts = in_verts;
        vnorms = in_norms;
        tris = in_tris;
        if (verts.empty() || tris.empty()) {
            return;
        }

        Point hi = verts[0];
        min_pt = verts[0];
        for (const Point& pt : verts) {
            for (int k = 0; k < 3; k++) {
                min_pt[k] = std::min(min_pt[k], pt[k]);
                hi[k] = std::max(hi[k], pt[k]);
            }
        }
        const double diag = std::max(1.0, min_pt.distance(hi));
        cell_size = std::max(1e-3, diag / 20.0);
        nx = std::clamp(static_cast<int>(std::ceil((hi[0] - min_pt[0]) / cell_size)) + 1, 1, 32);
        ny = std::clamp(static_cast<int>(std::ceil((hi[1] - min_pt[1]) / cell_size)) + 1, 1, 32);
        nz = std::clamp(static_cast<int>(std::ceil((hi[2] - min_pt[2]) / cell_size)) + 1, 1, 32);
        buckets.assign(static_cast<size_t>(nx * ny * nz), {});

        for (size_t t = 0; t < tris.size(); t++) {
            const Point& a = verts[tris[t][0]];
            const Point& b = verts[tris[t][1]];
            const Point& c = verts[tris[t][2]];
            int lo_i[3];
            int hi_i[3];
            const int dims[3] = {nx, ny, nz};
            for (int d = 0; d < 3; d++) {
                const double tmin = std::min({a[d], b[d], c[d]});
                const double tmax = std::max({a[d], b[d], c[d]});
                lo_i[d] = std::clamp(static_cast<int>(std::floor((tmin - min_pt[d]) / cell_size)), 0, dims[d] - 1);
                hi_i[d] = std::clamp(static_cast<int>(std::floor((tmax - min_pt[d]) / cell_size)), 0, dims[d] - 1);
            }
            for (int ix = lo_i[0]; ix <= hi_i[0]; ix++) {
                for (int iy = lo_i[1]; iy <= hi_i[1]; iy++) {
                    for (int iz = lo_i[2]; iz <= hi_i[2]; iz++) {
                        const size_t bid = static_cast<size_t>((ix * ny + iy) * nz + iz);
                        buckets[bid].push_back(t);
                    }
                }
            }
        }
    }

    std::pair<Point, Vector> project(const Point& query, double* out_dist = nullptr) const {

        if (tris.empty()) {
            if (out_dist) {
                *out_dist = 0.0;
            }
            return {query, Vector(0.0, 0.0, 1.0)};
        }

        const int qx = std::clamp(static_cast<int>(std::floor((query[0] - min_pt[0]) / cell_size)), 0, nx - 1);
        const int qy = std::clamp(static_cast<int>(std::floor((query[1] - min_pt[1]) / cell_size)), 0, ny - 1);
        const int qz = std::clamp(static_cast<int>(std::floor((query[2] - min_pt[2]) / cell_size)), 0, nz - 1);

        double best_d2 = std::numeric_limits<double>::infinity();
        Point best_pt = query;
        Vector best_nrm(0.0, 0.0, 1.0);

        for (int radius = 1; radius <= 3; radius++) {
            for (int ix = std::max(0, qx - radius); ix <= std::min(nx - 1, qx + radius); ix++) {
                for (int iy = std::max(0, qy - radius); iy <= std::min(ny - 1, qy + radius); iy++) {
                    for (int iz = std::max(0, qz - radius); iz <= std::min(nz - 1, qz + radius); iz++) {
                        const size_t bid = static_cast<size_t>((ix * ny + iy) * nz + iz);
                        for (const size_t t : buckets[bid]) {
                            double w0 = 0.0;
                            double w1 = 0.0;
                            double w2 = 0.0;
                            const Point cp = closest_point_on_triangle(
                                query,
                                verts[tris[t][0]],
                                verts[tris[t][1]],
                                verts[tris[t][2]],
                                w0,
                                w1,
                                w2
                            );
                            const double d2 = (cp - query).magnitude_squared();
                            if (d2 < best_d2) {
                                best_d2 = d2;
                                best_pt = cp;
                                Vector n = vnorms[tris[t][0]] * w0 + vnorms[tris[t][1]] * w1 +
                                           vnorms[tris[t][2]] * w2;
                                if (!n.normalize_self()) {
                                    n = Vector(0.0, 0.0, 1.0);
                                }
                                best_nrm = n;
                            }
                        }
                    }
                }
            }
            const double safe_bound = static_cast<double>(radius) * cell_size;
            if (best_d2 < safe_bound * safe_bound) {
                break;
            }
        }

        if (!std::isfinite(best_d2)) {
            for (size_t t = 0; t < tris.size(); t++) {
                double w0 = 0.0;
                double w1 = 0.0;
                double w2 = 0.0;
                const Point cp = closest_point_on_triangle(
                    query, verts[tris[t][0]], verts[tris[t][1]], verts[tris[t][2]], w0, w1, w2
                );
                const double d2 = (cp - query).magnitude_squared();
                if (d2 < best_d2) {
                    best_d2 = d2;
                    best_pt = cp;
                    Vector n = vnorms[tris[t][0]] * w0 + vnorms[tris[t][1]] * w1 +
                               vnorms[tris[t][2]] * w2;
                    if (!n.normalize_self()) {
                        n = Vector(0.0, 0.0, 1.0);
                    }
                    best_nrm = n;
                }
            }
        }

        if (out_dist) {
            *out_dist = std::sqrt(std::max(0.0, best_d2));
        }

        return {best_pt, best_nrm};
    }
};


void build_tangent_frame(const Vector& n, Vector& s, Vector& t) {

    if (std::abs(n[0]) > std::abs(n[1])) {
        const double inv = 1.0 / std::sqrt(std::max(1e-24, n[0] * n[0] + n[2] * n[2]));
        t = Vector(n[2] * inv, 0.0, -n[0] * inv);
    } else {
        const double inv = 1.0 / std::sqrt(std::max(1e-24, n[1] * n[1] + n[2] * n[2]));
        t = Vector(0.0, n[2] * inv, -n[1] * inv);
    }
    s = t.cross(n).normalized();
}

Plane plane_with_normal(const Point& origin, const Vector& unit_z) {

    Vector ref = (std::abs(unit_z[0]) < 0.85) ? Vector(1.0, 0.0, 0.0) : Vector(0.0, 1.0, 0.0);
    Vector x_ax = (ref - unit_z * ref.dot(unit_z)).normalized();
    Vector y_ax = unit_z.cross(x_ax).normalized();

    return Plane(origin, x_ax, y_ax);
}

/// Trims any residual intersecting block pairs along their shared planar bisector so all blocks meet flush without overlap.
void resolve_planar_block_overlaps(
    std::vector<std::shared_ptr<Element>>& elements,
    double half_gap = 0.15,
    const std::vector<Vector>* ez_ptr = nullptr
) {

    const size_t n = elements.size();
    if (n < 2) {
        return;
    }
    std::vector<Mesh> meshes(n);
    std::vector<AABB> boxes(n);
    std::vector<Point> centres(n);
    for (size_t i = 0; i < n; i++) {
        meshes[i] = elements[i]->model_geometry_mesh();
        boxes[i] = AABB::from_mesh(meshes[i]);
        const std::vector<Point> pts = meshes[i].to_vertices_and_faces().first;
        centres[i] = pts.empty() ? Point(0.0, 0.0, 0.0) : Point::centroid(pts);
    }

    std::vector<bool> dirty(n, false);
    for (size_t i = 0; i < n; i++) {
        for (size_t j = i + 1; j < n; j++) {
            if (!boxes[i].intersects(boxes[j])) {
                continue;
            }
            Mesh common;
            try {
                common = solid_boolean(meshes[i], meshes[j], SolidOperation::intersect);
            } catch (const std::exception&) {
                continue;
            }
            if (common.number_of_faces() < 4) {
                continue;
            }
            const double vol = compute_volume(common);
            if (vol <= 0.5) {
                continue;
            }
            const std::vector<Point> cpts = common.to_vertices_and_faces().first;
            if (cpts.empty()) {
                continue;
            }
            const Point cm = Point::centroid(cpts);
            // Use the wafer-thin intersection's minimum-variance PCA axis (the true shared joint normal!)
            // rather than centres[j] - centres[i] so staggered running-bond bricks never get 45-degree corner chops!
            const Plane sliver_pca = Plane::from_points_pca(cpts);
            Vector sep = sliver_pca.z_axis();
            if (ez_ptr && i < ez_ptr->size() && j < ez_ptr->size()) {
                const Vector ez_avg = ((*ez_ptr)[i] + (*ez_ptr)[j]).normalized();
                Vector tang_sep = sep - ez_avg * sep.dot(ez_avg);
                if (tang_sep.normalize_self()) {
                    sep = tang_sep;
                }
            }
            if (sep.dot(centres[j] - centres[i]) < 0.0) {
                sep = -sep;
            }
            if (!sep.normalize_self()) {
                continue;
            }
            const Mesh next_i = cut_mesh(meshes[i], {plane_with_normal(cm - sep * half_gap, -sep)});
            const Mesh next_j = cut_mesh(meshes[j], {plane_with_normal(cm + sep * half_gap, sep)});
            if (next_i.number_of_faces() >= 4 && manifold_solid(next_i) &&
                compute_volume(next_i) > 50.0) {
                meshes[i] = next_i;
                boxes[i] = AABB::from_mesh(meshes[i]);
                dirty[i] = true;
            }
            if (next_j.number_of_faces() >= 4 && manifold_solid(next_j) &&
                compute_volume(next_j) > 50.0) {
                meshes[j] = next_j;
                boxes[j] = AABB::from_mesh(meshes[j]);
                dirty[j] = true;
            }
        }
    }

    for (size_t i = 0; i < n; i++) {
        if (dirty[i]) {
            elements[i] = std::make_shared<NodeBlockElement>(meshes[i], elements[i]->name);
        }
    }
}


/// Computes angle-weighted vertex normals and barycentric vertex areas on a triangle mesh.
void compute_normals_and_areas(
    const std::vector<Point>& verts,
    const std::vector<std::array<size_t, 3>>& tris,
    std::vector<Vector>& norms,
    std::vector<double>& areas
) {

    const size_t nv = verts.size();
    norms.assign(nv, Vector(0.0, 0.0, 0.0));
    areas.assign(nv, 0.0);

    for (const std::array<size_t, 3>& tri : tris) {
        const Point& p0 = verts[tri[0]];
        const Point& p1 = verts[tri[1]];
        const Point& p2 = verts[tri[2]];
        Vector fn = (p1 - p0).cross(p2 - p0);
        const double dbl_area = fn.magnitude();
        if (dbl_area <= 1e-14) {
            continue;
        }
        fn = fn * (1.0 / dbl_area);
        const double third_area = dbl_area / 6.0;
        for (int k = 0; k < 3; k++) {
            const size_t vid = tri[static_cast<size_t>(k)];
            const Vector e1 = verts[tri[static_cast<size_t>((k + 1) % 3)]] - verts[vid];
            const Vector e2 = verts[tri[static_cast<size_t>((k + 2) % 3)]] - verts[vid];
            const double denom = std::sqrt(std::max(1e-24, e1.magnitude_squared() * e2.magnitude_squared()));
            const double cos_a = std::clamp(e1.dot(e2) / denom, -1.0, 1.0);
            const double ang = std::acos(cos_a);
            norms[vid] = norms[vid] + fn * ang;
            areas[vid] += third_area;
        }
    }

    for (size_t i = 0; i < nv; i++) {
        if (!norms[i].normalize_self()) {
            norms[i] = Vector(0.0, 0.0, 1.0);
        }
    }
}


std::pair<size_t, size_t> ordered_pair(size_t a, size_t b) {
    return (a < b) ? std::make_pair(a, b) : std::make_pair(b, a);
}


} // namespace

// ═══════════════════════════════════════════════════════════════════════════
// Calgary 2025 Dual & Variable-Thickness Shell Materialisation Helpers
// ═══════════════════════════════════════════════════════════════════════════

namespace {

/// Interpolates scalar values at (qx, qy) over 2D control points via exact Delaunay empty-circumcircle triangulation.
double interpolate_delaunay_xy(
    const std::vector<std::array<double, 3>>& ctrl_xyv,
    double qx,
    double qy
) {

    if (ctrl_xyv.empty()) {
        return 150.0;
    }
    if (ctrl_xyv.size() < 3) {
        return ctrl_xyv[0][2];
    }

    // Deduplicate close 2D control sites
    std::vector<std::array<double, 3>> sites;
    for (const std::array<double, 3>& c : ctrl_xyv) {
        bool dup = false;
        for (std::array<double, 3>& s : sites) {
            const double dx = c[0] - s[0];
            const double dy = c[1] - s[1];
            if (dx * dx + dy * dy < 25.0) {
                s[2] = 0.5 * (s[2] + c[2]);
                dup = true;
                break;
            }
        }
        if (!dup) {
            sites.push_back(c);
        }
    }

    const size_t ns = sites.size();
    for (size_t i = 0; i < ns; i++) {
        for (size_t j = i + 1; j < ns; j++) {
            for (size_t k = j + 1; k < ns; k++) {
                const double x0 = sites[i][0];
                const double y0 = sites[i][1];
                const double x1 = sites[j][0];
                const double y1 = sites[j][1];
                const double x2 = sites[k][0];
                const double y2 = sites[k][1];
                const double area2 = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0);
                if (std::abs(area2) <= 1e-3) {
                    continue;
                }

                // Barycentric coordinates of (qx, qy)
                const double inv = 1.0 / area2;
                const double b1 = ((qx - x0) * (y2 - y0) - (x2 - x0) * (qy - y0)) * inv;
                const double b2 = ((x1 - x0) * (qy - y0) - (qx - x0) * (y1 - y0)) * inv;
                const double b0 = 1.0 - b1 - b2;
                if (b0 < -1e-6 || b1 < -1e-6 || b2 < -1e-6) {
                    continue;
                }

                // Check empty circumcircle property for exact Delaunay triangle (i, j, k)
                const double d = 2.0 * (x0 * (y1 - y2) + x1 * (y2 - y0) + x2 * (y0 - y1));
                if (std::abs(d) <= 1e-6) {
                    continue;
                }
                const double r0 = x0 * x0 + y0 * y0;
                const double r1 = x1 * x1 + y1 * y1;
                const double r2 = x2 * x2 + y2 * y2;
                const double ux = (r0 * (y1 - y2) + r1 * (y2 - y0) + r2 * (y0 - y1)) / d;
                const double uy = (r0 * (x2 - x1) + r1 * (x0 - x2) + r2 * (x1 - x0)) / d;
                const double rad2 = (x0 - ux) * (x0 - ux) + (y0 - uy) * (y0 - uy);

                bool empty_circle = true;
                for (size_t m = 0; m < ns; m++) {
                    if (m == i || m == j || m == k) {
                        continue;
                    }
                    const double dm2 =
                        (sites[m][0] - ux) * (sites[m][0] - ux) + (sites[m][1] - uy) * (sites[m][1] - uy);
                    if (dm2 < rad2 - 1e-3) {
                        empty_circle = false;
                        break;
                    }
                }
                if (empty_circle) {
                    return b0 * sites[i][2] + b1 * sites[j][2] + b2 * sites[k][2];
                }
            }
        }
    }

    // Smooth inverse-distance fallback for boundary points slightly outside the 2D convex hull
    std::vector<std::pair<double, double>> near_vals;
    for (const std::array<double, 3>& s : sites) {
        const double dx = qx - s[0];
        const double dy = qy - s[1];
        const double d2 = dx * dx + dy * dy;
        if (d2 < 1e-6) {
            return s[2];
        }
        near_vals.emplace_back(d2, s[2]);
    }
    std::sort(near_vals.begin(), near_vals.end());
    const size_t k_use = std::min<size_t>(3, near_vals.size());
    double wsum = 0.0;
    double vsum = 0.0;
    for (size_t i = 0; i < k_use; i++) {
        const double w = 1.0 / near_vals[i].first;
        wsum += w;
        vsum += w * near_vals[i].second;
    }

    return (wsum > 0.0) ? (vsum / wsum) : sites[0][2];
}

/// Boundary-preserving isotropic triangle remeshing (Calgary2025 002_remesh_compas.py).
void remesh_preserve_boundary(
    std::vector<Point>& verts,
    std::vector<std::array<size_t, 3>>& tris,
    const std::vector<bool>& fixed_bnd,
    const SurfaceProjector& projector,
    double target_edge,
    int iterations
) {

    std::vector<bool> is_bnd = fixed_bnd;
    const double split_sq = (1.33 * target_edge) * (1.33 * target_edge);
    const double col_sq = (0.76 * target_edge) * (0.76 * target_edge);
    const double max_after_col_sq = (1.55 * target_edge) * (1.55 * target_edge);

    for (int iter = 0; iter < iterations; iter++) {
        // 1. Split interior edges longer than 4/3 * target_edge
        {
            std::map<std::pair<size_t, size_t>, int> uses;
            for (const std::array<size_t, 3>& t : tris) {
                for (size_t k = 0; k < 3; k++) {
                    uses[ordered_pair(t[k], t[(k + 1) % 3])]++;
                }
            }
            std::map<std::pair<size_t, size_t>, size_t> edge_mid;
            for (const std::pair<const std::pair<size_t, size_t>, int>& kv : uses) {
                if (kv.second != 2) {
                    continue;
                }
                const size_t u = kv.first.first;
                const size_t v = kv.first.second;
                if ((verts[u] - verts[v]).magnitude_squared() > split_sq) {
                    const Point mid = projector.project(Point::mid_point(verts[u], verts[v])).first;
                    edge_mid[kv.first] = verts.size();
                    verts.push_back(mid);
                    is_bnd.push_back(false);
                }
            }
            if (!edge_mid.empty()) {
                std::vector<std::array<size_t, 3>> next_tris;
                next_tris.reserve(tris.size() * 2);
                for (const std::array<size_t, 3>& t : tris) {
                    std::array<int, 3> mids = {-1, -1, -1};
                    int sc = 0;
                    for (size_t k = 0; k < 3; k++) {
                        const std::map<std::pair<size_t, size_t>, size_t>::const_iterator it =
                            edge_mid.find(ordered_pair(t[k], t[(k + 1) % 3]));
                        if (it != edge_mid.end()) {
                            mids[k] = static_cast<int>(it->second);
                            sc++;
                        }
                    }
                    if (sc == 0) {
                        next_tris.push_back(t);
                    } else if (sc == 3) {
                        const size_t m0 = static_cast<size_t>(mids[0]);
                        const size_t m1 = static_cast<size_t>(mids[1]);
                        const size_t m2 = static_cast<size_t>(mids[2]);
                        next_tris.push_back({t[0], m0, m2});
                        next_tris.push_back({m0, t[1], m1});
                        next_tris.push_back({m2, m1, t[2]});
                        next_tris.push_back({m0, m1, m2});
                    } else if (sc == 1) {
                        size_t sk = 0;
                        for (size_t k = 0; k < 3; k++) {
                            if (mids[k] >= 0) {
                                sk = k;
                            }
                        }
                        const size_t m = static_cast<size_t>(mids[sk]);
                        next_tris.push_back({t[sk], m, t[(sk + 2) % 3]});
                        next_tris.push_back({m, t[(sk + 1) % 3], t[(sk + 2) % 3]});
                    } else {
                        size_t uk = 0;
                        for (size_t k = 0; k < 3; k++) {
                            if (mids[k] < 0) {
                                uk = k;
                            }
                        }
                        const size_t v0 = t[uk];
                        const size_t v1 = t[(uk + 1) % 3];
                        const size_t v2 = t[(uk + 2) % 3];
                        const size_t m1 = static_cast<size_t>(mids[(uk + 1) % 3]);
                        const size_t m2 = static_cast<size_t>(mids[(uk + 2) % 3]);
                        next_tris.push_back({v2, m2, m1});
                        if (verts[v0].distance(verts[m1]) <= verts[v1].distance(verts[m2])) {
                            next_tris.push_back({v0, v1, m1});
                            next_tris.push_back({v0, m1, m2});
                        } else {
                            next_tris.push_back({v0, v1, m2});
                            next_tris.push_back({v1, m1, m2});
                        }
                    }
                }
                tris = std::move(next_tris);
            }
        }

        // 2. Collapse interior edges shorter than 0.76 * target_edge (preserving fixed boundary vertices)
        {
            std::vector<std::set<size_t>> v_adj(verts.size());
            std::vector<std::vector<size_t>> v_tris(verts.size());
            for (size_t ti = 0; ti < tris.size(); ti++) {
                for (size_t k = 0; k < 3; k++) {
                    const size_t a = tris[ti][k];
                    const size_t b = tris[ti][(k + 1) % 3];
                    v_adj[a].insert(b);
                    v_adj[b].insert(a);
                    v_tris[a].push_back(ti);
                }
            }
            std::vector<bool> v_locked(verts.size(), false);
            std::vector<bool> t_dead(tris.size(), false);

            for (size_t ti = 0; ti < tris.size(); ti++) {
                if (t_dead[ti]) {
                    continue;
                }
                for (size_t k = 0; k < 3; k++) {
                    size_t u = tris[ti][k];
                    size_t v = tris[ti][(k + 1) % 3];
                    if (v_locked[u] || v_locked[v] || (is_bnd[u] && is_bnd[v])) {
                        continue;
                    }
                    if ((verts[u] - verts[v]).magnitude_squared() >= col_sq) {
                        continue;
                    }
                    if (is_bnd[u]) {
                        std::swap(u, v);
                    }
                    // Check link condition: common neighbors of u and v == 2
                    size_t common = 0;
                    for (const size_t nb : v_adj[u]) {
                        if (v_adj[v].count(nb)) {
                            common++;
                        }
                    }
                    if (common != 2) {
                        continue;
                    }
                    const Point target_p =
                        is_bnd[v] ? verts[v] : projector.project(Point::mid_point(verts[u], verts[v])).first;

                    bool valid_col = true;
                    for (const size_t inc_t : v_tris[u]) {
                        if (t_dead[inc_t]) {
                            continue;
                        }
                        const std::array<size_t, 3>& ct = tris[inc_t];
                        if (ct[0] == v || ct[1] == v || ct[2] == v) {
                            continue;
                        }
                        std::array<size_t, 3> n_ids = ct;
                        for (size_t m = 0; m < 3; m++) {
                            if (n_ids[m] == u) {
                                n_ids[m] = v;
                            }
                        }
                        if (is_bnd[n_ids[0]] && is_bnd[n_ids[1]] && is_bnd[n_ids[2]]) {
                            valid_col = false;
                            break;
                        }
                        std::array<Point, 3> np = {verts[ct[0]], verts[ct[1]], verts[ct[2]]};
                        for (size_t m = 0; m < 3; m++) {
                            if (ct[m] == u) {
                                np[m] = target_p;
                            }
                        }
                        const Vector old_n =
                            (verts[ct[1]] - verts[ct[0]]).cross(verts[ct[2]] - verts[ct[0]]).normalized();
                        Vector new_n = (np[1] - np[0]).cross(np[2] - np[0]);
                        if (!new_n.normalize_self() || new_n.dot(old_n) < 0.45) {
                            valid_col = false;
                            break;
                        }
                        for (size_t m = 0; m < 3; m++) {
                            if ((np[m] - np[(m + 1) % 3]).magnitude_squared() > max_after_col_sq) {
                                valid_col = false;
                                break;
                            }
                        }
                        if (!valid_col) {
                            break;
                        }
                    }
                    if (!valid_col) {
                        continue;
                    }

                    verts[v] = target_p;
                    v_locked[u] = true;
                    v_locked[v] = true;
                    for (const size_t nb : v_adj[u]) {
                        v_locked[nb] = true;
                    }
                    for (const size_t inc_t : v_tris[u]) {
                        if (t_dead[inc_t]) {
                            continue;
                        }
                        std::array<size_t, 3>& ct = tris[inc_t];
                        if (ct[0] == v || ct[1] == v || ct[2] == v) {
                            t_dead[inc_t] = true;
                        } else {
                            for (size_t m = 0; m < 3; m++) {
                                if (ct[m] == u) {
                                    ct[m] = v;
                                }
                            }
                        }
                    }
                    break;
                }
            }

            std::vector<std::array<size_t, 3>> kept_tris;
            for (size_t ti = 0; ti < tris.size(); ti++) {
                if (!t_dead[ti]) {
                    kept_tris.push_back(tris[ti]);
                }
            }
            tris = std::move(kept_tris);
        }

        // 3. Valence-regularizing edge flips (push interior valences toward 6, boundary toward 4)
        for (int fpass = 0; fpass < 4; fpass++) {
            std::map<std::pair<size_t, size_t>, std::vector<std::pair<size_t, size_t>>> edge_inc;
            std::vector<std::set<size_t>> v_adj(verts.size());
            for (size_t ti = 0; ti < tris.size(); ti++) {
                for (size_t k = 0; k < 3; k++) {
                    const size_t a = tris[ti][k];
                    const size_t b = tris[ti][(k + 1) % 3];
                    edge_inc[ordered_pair(a, b)].emplace_back(ti, k);
                    v_adj[a].insert(b);
                    v_adj[b].insert(a);
                }
            }
            std::vector<bool> t_touched(tris.size(), false);
            for (const std::pair<const std::pair<size_t, size_t>, std::vector<std::pair<size_t, size_t>>>& kv :
                 edge_inc) {
                if (kv.second.size() != 2) {
                    continue;
                }
                const size_t t0 = kv.second[0].first;
                const size_t k0 = kv.second[0].second;
                const size_t t1 = kv.second[1].first;
                const size_t k1 = kv.second[1].second;
                if (t_touched[t0] || t_touched[t1]) {
                    continue;
                }
                const size_t u = tris[t0][k0];
                const size_t v = tris[t0][(k0 + 1) % 3];
                const size_t a = tris[t0][(k0 + 2) % 3];
                const size_t b = tris[t1][(k1 + 2) % 3];
                if (a == b || tris[t1][k1] != v || tris[t1][(k1 + 1) % 3] != u || v_adj[a].count(b)) {
                    continue;
                }
                if ((is_bnd[a] && is_bnd[b] && is_bnd[u]) || (is_bnd[b] && is_bnd[a] && is_bnd[v])) {
                    continue;
                }

                const int du = static_cast<int>(v_adj[u].size()) - (is_bnd[u] ? 4 : 6);
                const int dv = static_cast<int>(v_adj[v].size()) - (is_bnd[v] ? 4 : 6);
                const int da = static_cast<int>(v_adj[a].size()) - (is_bnd[a] ? 4 : 6);
                const int db = static_cast<int>(v_adj[b].size()) - (is_bnd[b] ? 4 : 6);
                const int before = du * du + dv * dv + da * da + db * db;
                const int after =
                    (du - 1) * (du - 1) + (dv - 1) * (dv - 1) + (da + 1) * (da + 1) + (db + 1) * (db + 1);
                if (after >= before) {
                    continue;
                }

                const Vector n0_old = (verts[v] - verts[u]).cross(verts[a] - verts[u]).normalized();
                const Vector n1_old = (verts[u] - verts[v]).cross(verts[b] - verts[v]).normalized();
                const Vector n_ref = (n0_old + n1_old).normalized();
                Vector n0_new = (verts[b] - verts[a]).cross(verts[u] - verts[a]);
                Vector n1_new = (verts[a] - verts[b]).cross(verts[v] - verts[b]);
                if (!n0_new.normalize_self() || !n1_new.normalize_self()) {
                    continue;
                }
                if (n0_new.dot(n_ref) < 0.65 || n1_new.dot(n_ref) < 0.65) {
                    continue;
                }

                tris[t0] = {a, b, u};
                tris[t1] = {b, a, v};
                t_touched[t0] = true;
                t_touched[t1] = true;
                v_adj[u].erase(v);
                v_adj[v].erase(u);
                v_adj[a].insert(b);
                v_adj[b].insert(a);
            }
        }

        // 4. Tangential smoothing + exact projection onto base thrust shell
        {
            std::vector<std::set<size_t>> v_adj(verts.size());
            for (const std::array<size_t, 3>& t : tris) {
                for (size_t k = 0; k < 3; k++) {
                    v_adj[t[k]].insert(t[(k + 1) % 3]);
                    v_adj[t[(k + 1) % 3]].insert(t[k]);
                }
            }
            std::vector<Point> next_v = verts;
            for (size_t i = 0; i < verts.size(); i++) {
                if (is_bnd[i] || v_adj[i].empty()) {
                    continue;
                }
                Vector avg(0.0, 0.0, 0.0);
                for (const size_t nb : v_adj[i]) {
                    avg = avg + Vector(verts[nb][0], verts[nb][1], verts[nb][2]);
                }
                avg = avg * (1.0 / static_cast<double>(v_adj[i].size()));
                const Point c(avg[0], avg[1], avg[2]);
                const Vector nrm = projector.project(verts[i]).second;
                Vector tang = (c - verts[i]) - nrm * (c - verts[i]).dot(nrm);
                next_v[i] = projector.project(verts[i] + tang * 0.45).first;
            }
            verts = std::move(next_v);
        }
    }

    // Compact referenced vertices only
    std::vector<int> remap(verts.size(), -1);
    std::vector<Point> compact_v;
    for (const std::array<size_t, 3>& t : tris) {
        for (const size_t vid : t) {
            if (remap[vid] < 0) {
                remap[vid] = static_cast<int>(compact_v.size());
                compact_v.push_back(verts[vid]);
            }
        }
    }
    for (std::array<size_t, 3>& t : tris) {
        for (size_t k = 0; k < 3; k++) {
            t[k] = static_cast<size_t>(remap[t[k]]);
        }
    }
    verts = std::move(compact_v);
}

} // namespace

// ═══════════════════════════════════════════════════════════════════════════
// CalgaryVaultGuide Presets
// ═══════════════════════════════════════════════════════════════════════════

Mesh CalgaryVaultGuide::calgary_shell() {

    const std::filesystem::path path =
        config::session_data_dir() / "templates" / "calgary_shell_mesh.json";
    if (std::filesystem::exists(path)) {
        return Mesh::file_json_load(path.string());
    }

    const SurfaceDivision div({saddle_vault_surface(9455.0, 11174.0, 3000.0, 1500.0)}, 900.0, 900.0);

    return div.quads();
}

CalgaryVaultGuide CalgaryVaultGuide::variable_thickness_blocks() {

    CalgaryVaultGuide guide;
    guide.shell = calgary_shell();
    guide.remesh_iterations = 35;
    guide.lower_pier_thickness = 300.0;
    guide.upper_pier_thickness = 200.0;
    guide.arch_midspan_thickness = 150.0;
    guide.crown_thickness = 100.0;
    guide.chamfer_offset = 0.0;
    guide.bevel_degrees = 0.0;
    guide.smooth_arch_borders = true;
    guide.flatten_intrados = true;
    guide.planar_sides = true;
    guide.trim_supports = false;

    return guide;
}

CalgaryVaultGuide CalgaryVaultGuide::chamfered_blocks() {

    CalgaryVaultGuide guide = variable_thickness_blocks();
    guide.chamfer_max_angle_deg = 145.0;
    guide.chamfer_offset = 22.0;

    return guide;
}

CalgaryVaultGuide CalgaryVaultGuide::interlocking_bevel_blocks() {

    CalgaryVaultGuide guide = variable_thickness_blocks();
    guide.chamfer_max_angle_deg = 145.0;
    guide.chamfer_offset = 0.0;
    guide.bevel_degrees = 11.0;
    guide.flatten_intrados = true;

    return guide;
}

// ═══════════════════════════════════════════════════════════════════════════
// Calgary 2025 Dualization, NURBS Arch Smoothing & Variable-Thickness Blocks
// ═══════════════════════════════════════════════════════════════════════════

Mesh calgary_dual_mesh(
    const CalgaryVaultGuide& guide,
    std::vector<double>* out_vertex_thickness,
    std::set<std::pair<size_t, size_t>>* out_support_edges
) {

    const std::pair<std::vector<Point>, std::vector<std::vector<size_t>>> raw_vf =
        guide.shell.to_vertices_and_faces();
    if (raw_vf.first.empty() || raw_vf.second.empty()) {
        return Mesh();
    }

    // Compute average edge length of input shell (002_remesh_compas.py line 42)
    std::set<std::pair<size_t, size_t>> raw_edges;
    double edge_len_sum = 0.0;
    for (const std::vector<size_t>& f : raw_vf.second) {
        for (size_t k = 0; k < f.size(); k++) {
            const std::pair<size_t, size_t> e = ordered_pair(f[k], f[(k + 1) % f.size()]);
            if (raw_edges.insert(e).second) {
                edge_len_sum += raw_vf.first[e.first].distance(raw_vf.first[e.second]);
            }
        }
    }
    const double mean_input_edge =
        raw_edges.empty() ? 880.0 : (edge_len_sum / static_cast<double>(raw_edges.size()));
    const double target_len = (guide.target_edge > 1.0) ? guide.target_edge : mean_input_edge;

    // Weld shell vertices and triangulate quads without creating 3-boundary-vertex ear slivers at pier corners!
    std::vector<Point> orig_verts;
    std::vector<size_t> raw_to_weld(raw_vf.first.size(), 0);
    for (size_t i = 0; i < raw_vf.first.size(); i++) {
        size_t found = orig_verts.size();
        for (size_t j = 0; j < orig_verts.size(); j++) {
            if ((orig_verts[j] - raw_vf.first[i]).magnitude_squared() <= 1e-4) {
                found = j;
                break;
            }
        }
        if (found == orig_verts.size()) {
            orig_verts.push_back(raw_vf.first[i]);
        }
        raw_to_weld[i] = found;
    }

    std::map<std::pair<size_t, size_t>, int> quad_undir;
    for (const std::vector<size_t>& f : raw_vf.second) {
        for (size_t k = 0; k < f.size(); k++) {
            quad_undir[ordered_pair(raw_to_weld[f[k]], raw_to_weld[f[(k + 1) % f.size()]])]++;
        }
    }
    std::vector<bool> w_is_bnd(orig_verts.size(), false);
    for (const std::pair<const std::pair<size_t, size_t>, int>& kv : quad_undir) {
        if (kv.second == 1) {
            w_is_bnd[kv.first.first] = true;
            w_is_bnd[kv.first.second] = true;
        }
    }

    std::vector<std::array<size_t, 3>> orig_tris;
    for (const std::vector<size_t>& f : raw_vf.second) {
        std::vector<size_t> wf;
        for (const size_t idx : f) {
            const size_t m = raw_to_weld[idx];
            if (wf.empty() || wf.back() != m) {
                wf.push_back(m);
            }
        }
        if (wf.size() >= 2 && wf.front() == wf.back()) {
            wf.pop_back();
        }
        if (wf.size() == 3) {
            orig_tris.push_back({wf[0], wf[1], wf[2]});
        } else if (wf.size() == 4) {
            const bool ear_02 = (w_is_bnd[wf[0]] && w_is_bnd[wf[1]] && w_is_bnd[wf[2]]) ||
                                (w_is_bnd[wf[0]] && w_is_bnd[wf[2]] && w_is_bnd[wf[3]]);
            const bool ear_13 = (w_is_bnd[wf[1]] && w_is_bnd[wf[2]] && w_is_bnd[wf[3]]) ||
                                (w_is_bnd[wf[1]] && w_is_bnd[wf[3]] && w_is_bnd[wf[0]]);
            const double d02 = orig_verts[wf[0]].distance(orig_verts[wf[2]]) + (ear_02 ? 1e9 : 0.0);
            const double d13 = orig_verts[wf[1]].distance(orig_verts[wf[3]]) + (ear_13 ? 1e9 : 0.0);
            if (d02 <= d13) {
                orig_tris.push_back({wf[0], wf[1], wf[2]});
                orig_tris.push_back({wf[0], wf[2], wf[3]});
            } else {
                orig_tris.push_back({wf[0], wf[1], wf[3]});
                orig_tris.push_back({wf[1], wf[2], wf[3]});
            }
        } else if (wf.size() > 4) {
            for (size_t k = 1; k + 1 < wf.size(); k++) {
                orig_tris.push_back({wf[0], wf[k], wf[k + 1]});
            }
        }
    }
    if (orig_verts.empty() || orig_tris.empty()) {
        return Mesh();
    }

    // Orient all triangles upward (+Z) consistently
    for (std::array<size_t, 3>& t : orig_tris) {
        const Vector fn = (orig_verts[t[1]] - orig_verts[t[0]]).cross(orig_verts[t[2]] - orig_verts[t[0]]);
        if (fn[2] < 0.0) {
            std::swap(t[1], t[2]);
        }
    }
    std::vector<Vector> orig_norms;
    std::vector<double> orig_areas;
    compute_normals_and_areas(orig_verts, orig_tris, orig_norms, orig_areas);

    SurfaceProjector projector;
    projector.build(orig_verts, orig_norms, orig_tris);

    // Identify naked boundary vertices and the 8 sharp pier corners on the original boundary
    std::map<std::pair<size_t, size_t>, int> o_he;
    for (size_t ti = 0; ti < orig_tris.size(); ti++) {
        for (size_t k = 0; k < 3; k++) {
            o_he[{orig_tris[ti][k], orig_tris[ti][(k + 1) % 3]}] = static_cast<int>(ti * 3 + k);
        }
    }
    std::vector<bool> orig_bnd(orig_verts.size(), false);
    std::vector<Vector> b_in(orig_verts.size(), Vector(0.0, 0.0, 0.0));
    std::vector<Vector> b_out(orig_verts.size(), Vector(0.0, 0.0, 0.0));
    for (size_t ti = 0; ti < orig_tris.size(); ti++) {
        for (size_t k = 0; k < 3; k++) {
            const size_t u = orig_tris[ti][k];
            const size_t v = orig_tris[ti][(k + 1) % 3];
            if (!o_he.count({v, u})) {
                orig_bnd[u] = true;
                orig_bnd[v] = true;
                Vector d = orig_verts[v] - orig_verts[u];
                if (d.normalize_self()) {
                    b_out[u] = d;
                    b_in[v] = d;
                }
            }
        }
    }

    std::vector<Point> sharp_corner_pts;
    for (size_t v = 0; v < orig_verts.size(); v++) {
        if (orig_bnd[v] && b_in[v].magnitude_squared() > 0.5 && b_out[v].magnitude_squared() > 0.5) {
            if (b_in[v].dot(b_out[v]) < 0.866) {
                sharp_corner_pts.push_back(orig_verts[v]);
            }
        }
    }

    // 1. Boundary-preserving isotropic triangle remeshing (002_remesh_compas.py)
    std::vector<Point> r_verts = orig_verts;
    std::vector<std::array<size_t, 3>> r_tris = orig_tris;
    remesh_preserve_boundary(r_verts, r_tris, orig_bnd, projector, target_len, guide.remesh_iterations);

    // Build halfedge table on remeshed triangle mesh
    const size_t nv = r_verts.size();
    const size_t nf = r_tris.size();
    std::map<std::pair<size_t, size_t>, int> he_map;
    for (size_t f = 0; f < nf; f++) {
        for (size_t k = 0; k < 3; k++) {
            he_map[{r_tris[f][k], r_tris[f][(k + 1) % 3]}] = static_cast<int>(f * 3 + k);
        }
    }
    std::vector<int> e2e(nf * 3, -1);
    std::vector<int> bnd_out_he(nv, -1);
    std::vector<bool> r_bnd_v(nv, false);
    for (size_t f = 0; f < nf; f++) {
        for (size_t k = 0; k < 3; k++) {
            const size_t u = r_tris[f][k];
            const size_t v = r_tris[f][(k + 1) % 3];
            const std::map<std::pair<size_t, size_t>, int>::const_iterator it = he_map.find({v, u});
            if (it != he_map.end()) {
                e2e[f * 3 + k] = it->second;
            } else {
                r_bnd_v[u] = true;
                r_bnd_v[v] = true;
                bnd_out_he[u] = static_cast<int>(f * 3 + k);
            }
        }
    }

    std::vector<bool> r_is_corner(nv, false);
    for (size_t v = 0; v < nv; v++) {
        if (!r_bnd_v[v]) {
            continue;
        }
        for (const Point& cp : sharp_corner_pts) {
            if (r_verts[v].distance(cp) < 1e-1) {
                r_is_corner[v] = true;
                break;
            }
        }
    }

    // 2. Boundary-inclusive trivalent dual mesh with 2-valent arch vertices collapsed (003 + 004 + 005)
    std::vector<Point> dual_pts(nf);
    std::vector<bool> dual_is_corner(nf, false);
    for (size_t f = 0; f < nf; f++) {
        const Point c(
            (r_verts[r_tris[f][0]][0] + r_verts[r_tris[f][1]][0] + r_verts[r_tris[f][2]][0]) / 3.0,
            (r_verts[r_tris[f][0]][1] + r_verts[r_tris[f][1]][1] + r_verts[r_tris[f][2]][1]) / 3.0,
            (r_verts[r_tris[f][0]][2] + r_verts[r_tris[f][1]][2] + r_verts[r_tris[f][2]][2]) / 3.0
        );
        dual_pts[f] = projector.project(c).first;
    }

    std::map<int, size_t> he_to_dual_v;
    for (size_t f = 0; f < nf; f++) {
        for (size_t k = 0; k < 3; k++) {
            const int he = static_cast<int>(f * 3 + k);
            if (e2e[static_cast<size_t>(he)] < 0) {
                he_to_dual_v[he] = dual_pts.size();
                dual_pts.push_back(Point::mid_point(r_verts[r_tris[f][k]], r_verts[r_tris[f][(k + 1) % 3]]));
                dual_is_corner.push_back(false);
            }
        }
    }

    std::map<size_t, size_t> corner_to_dual_v;
    for (size_t v = 0; v < nv; v++) {
        if (r_is_corner[v]) {
            corner_to_dual_v[v] = dual_pts.size();
            dual_pts.push_back(r_verts[v]);
            dual_is_corner.push_back(true);
        }
    }

    std::vector<int> sample_corner(nv, -1);
    for (size_t f = 0; f < nf; f++) {
        for (size_t k = 0; k < 3; k++) {
            sample_corner[r_tris[f][k]] = static_cast<int>(f * 3 + k);
        }
    }

    std::vector<std::vector<size_t>> dual_faces;
    for (size_t v = 0; v < nv; v++) {
        if (sample_corner[v] < 0) {
            continue;
        }
        if (!r_bnd_v[v]) {
            const int start_c = sample_corner[v];
            int cur_c = start_c;
            std::vector<size_t> ring;
            bool closed = false;
            for (int step = 0; step < 64; step++) {
                const size_t f = static_cast<size_t>(cur_c / 3);
                const size_t k = static_cast<size_t>(cur_c % 3);
                ring.push_back(f);
                const int twin = e2e[f * 3 + (k + 2) % 3];
                if (twin < 0) {
                    break;
                }
                cur_c = twin;
                if (cur_c == start_c) {
                    closed = true;
                    break;
                }
            }
            if (closed && ring.size() >= 3) {
                dual_faces.push_back(ring);
            }
        } else if (bnd_out_he[v] >= 0) {
            const int start_he = bnd_out_he[v];
            std::vector<size_t> ring;
            if (r_is_corner[v]) {
                ring.push_back(corner_to_dual_v[v]);
            }
            ring.push_back(he_to_dual_v[start_he]);

            int cur_c = start_he;
            int end_in_he = -1;
            for (int step = 0; step < 64; step++) {
                const size_t f = static_cast<size_t>(cur_c / 3);
                const size_t k = static_cast<size_t>(cur_c % 3);
                ring.push_back(f);
                const int he_in = static_cast<int>(f * 3 + (k + 2) % 3);
                const int twin = e2e[static_cast<size_t>(he_in)];
                if (twin < 0) {
                    end_in_he = he_in;
                    break;
                }
                cur_c = twin;
            }
            if (end_in_he >= 0 && he_to_dual_v.count(end_in_he)) {
                ring.push_back(he_to_dual_v[end_in_he]);
            }
            if (ring.size() >= 3) {
                dual_faces.push_back(ring);
            }
        }
    }

    // 2.5 Collapse non-corner 4-sided boundary quads along boundary + opposite interior edge (007_dual_edge_collapse.py)
    for (int col_pass = 0; col_pass < 8; col_pass++) {
        std::map<std::pair<size_t, size_t>, int> he_cnt;
        for (const std::vector<size_t>& df : dual_faces) {
            const size_t m = df.size();
            for (size_t k = 0; k < m; k++) {
                he_cnt[{df[k], df[(k + 1) % m]}]++;
            }
        }
        std::set<size_t> bnd_vs;
        for (const std::pair<const std::pair<size_t, size_t>, int>& kv : he_cnt) {
            if (!he_cnt.count({kv.first.second, kv.first.first})) {
                bnd_vs.insert(kv.first.first);
                bnd_vs.insert(kv.first.second);
            }
        }

        bool collapsed_quad = false;
        for (size_t fi = 0; fi < dual_faces.size(); fi++) {
            const std::vector<size_t>& df = dual_faces[fi];
            if (df.size() != 4) {
                continue;
            }
            size_t kb = 4;
            size_t bnd_edge_count = 0;
            for (size_t k = 0; k < 4; k++) {
                if (!he_cnt.count({df[(k + 1) % 4], df[k]})) {
                    kb = k;
                    bnd_edge_count++;
                }
            }
            if (bnd_edge_count != 1 || kb >= 4) {
                continue;
            }
            const size_t u = df[kb];
            const size_t v = df[(kb + 1) % 4];
            const size_t vv = df[(kb + 2) % 4];
            const size_t uu = df[(kb + 3) % 4];
            if (dual_is_corner[u] || dual_is_corner[v] || bnd_vs.count(vv) || bnd_vs.count(uu)) {
                continue;
            }

            dual_pts[u] = Point::mid_point(dual_pts[u], dual_pts[v]);
            dual_pts[uu] = projector.project(Point::mid_point(dual_pts[uu], dual_pts[vv])).first;
            dual_faces.erase(dual_faces.begin() + static_cast<std::ptrdiff_t>(fi));

            std::vector<std::vector<size_t>> updated_faces;
            for (const std::vector<size_t>& of : dual_faces) {
                std::vector<size_t> nf_ring;
                for (const size_t vid : of) {
                    size_t mv = vid;
                    if (mv == v) {
                        mv = u;
                    } else if (mv == vv) {
                        mv = uu;
                    }
                    if (nf_ring.empty() || nf_ring.back() != mv) {
                        nf_ring.push_back(mv);
                    }
                }
                while (nf_ring.size() >= 2 && nf_ring.front() == nf_ring.back()) {
                    nf_ring.pop_back();
                }
                if (nf_ring.size() >= 3) {
                    updated_faces.push_back(std::move(nf_ring));
                }
            }
            dual_faces = std::move(updated_faces);
            collapsed_quad = true;
            break;
        }
        if (!collapsed_quad) {
            break;
        }
    }

    // Compact unreferenced dual vertices after 4-gon boundary collapses
    {
        std::vector<int> v_remap(dual_pts.size(), -1);
        std::vector<Point> c_pts;
        std::vector<bool> c_corner;
        for (const std::vector<size_t>& df : dual_faces) {
            for (const size_t vid : df) {
                if (v_remap[vid] < 0) {
                    v_remap[vid] = static_cast<int>(c_pts.size());
                    c_pts.push_back(dual_pts[vid]);
                    c_corner.push_back(dual_is_corner[vid]);
                }
            }
        }
        for (std::vector<size_t>& df : dual_faces) {
            for (size_t& vid : df) {
                vid = static_cast<size_t>(v_remap[vid]);
            }
        }
        dual_pts = std::move(c_pts);
        dual_is_corner = std::move(c_corner);
    }

    // 2.75 Collapse short interior dual sliver edges (< 0.24 * target_len) & relax interior dual vertices tangentially
    for (int sc_pass = 0; sc_pass < 12 && dual_faces.size() > 96; sc_pass++) {
        std::map<std::pair<size_t, size_t>, int> he_cnt;
        for (const std::vector<size_t>& df : dual_faces) {
            const size_t m = df.size();
            for (size_t k = 0; k < m; k++) {
                he_cnt[{df[k], df[(k + 1) % m]}]++;
            }
        }
        std::set<size_t> bnd_vs;
        for (const std::pair<const std::pair<size_t, size_t>, int>& kv : he_cnt) {
            if (!he_cnt.count({kv.first.second, kv.first.first})) {
                bnd_vs.insert(kv.first.first);
                bnd_vs.insert(kv.first.second);
            }
        }
        double best_len = 0.24 * target_len;
        size_t best_u = dual_pts.size();
        size_t best_w = dual_pts.size();
        for (const std::pair<const std::pair<size_t, size_t>, int>& kv : he_cnt) {
            const size_t u = kv.first.first;
            const size_t w = kv.first.second;
            if (u >= w || bnd_vs.count(u) || bnd_vs.count(w)) {
                continue;
            }
            bool creates_deg2_face = false;
            for (const std::vector<size_t>& df : dual_faces) {
                if (df.size() <= 4) {
                    const bool has_u = std::find(df.begin(), df.end(), u) != df.end();
                    const bool has_w = std::find(df.begin(), df.end(), w) != df.end();
                    if (has_u && has_w && df.size() <= 3) {
                        creates_deg2_face = true;
                        break;
                    }
                }
            }
            if (creates_deg2_face) {
                continue;
            }
            const double el = dual_pts[u].distance(dual_pts[w]);
            if (el < best_len) {
                best_len = el;
                best_u = u;
                best_w = w;
            }
        }
        if (best_u >= dual_pts.size()) {
            break;
        }
        dual_pts[best_u] = projector.project(Point::mid_point(dual_pts[best_u], dual_pts[best_w])).first;
        std::vector<std::vector<size_t>> next_faces;
        for (const std::vector<size_t>& df : dual_faces) {
            std::vector<size_t> nf_ring;
            for (const size_t vid : df) {
                const size_t mv = (vid == best_w) ? best_u : vid;
                if (nf_ring.empty() || nf_ring.back() != mv) {
                    nf_ring.push_back(mv);
                }
            }
            while (nf_ring.size() >= 2 && nf_ring.front() == nf_ring.back()) {
                nf_ring.pop_back();
            }
            if (nf_ring.size() >= 3) {
                next_faces.push_back(std::move(nf_ring));
            }
        }
        dual_faces = std::move(next_faces);
    }

    // Re-compact dual vertices after sliver collapses
    {
        std::vector<int> v_remap(dual_pts.size(), -1);
        std::vector<Point> c_pts;
        std::vector<bool> c_corner;
        for (const std::vector<size_t>& df : dual_faces) {
            for (const size_t vid : df) {
                if (v_remap[vid] < 0) {
                    v_remap[vid] = static_cast<int>(c_pts.size());
                    c_pts.push_back(dual_pts[vid]);
                    c_corner.push_back(dual_is_corner[vid]);
                }
            }
        }
        for (std::vector<size_t>& df : dual_faces) {
            for (size_t& vid : df) {
                vid = static_cast<size_t>(v_remap[vid]);
            }
        }
        dual_pts = std::move(c_pts);
        dual_is_corner = std::move(c_corner);
    }

    // 3. Break dual boundary at the 8 corner vertices, smooth arch & pier borders via NurbsCurve (006), & tag supports (008)
    std::map<std::pair<size_t, size_t>, int> d_he_uses;
    std::vector<std::set<size_t>> d_adj(dual_pts.size());
    for (const std::vector<size_t>& df : dual_faces) {
        const size_t m = df.size();
        for (size_t k = 0; k < m; k++) {
            const size_t u = df[k];
            const size_t w = df[(k + 1) % m];
            d_he_uses[{u, w}]++;
            d_adj[u].insert(w);
            d_adj[w].insert(u);
        }
    }
    std::map<size_t, size_t> d_bnd_next;
    std::set<size_t> d_bnd_set;
    for (const std::pair<const std::pair<size_t, size_t>, int>& kv : d_he_uses) {
        const size_t u = kv.first.first;
        const size_t w = kv.first.second;
        if (!d_he_uses.count({w, u})) {
            d_bnd_next[u] = w;
            d_bnd_set.insert(u);
            d_bnd_set.insert(w);
        }
    }

    // Centroidal tangential relaxation of interior trivalent vertices for uniform convex cells near piers & arches
    for (int rpass = 0; rpass < 6; rpass++) {
        std::vector<Vector> v_acc(dual_pts.size(), Vector(0.0, 0.0, 0.0));
        std::vector<double> v_cnt(dual_pts.size(), 0.0);
        for (const std::vector<size_t>& df : dual_faces) {
            Point fc(0.0, 0.0, 0.0);
            for (const size_t vid : df) {
                fc = fc + Vector(dual_pts[vid][0], dual_pts[vid][1], dual_pts[vid][2]);
            }
            fc = Point(
                fc[0] / static_cast<double>(df.size()),
                fc[1] / static_cast<double>(df.size()),
                fc[2] / static_cast<double>(df.size())
            );
            for (const size_t vid : df) {
                v_acc[vid] = v_acc[vid] + Vector(fc[0], fc[1], fc[2]);
                v_cnt[vid] += 1.0;
            }
        }
        for (size_t v = 0; v < dual_pts.size(); v++) {
            if (d_bnd_set.count(v) || v_cnt[v] < 1.0) {
                continue;
            }
            const Point tgt(v_acc[v][0] / v_cnt[v], v_acc[v][1] / v_cnt[v], v_acc[v][2] / v_cnt[v]);
            const Point blended(
                0.68 * dual_pts[v][0] + 0.32 * tgt[0],
                0.68 * dual_pts[v][1] + 0.32 * tgt[1],
                0.68 * dual_pts[v][2] + 0.32 * tgt[2]
            );
            dual_pts[v] = projector.project(blended).first;
        }
    }

    std::vector<std::vector<size_t>> borders;
    if (!d_bnd_next.empty()) {
        size_t start_bv = d_bnd_next.begin()->first;
        for (const std::pair<const size_t, size_t>& kv : d_bnd_next) {
            if (dual_is_corner[kv.first]) {
                start_bv = kv.first;
                break;
            }
        }
        std::vector<size_t> loop;
        size_t cur = start_bv;
        for (size_t step = 0; step < d_bnd_next.size() + 1; step++) {
            loop.push_back(cur);
            const std::map<size_t, size_t>::const_iterator it = d_bnd_next.find(cur);
            if (it == d_bnd_next.end()) {
                break;
            }
            cur = it->second;
            if (cur == start_bv) {
                break;
            }
        }

        std::vector<size_t> c_indices;
        for (size_t idx = 0; idx < loop.size(); idx++) {
            if (dual_is_corner[loop[idx]]) {
                c_indices.push_back(idx);
            }
        }
        if (c_indices.size() >= 2) {
            for (size_t ci = 0; ci < c_indices.size(); ci++) {
                const size_t s_idx = c_indices[ci];
                const size_t e_idx = c_indices[(ci + 1) % c_indices.size()];
                std::vector<size_t> chain;
                size_t k = s_idx;
                while (true) {
                    chain.push_back(loop[k]);
                    if (k == e_idx) {
                        break;
                    }
                    k = (k + 1) % loop.size();
                }
                borders.push_back(chain);
            }
        }
    }

    std::set<std::pair<size_t, size_t>> support_edges;
    std::vector<Point> arch_midspans;
    for (const std::vector<size_t>& border : borders) {
        if (border.size() < 2) {
            continue;
        }
        const double chord_len = dual_pts[border.front()].distance(dual_pts[border.back()]);
        const bool is_support = (chord_len < 2600.0 || border.size() <= 4);
        if (is_support) {
            for (size_t k = 0; k + 1 < border.size(); k++) {
                support_edges.insert(ordered_pair(border[k], border[k + 1]));
            }
        } else {
            arch_midspans.push_back(dual_pts[border[border.size() / 2]]);
        }
        if (guide.smooth_arch_borders && border.size() >= 3) {
            std::vector<Point> sample_pts;
            if (border.size() <= 4) {
                sample_pts = {
                    dual_pts[border.front()],
                    Point::mid_point(dual_pts[border.front()], dual_pts[border.back()]),
                    dual_pts[border.back()]
                };
            } else {
                for (size_t k = 0; k < border.size(); k += 2) {
                    sample_pts.push_back(dual_pts[border[k]]);
                }
                if (sample_pts.back().distance(dual_pts[border.back()]) > 1e-3) {
                    sample_pts.push_back(dual_pts[border.back()]);
                }
            }
            if (sample_pts.size() >= 3) {
                const NurbsCurve curve = NurbsCurve::create_interpolated(sample_pts);
                if (curve.is_valid()) {
                    const size_t n_dense = 160;
                    std::vector<Point> c_dense(n_dense + 1);
                    std::vector<double> c_arc(n_dense + 1, 0.0);
                    const double dom0 = curve.domain_start();
                    const double dom1 = curve.domain_end();
                    for (size_t s = 0; s <= n_dense; s++) {
                        const double t = dom0 + (dom1 - dom0) * (static_cast<double>(s) / static_cast<double>(n_dense));
                        c_dense[s] = curve.point_at(t);
                        if (s > 0) {
                            c_arc[s] = c_arc[s - 1] + c_dense[s - 1].distance(c_dense[s]);
                        }
                    }
                    const double total_arc = std::max(1.0, c_arc.back());
                    const size_t bm = border.size();
                    std::vector<double> b_arc(bm, 0.0);
                    b_arc[0] = 0.0;
                    b_arc[bm - 1] = total_arc;

                    for (size_t k = 1; k + 1 < bm; k++) {
                        const size_t bv = border[k];
                        Point target_q = dual_pts[bv];
                        for (const size_t nbr : d_adj[bv]) {
                            if (!d_bnd_set.count(nbr)) {
                                target_q = curve.closest_point(dual_pts[nbr]);
                                break;
                            }
                        }
                        double best_d2 = 1e30;
                        double best_s = (static_cast<double>(k) / static_cast<double>(bm - 1)) * total_arc;
                        for (size_t s = 0; s < n_dense; s++) {
                            const Vector ab = c_dense[s + 1] - c_dense[s];
                            const double l2 = ab.magnitude_squared();
                            const double ft = (l2 > 1e-12) ? std::clamp((target_q - c_dense[s]).dot(ab) / l2, 0.0, 1.0) : 0.0;
                            const Point cp = c_dense[s] + ab * ft;
                            const double d2 = (cp - target_q).magnitude_squared();
                            if (d2 < best_d2) {
                                best_d2 = d2;
                                best_s = c_arc[s] + ft * (c_arc[s + 1] - c_arc[s]);
                            }
                        }
                        b_arc[k] = best_s;
                    }

                    const double min_step = 0.34 * (total_arc / static_cast<double>(bm - 1));
                    for (int relax = 0; relax < 16; relax++) {
                        for (size_t k = 1; k + 1 < bm; k++) {
                            const double lo = b_arc[k - 1] + min_step;
                            const double hi = b_arc[k + 1] - min_step;
                            if (lo <= hi) {
                                b_arc[k] = std::clamp(b_arc[k], lo, hi);
                            } else {
                                b_arc[k] = 0.5 * (b_arc[k - 1] + b_arc[k + 1]);
                            }
                        }
                    }

                    for (size_t k = 1; k + 1 < bm; k++) {
                        const double qs = std::clamp(b_arc[k], 0.0, total_arc);
                        size_t seg_s = 0;
                        while (seg_s + 2 < c_arc.size() && c_arc[seg_s + 1] < qs) {
                            seg_s++;
                        }
                        const double denom = std::max(1e-9, c_arc[seg_s + 1] - c_arc[seg_s]);
                        const double ft = std::clamp((qs - c_arc[seg_s]) / denom, 0.0, 1.0);
                        const double t_eval = dom0 + (dom1 - dom0) * ((static_cast<double>(seg_s) + ft) / static_cast<double>(n_dense));
                        dual_pts[border[k]] = curve.point_at(t_eval);
                    }
                }
            }
        }
    }
    if (out_support_edges) {
        *out_support_edges = support_edges;
    }

    // 4. Interpolate variable shell thickness in XY (009_dual_thickness_data.py: 300 -> 200 -> 150 -> 100 mm)
    std::vector<std::array<double, 3>> ctrl_xyv;
    std::vector<std::pair<double, size_t>> corner_by_z;
    for (size_t i = 0; i < sharp_corner_pts.size(); i++) {
        corner_by_z.emplace_back(sharp_corner_pts[i][2], i);
    }
    std::sort(corner_by_z.begin(), corner_by_z.end());
    const size_t half_c = corner_by_z.size() / 2;
    for (size_t i = 0; i < corner_by_z.size(); i++) {
        const Point& cp = sharp_corner_pts[corner_by_z[i].second];
        const double t_val = (i < half_c) ? guide.lower_pier_thickness : guide.upper_pier_thickness;
        ctrl_xyv.push_back({cp[0], cp[1], t_val});
    }
    for (const Point& mp : arch_midspans) {
        ctrl_xyv.push_back({mp[0], mp[1], guide.arch_midspan_thickness});
    }

    std::vector<std::pair<double, size_t>> verts_by_z;
    for (size_t i = 0; i < orig_verts.size(); i++) {
        verts_by_z.emplace_back(orig_verts[i][2], i);
    }
    std::sort(verts_by_z.begin(), verts_by_z.end());
    const size_t crown_cnt = std::min<size_t>(5, verts_by_z.size());
    for (size_t i = 0; i < crown_cnt; i++) {
        const Point& cp = orig_verts[verts_by_z[verts_by_z.size() - 1 - i].second];
        ctrl_xyv.push_back({cp[0], cp[1], guide.crown_thickness});
    }

    const double t_lo = std::min({
        guide.lower_pier_thickness,
        guide.upper_pier_thickness,
        guide.arch_midspan_thickness,
        guide.crown_thickness
    });
    const double t_hi = std::max({
        guide.lower_pier_thickness,
        guide.upper_pier_thickness,
        guide.arch_midspan_thickness,
        guide.crown_thickness
    });

    std::vector<double> dual_thick(dual_pts.size(), guide.arch_midspan_thickness);
    for (size_t v = 0; v < dual_pts.size(); v++) {
        dual_thick[v] = std::clamp(
            interpolate_delaunay_xy(ctrl_xyv, dual_pts[v][0], dual_pts[v][1]), t_lo, t_hi
        );
    }
    if (out_vertex_thickness) {
        *out_vertex_thickness = dual_thick;
    }

    Mesh dual_mesh = Mesh::from_vertices_and_faces(dual_pts, dual_faces);
    for (size_t v = 0; v < dual_pts.size(); v++) {
        Vector n = projector.project(dual_pts[v]).second;
        if (n[2] < 0.0) {
            n = -n;
        }
        if (dual_mesh.vertex.count(v)) {
            dual_mesh.vertex[v].set_normal(n[0], n[1], n[2]);
        }
    }

    return dual_mesh;
}

std::vector<std::shared_ptr<Element>> calgary_vault(
    const CalgaryVaultGuide& guide,
    CalgaryDualMetrics* metrics,
    Mesh* out_dual_mesh
) {

    CalgaryDualMetrics local_m;
    std::vector<double> v_thick;
    std::set<std::pair<size_t, size_t>> support_edges;
    const Mesh dual = calgary_dual_mesh(guide, &v_thick, &support_edges);
    if (out_dual_mesh) {
        *out_dual_mesh = dual;
    }

    const std::pair<std::vector<Point>, std::vector<std::vector<size_t>>> vf =
        dual.to_vertices_and_faces();
    const std::vector<Point>& pts = vf.first;
    const std::vector<std::vector<size_t>>& faces = vf.second;
    const std::vector<size_t> keys = dual.vertices();
    if (pts.empty() || faces.empty()) {
        if (metrics) {
            *metrics = local_m;
        }
        return {};
    }

    local_m.dual_faces = faces.size();
    local_m.min_thickness = *std::min_element(v_thick.begin(), v_thick.end());
    local_m.max_thickness = *std::max_element(v_thick.begin(), v_thick.end());

    const size_t nv = pts.size();
    std::vector<Vector> nrms(nv, Vector(0.0, 0.0, 1.0));
    for (size_t i = 0; i < nv; i++) {
        const std::optional<std::array<double, 3>> attr = dual.vertex.at(keys[i]).normal();
        if (attr) {
            Vector sn((*attr)[0], (*attr)[1], (*attr)[2]);
            if (sn.normalize_self()) {
                nrms[i] = sn;
            }
        }
    }

    // Identify boundary vertices and ordered halfedge-to-neighbor map for chamfering (011_chamfer.py)
    std::map<std::pair<size_t, size_t>, int> edge_uses;
    for (const std::vector<size_t>& f : faces) {
        for (size_t k = 0; k < f.size(); k++) {
            edge_uses[ordered_pair(f[k], f[(k + 1) % f.size()])]++;
        }
    }
    std::vector<bool> is_bnd_v(nv, false);
    for (const std::pair<const std::pair<size_t, size_t>, int>& kv : edge_uses) {
        if (kv.second == 1) {
            is_bnd_v[kv.first.first] = true;
            is_bnd_v[kv.first.second] = true;
        }
    }

    // Build initial variable-thickness intrados & extrados rulings (010_blocks.py lines 38-39).
    // When bevel_degrees != 0, apply concurrent spiral-tangent vertex-ruling lean on interior trivalent vertices
    // (fading smoothly to 0 at boundary vertices) so ALL blocks share concurrent rulings with ZERO vertex pinholes!
    const Point shell_ctr = Point::centroid(pts);
    const double bevel_rad = guide.bevel_degrees * Tolerance::TO_RADIANS;
    std::vector<Point> ruling_pts(2 * nv);
    for (size_t i = 0; i < nv; i++) {
        const double ht = 0.5 * v_thick[i];
        Vector lean(0.0, 0.0, 0.0);
        if (!is_bnd_v[i] && std::abs(bevel_rad) > 1e-6) {
            double min_bd = 1e30;
            for (size_t j = 0; j < nv; j++) {
                if (is_bnd_v[j]) {
                    min_bd = std::min(min_bd, pts[i].distance(pts[j]));
                }
            }
            const double fade = std::clamp(min_bd / 750.0, 0.0, 1.0);
            Vector er = (pts[i] - shell_ctr) - nrms[i] * (pts[i] - shell_ctr).dot(nrms[i]);
            if (!er.normalize_self()) {
                Vector dummy_s;
                build_tangent_frame(nrms[i], er, dummy_s);
            }
            const Vector eth = nrms[i].cross(er).normalized();
            const Vector spiral_t = (er * 0.65 + eth * 0.76).normalized();
            lean = spiral_t * (ht * std::tan(bevel_rad) * fade);
        }
        ruling_pts[i] = pts[i] - nrms[i] * ht - lean;
        ruling_pts[nv + i] = pts[i] + nrms[i] * ht + lean;
    }

    // Planarize shared side rulings [bot_u, bot_v, top_v, top_u] while holding boundary border rulings flush!
    if (guide.planar_sides || std::abs(bevel_rad) > 1e-6) {
        std::vector<std::vector<size_t>> side_quads;
        for (const std::pair<const std::pair<size_t, size_t>, int>& kv : edge_uses) {
            const size_t u = kv.first.first;
            const size_t w = kv.first.second;
            side_quads.push_back({u, w, nv + w, nv + u});
        }
        ruling_pts = planarized(ruling_pts, side_quads);
    }

    std::vector<std::shared_ptr<Element>> elements;

    for (size_t fi = 0; fi < faces.size(); fi++) {
        const std::vector<size_t>& f = faces[fi];
        const size_t m = f.size();
        if (m < 3) {
            continue;
        }

        std::vector<Point> raw_bot(m);
        std::vector<Point> raw_top(m);
        Vector up_ref(0.0, 0.0, 0.0);
        bool touches_support = false;
        double min_mid_z = 1e30;

        for (size_t k = 0; k < m; k++) {
            const size_t vid = f[k];
            const size_t nvid = f[(k + 1) % m];
            raw_bot[k] = ruling_pts[vid];
            raw_top[k] = ruling_pts[nv + vid];
            up_ref = up_ref + nrms[vid];
            if (support_edges.count(ordered_pair(vid, nvid))) {
                touches_support = true;
                min_mid_z = std::min({min_mid_z, pts[vid][2], pts[nvid][2]});
            }
        }
        up_ref.normalize_self();
        if (touches_support) {
            local_m.support_blocks++;
        }

        const Plane pca_top = Plane::from_points_pca(raw_top);
        const Plane top_plane = (pca_top.z_axis().dot(up_ref) >= 0.0)
                                    ? pca_top
                                    : Plane(pca_top.origin(), pca_top.y_axis(), pca_top.x_axis());
        const Plane pca_bot = Plane::from_points_pca(raw_bot);
        const Plane bot_plane = (pca_bot.z_axis().dot(up_ref) >= 0.0)
                                    ? pca_bot
                                    : Plane(pca_bot.origin(), pca_bot.y_axis(), pca_bot.x_axis());

        std::vector<Plane> extra_cuts;
        if (guide.trim_supports && touches_support) {
            const double support_z = (min_mid_z < 750.0) ? 0.0 : 1500.0;
            extra_cuts.emplace_back(
                Point(0.0, 0.0, support_z), Vector(1.0, 0.0, 0.0), Vector(0.0, 1.0, 0.0)
            );
        }

        // 011_chamfer.py: slice sharp trivalent interior corners parallel to vertex ruling & clamped to <= 24% of incident edges!
        if (guide.chamfer_offset > 1e-3) {
            for (size_t k = 0; k < m; k++) {
                const size_t vid = f[k];
                if (is_bnd_v[vid]) {
                    continue;
                }
                const size_t v_prev = f[(k + m - 1) % m];
                const size_t v_next = f[(k + 1) % m];
                Vector rul_dir = raw_top[k] - raw_bot[k];
                if (!rul_dir.normalize_self()) {
                    rul_dir = nrms[vid];
                }
                const Vector d_prev = pts[v_prev] - pts[vid];
                const Vector d_next = pts[v_next] - pts[vid];
                const double len_prev = d_prev.magnitude();
                const double len_next = d_next.magnitude();
                Vector v1 = d_prev - rul_dir * d_prev.dot(rul_dir);
                Vector v2 = d_next - rul_dir * d_next.dot(rul_dir);
                if (!v1.normalize_self() || !v2.normalize_self()) {
                    continue;
                }
                const double ang_deg =
                    std::acos(std::clamp(v1.dot(v2), -1.0, 1.0)) * Tolerance::TO_DEGREES;
                if (ang_deg > guide.chamfer_max_angle_deg) {
                    continue;
                }
                Vector inward = v1 + v2;
                if (!inward.normalize_self()) {
                    continue;
                }
                const double local_off =
                    std::min(guide.chamfer_offset, 0.24 * std::min(len_prev, len_next));
                if (local_off <= 1.0) {
                    continue;
                }
                const Point c_orig = Point::mid_point(raw_bot[k], raw_top[k]) + inward * local_off;
                extra_cuts.push_back(plane_with_normal(c_orig, inward));
                local_m.chamfer_cuts++;
            }
        }

        // 010_blocks.py: intersect corner rulings Line(bottom, top) with best-fit flat extrados & intrados planes!
        // Because all 4 corners of every side quad stay on the SAME coplanar lines, side planarity remains < 1e-9 mm!
        std::vector<Point> bot_ring(m);
        std::vector<Point> top_ring(m);
        for (size_t k = 0; k < m; k++) {
            const Line rul = Line::from_points(raw_bot[k], raw_top[k]);
            const std::optional<Point> ht = Intersection::line_plane(rul, top_plane, false);
            top_ring[k] = (ht && ht->distance(raw_top[k]) < 600.0) ? *ht : raw_top[k];
            if (guide.flatten_intrados) {
                const std::optional<Point> hb = Intersection::line_plane(rul, bot_plane, false);
                bot_ring[k] = (hb && hb->distance(raw_bot[k]) < 600.0) ? *hb : raw_bot[k];
            } else {
                bot_ring[k] = raw_bot[k];
            }
        }

        // Measure side & top cap planarity residuals
        {
            const Plane check_top = Plane::from_points_pca(top_ring);
            for (const Point& tp : top_ring) {
                local_m.top_cap_planarity = std::max(
                    local_m.top_cap_planarity,
                    std::abs((tp - check_top.origin()).dot(check_top.z_axis()))
                );
            }
            for (size_t k = 0; k < m; k++) {
                const size_t nk = (k + 1) % m;
                const std::vector<Point> sq = {bot_ring[k], bot_ring[nk], top_ring[nk], top_ring[k]};
                const Plane sp = Plane::from_points_pca(sq);
                for (const Point& qp : sq) {
                    local_m.side_planarity = std::max(
                        local_m.side_planarity,
                        std::abs((qp - sp.origin()).dot(sp.z_axis()))
                    );
                }
            }
        }

        // Assemble closed block polyhedron: single clean planar polygon caps (no centroid spiderweb spokes!)
        bool is_convex_2d = true;
        {
            const Vector& ox = top_plane.x_axis();
            const Vector& oy = top_plane.y_axis();
            double pos_c = 0.0;
            double neg_c = 0.0;
            for (size_t k = 0; k < m; k++) {
                const Point& a = top_ring[(k + m - 1) % m];
                const Point& b = top_ring[k];
                const Point& c = top_ring[(k + 1) % m];
                const double ax = (b - a).dot(ox);
                const double ay = (b - a).dot(oy);
                const double bx = (c - b).dot(ox);
                const double by = (c - b).dot(oy);
                const double crz = ax * by - ay * bx;
                if (crz > 1e-3) {
                    pos_c += 1.0;
                } else if (crz < -1e-3) {
                    neg_c += 1.0;
                }
            }
            if (pos_c > 0.5 && neg_c > 0.5) {
                is_convex_2d = false;
            }
        }

        std::vector<std::vector<Point>> pfaces;
        if (m == 3 || (guide.flatten_intrados && is_convex_2d)) {
            pfaces.emplace_back(bot_ring.rbegin(), bot_ring.rend());
            pfaces.push_back(top_ring);
        } else {
            const Vector& ox = top_plane.x_axis();
            const Vector& oy = top_plane.y_axis();
            std::vector<size_t> rem(m);
            double signed_a2 = 0.0;
            for (size_t k = 0; k < m; k++) {
                rem[k] = k;
                const size_t nk = (k + 1) % m;
                signed_a2 += (top_ring[k] - top_plane.origin()).dot(ox) *
                                 (top_ring[nk] - top_plane.origin()).dot(oy) -
                             (top_ring[nk] - top_plane.origin()).dot(ox) *
                                 (top_ring[k] - top_plane.origin()).dot(oy);
            }
            const double orient_sgn = (signed_a2 >= 0.0) ? 1.0 : -1.0;
            while (rem.size() > 3) {
                const size_t rm = rem.size();
                size_t ear_i = rm;
                for (size_t i = 0; i < rm; i++) {
                    const size_t ia = rem[(i + rm - 1) % rm];
                    const size_t ib = rem[i];
                    const size_t ic = rem[(i + 1) % rm];
                    const double ax = (top_ring[ia] - top_plane.origin()).dot(ox);
                    const double ay = (top_ring[ia] - top_plane.origin()).dot(oy);
                    const double bx = (top_ring[ib] - top_plane.origin()).dot(ox);
                    const double by = (top_ring[ib] - top_plane.origin()).dot(oy);
                    const double cx = (top_ring[ic] - top_plane.origin()).dot(ox);
                    const double cy = (top_ring[ic] - top_plane.origin()).dot(oy);
                    if (orient_sgn * ((bx - ax) * (cy - ay) - (by - ay) * (cx - ax)) <= 1e-6) {
                        continue;
                    }
                    bool any_in = false;
                    for (size_t j = 0; j < rm; j++) {
                        const size_t ij = rem[j];
                        if (ij == ia || ij == ib || ij == ic) {
                            continue;
                        }
                        const double px = (top_ring[ij] - top_plane.origin()).dot(ox);
                        const double py = (top_ring[ij] - top_plane.origin()).dot(oy);
                        const double c0 = orient_sgn * ((bx - ax) * (py - ay) - (by - ay) * (px - ax));
                        const double c1 = orient_sgn * ((cx - bx) * (py - by) - (cy - by) * (px - bx));
                        const double c2 = orient_sgn * ((ax - cx) * (py - cy) - (ay - cy) * (px - cx));
                        if (c0 >= -1e-6 && c1 >= -1e-6 && c2 >= -1e-6) {
                            any_in = true;
                            break;
                        }
                    }
                    if (!any_in) {
                        ear_i = i;
                        break;
                    }
                }
                if (ear_i == rm) {
                    ear_i = 0;
                }
                const size_t ia = rem[(ear_i + rm - 1) % rm];
                const size_t ib = rem[ear_i];
                const size_t ic = rem[(ear_i + 1) % rm];
                pfaces.push_back({bot_ring[ic], bot_ring[ib], bot_ring[ia]});
                pfaces.push_back({top_ring[ia], top_ring[ib], top_ring[ic]});
                rem.erase(rem.begin() + static_cast<std::ptrdiff_t>(ear_i));
            }
            if (rem.size() == 3) {
                pfaces.push_back({bot_ring[rem[2]], bot_ring[rem[1]], bot_ring[rem[0]]});
                pfaces.push_back({top_ring[rem[0]], top_ring[rem[1]], top_ring[rem[2]]});
            }
        }
        for (size_t k = 0; k < m; k++) {
            const size_t nk = (k + 1) % m;
            pfaces.push_back({bot_ring[k], bot_ring[nk], top_ring[nk], top_ring[k]});
        }

        Mesh solid = Mesh::from_polylines(pfaces, 1e-4);
        solid.orient_outward();
        std::shared_ptr<NodeBlockElement> block =
            std::make_shared<NodeBlockElement>(solid, fmt::format("calgary_block_{}", fi));

        if (!extra_cuts.empty()) {
            block->cuts = extra_cuts;
            block->invalidate_geometry();
        }
        elements.push_back(block);
    }

    resolve_planar_block_overlaps(elements);

    if (metrics) {
        *metrics = local_m;
    }

    return elements;
}

CalgaryVault::CalgaryVault(const CalgaryVaultGuide& guide, const std::string& name)
    : WoodSession(name),
      guide(guide) {

    const std::vector<std::shared_ptr<Element>> pieces =
        calgary_vault(guide, &_metrics, &_dual_mesh);
    for (const std::shared_ptr<Element>& piece : pieces) {
        add(piece);
    }

    compute_face_contacts(0);
    std::vector<AssemblyModule> ordered_parts;
    std::vector<std::shared_ptr<Element>> upper_bricks;
    for (const std::shared_ptr<Element>& el : get_elements<Element>()) {
        if (el->name == "shell_base") {
            ordered_parts.push_back(AssemblyModule::part(el, {{0.0, 0.0, -1.0}}));
        } else {
            upper_bricks.push_back(el);
        }
    }
    if (!ordered_parts.empty()) {
        std::sort(
            upper_bricks.begin(),
            upper_bricks.end(),
            [](const std::shared_ptr<Element>& a, const std::shared_ptr<Element>& b) {
                return a->aabb().center[2] < b->aabb().center[2];
            }
        );
        for (const std::shared_ptr<Element>& bel : upper_bricks) {
            Vector cap_n(0.0, 0.0, 1.0);
            const Point bel_c = bel->aabb().center;
            double max_area = -1.0;
            for (const Polyline& outline : bel->model_geometry_mesh().face_outlines()) {
                std::vector<Point> pts_o = outline.get_points();
                if (pts_o.size() < 4) {
                    continue;
                }
                pts_o.pop_back();
                const Point c = Point::centroid(pts_o);
                Vector av(0.0, 0.0, 0.0);
                for (size_t k = 0; k < pts_o.size(); k++) {
                    av = av + (pts_o[k] - c).cross(pts_o[(k + 1) % pts_o.size()] - c);
                }
                const double ar = av.magnitude();
                if (ar > max_area) {
                    max_area = ar;
                    Vector fn = av.normalized();
                    if (fn.dot(c - bel_c) < 0.0) {
                        fn = -fn;
                    }
                    if (fn[2] < 0.0) {
                        fn = -fn;
                    }
                    cap_n = fn;
                }
            }
            Vector horiz_in(-cap_n[0], -cap_n[1], 0.0);
            if (!horiz_in.normalize_self()) {
                horiz_in = Vector(1.0, 0.0, 0.0);
            }
            ordered_parts.push_back(
                AssemblyModule::part(bel, {cap_n * -1.0, {0.0, 0.0, -1.0}, horiz_in, {0.0, 0.0, 1.0}})
            );
        }
        assemblies = {AssemblyModule::module(name, ordered_parts)};
    } else {
        assemblies = {AssemblyModule::raise(name, AssemblyModule::parts_of(get_elements<Element>()))};
    }
}

const Mesh& CalgaryVault::dual_mesh() const {
    return _dual_mesh;
}

const CalgaryDualMetrics& CalgaryVault::metrics() const {
    return _metrics;
}

}
