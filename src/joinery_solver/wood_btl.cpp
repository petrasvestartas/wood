#include "pch.h"
#include "wood_btl.h"
#include "wood_element_geometry.h"
#include "wood_session.h"
#include "primitives.h"

using namespace laika_cpp;

namespace wood_session {

namespace {

constexpr double PI = 3.14159265358979323846;
constexpr double RAD_TO_DEG = 180.0 / PI;
constexpr double DEG_TO_RAD = PI / 180.0;
constexpr double EPS = 1e-5;
constexpr double ANGLE_MIN = 0.1;
constexpr double ANGLE_MAX = 179.9;

double clamp_angle(double degrees) {
    return std::clamp(degrees, ANGLE_MIN, ANGLE_MAX);
}

double clean_zero(double value) {
    return std::abs(value) < 1e-9 ? 0.0 : value;
}

std::string fmt_num(double value) {
    const double cleaned = clean_zero(value);
    std::string text = fmt::format("{:.4f}", cleaned);
    while (text.size() > 1 && text.find('.') != std::string::npos && text.back() == '0') {
        text.pop_back();
    }
    if (!text.empty() && text.back() == '.') {
        text.pop_back();
    }
    return text == "-0" ? "0" : text;
}

std::string xml_escape(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (const char ch : input) {
        if (ch == '&') {
            out += "&amp;";
        } else if (ch == '<') {
            out += "&lt;";
        } else if (ch == '>') {
            out += "&gt;";
        } else if (ch == '"') {
            out += "&quot;";
        } else if (ch == '\'') {
            out += "&apos;";
        } else {
            out.push_back(ch);
        }
    }
    return out;
}

std::string btl_quote(std::string_view input) {
    std::string out;
    out.reserve(input.size());
    for (const char ch : input) {
        if (ch != '"' && ch != '\r' && ch != '\n') {
            out.push_back(ch);
        }
    }
    if (out.size() > 250) {
        out.resize(250);
    }
    return "\"" + out + "\"";
}

/// Deterministic uppercase braced GUID "{XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}" matching BTLx GUIDType.
std::string braced_guid(std::string_view raw, uint64_t salt = 0) {
    std::string hex;
    for (const char ch : raw) {
        if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')) {
            hex.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(ch))));
        }
    }
    if (hex.size() == 32 && salt == 0) {
        return fmt::format(
            "{{{}-{}-{}-{}-{}}}",
            hex.substr(0, 8),
            hex.substr(8, 4),
            hex.substr(12, 4),
            hex.substr(16, 4),
            hex.substr(20, 12)
        );
    }
    uint64_t h1 = 14695981039346656037ULL ^ salt;
    uint64_t h2 = 1099511628211ULL + salt * 0x9E3779B97F4A7C15ULL;
    for (const char ch : raw) {
        h1 ^= static_cast<uint64_t>(static_cast<unsigned char>(ch));
        h1 *= 1099511628211ULL;
        h2 ^= (h1 >> 17) ^ static_cast<uint64_t>(static_cast<unsigned char>(ch));
        h2 *= 14029467366897019727ULL;
    }
    return fmt::format(
        "{{{:08X}-{:04X}-4{:03X}-8{:03X}-{:012X}}}",
        static_cast<uint32_t>(h1 >> 32),
        static_cast<uint16_t>((h1 >> 16) & 0xFFFFU),
        static_cast<uint16_t>(h1 & 0x0FFFU),
        static_cast<uint16_t>((h2 >> 48) & 0x0FFFU),
        static_cast<uint64_t>(h2 & 0xFFFFFFFFFFFFULL)
    );
}

/// Fixed-point 8-character BTL 10.6 parameter format (e.g. 00024235 or 000-5736).
std::string btl_fixed(double value, int scale_unit) {
    double factor = 1.0;
    for (int i = 0; i < scale_unit; i++) {
        factor *= 10.0;
    }
    const long long scaled = std::llround(clean_zero(value) * factor);
    if (scaled >= 0) {
        const long long clamped = std::min(scaled, 99999999LL);
        return fmt::format("{:08d}", clamped);
    }
    const long long mag = std::min(-scaled, 9999999LL);
    const std::string digits = fmt::format("{}", mag);
    const size_t pad = digits.size() + 1 < 8 ? 8 - (digits.size() + 1) : 0;
    return std::string(pad, '0') + "-" + digits;
}

Xform to_frame_xform(const BtlFrame& frame) {
    return Xform::world_to_frame(frame.origin, frame.x_axis, frame.y_axis, frame.z_axis);
}

Xform from_frame_xform(const BtlFrame& frame) {
    return Xform::frame_to_world(frame.origin, frame.x_axis, frame.y_axis, frame.z_axis);
}

Point to_local(const BtlFrame& frame, const Point& p) {
    const Vector d = p - frame.origin;
    return Point(d.dot(frame.x_axis), d.dot(frame.y_axis), d.dot(frame.z_axis));
}

Vector to_local_vec(const BtlFrame& frame, const Vector& v) {
    return Vector(v.dot(frame.x_axis), v.dot(frame.y_axis), v.dot(frame.z_axis));
}

Point from_local(const BtlFrame& frame, const Point& p) {
    return frame.origin + frame.x_axis * p[0] + frame.y_axis * p[1] + frame.z_axis * p[2];
}

Vector from_local_vec(const BtlFrame& frame, const Vector& v) {
    return frame.x_axis * v[0] + frame.y_axis * v[1] + frame.z_axis * v[2];
}

/// Builds a right-handed orthonormal frame from primary x and preferred y direction.
BtlFrame make_right_handed_frame(const Point& origin, const Vector& x_dir, const Vector& y_hint) {
    Vector x = x_dir.magnitude() > EPS ? x_dir.normalized() : Vector::x_axis();
    Vector yh = y_hint - x * y_hint.dot(x);
    if (yh.magnitude() <= EPS) {
        const Vector fallback =
            std::abs(x.dot(Vector::z_axis())) < 0.9 ? Vector::z_axis() : Vector::y_axis();
        yh = fallback - x * fallback.dot(x);
    }
    const Vector y = yh.normalized();
    const Vector z = x.cross(y).normalized();
    return BtlFrame{origin, x, y, z};
}

/// Builds a right-handed frame given outward normal z_dir and preferred x_hint.
BtlFrame make_frame_from_normal(const Point& origin, const Vector& z_dir, const Vector& x_hint) {
    const Vector z = z_dir.magnitude() > EPS ? z_dir.normalized() : Vector::z_axis();
    Vector xh = x_hint - z * x_hint.dot(z);
    if (xh.magnitude() <= EPS) {
        const Vector fallback =
            std::abs(z.dot(Vector::x_axis())) < 0.9 ? Vector::x_axis() : Vector::y_axis();
        xh = fallback - z * fallback.dot(z);
    }
    const Vector x = xh.normalized();
    const Vector y = z.cross(x).normalized();
    return BtlFrame{origin, x, y, z};
}

/// Signed 2D polygon area in the XY plane (positive for counter-clockwise loops).
double signed_area_xy(const std::vector<Point>& ring) {
    if (ring.size() < 3) {
        return 0.0;
    }
    double area = 0.0;
    for (size_t i = 0; i < ring.size(); i++) {
        const Point& a = ring[i];
        const Point& b = ring[(i + 1) % ring.size()];
        area += a[0] * b[1] - b[0] * a[1];
    }
    return 0.5 * area;
}

/// Strips duplicate closing point and near-collinear/duplicate vertices from a closed ring iteratively.
std::vector<Point> clean_closed_ring(const std::vector<Point>& raw, double tol = 1e-4) {
    std::vector<Point> pts;
    for (const Point& p : raw) {
        if (pts.empty() || pts.back().distance(p) > tol) {
            pts.push_back(p);
        }
    }
    while (pts.size() > 1 && pts.front().distance(pts.back()) <= tol) {
        pts.pop_back();
    }
    for (size_t pass = 0; pass < pts.size() + 1; pass++) {
        if (pts.size() < 3) {
            return pts;
        }
        std::vector<Point> kept;
        bool dropped = false;
        const size_t n = pts.size();
        for (size_t i = 0; i < n; i++) {
            const Point& prev = pts[(i + n - 1) % n];
            const Point& curr = pts[i];
            const Point& next = pts[(i + 1) % n];
            const Vector u = curr - prev;
            const Vector v = next - curr;
            if (u.magnitude() <= tol || v.magnitude() <= tol) {
                dropped = true;
                continue;
            }
            if (u.normalized().cross(v.normalized()).magnitude() <= 1e-3 && u.dot(v) > 0.0) {
                dropped = true;
                continue;
            }
            kept.push_back(curr);
        }
        if (!dropped) {
            return kept;
        }
        pts = std::move(kept);
    }
    return pts;
}

/// Evaluates a BtlSimpleContour into a closed 3D Polyline in ReferencePlane coordinates (sampling arcs).
Polyline sample_simple_contour(const BtlSimpleContour& contour, double chord_tol = 0.15) {
    std::vector<Point> pts;
    Point curr = contour.start_point;
    pts.push_back(curr);
    for (const BtlContourSegment& seg : contour.segments) {
        if (!seg.is_arc) {
            if (curr.distance(seg.end_point) > 1e-6) {
                pts.push_back(seg.end_point);
            }
            curr = seg.end_point;
            continue;
        }
        // 3-point circular arc in 3D through (curr, seg.point_on_arc, seg.end_point).
        const Point p0 = curr;
        const Point pm = seg.point_on_arc;
        const Point p1 = seg.end_point;
        const Vector u = pm - p0;
        const Vector v = p1 - p0;
        const Vector w = u.cross(v);
        const double w2 = w.dot(w);
        if (w2 < 1e-10) {
            if (curr.distance(p1) > 1e-6) {
                pts.push_back(p1);
            }
            curr = p1;
            continue;
        }
        const double u2 = u.dot(u);
        const double v2 = v.dot(v);
        const Vector center_offset = (w.cross(u) * v2 + v.cross(w) * u2) * (0.5 / w2);
        const Point center = p0 + center_offset;
        const double radius = center.distance(p0);
        const Vector normal = w.normalized();
        const Vector e1 = (p0 - center).normalized();
        const Vector e2 = normal.cross(e1).normalized();
        auto angle_of = [&](const Point& p) {
            const Vector d = p - center;
            double ang = std::atan2(d.dot(e2), d.dot(e1));
            if (ang < 0.0) {
                ang += 2.0 * PI;
            }
            return ang;
        };
        double ang_m = angle_of(pm);
        double ang_1 = angle_of(p1);
        if (ang_1 < 1e-7 && ang_m > 1e-4) {
            ang_1 = 2.0 * PI;
        }
        if (ang_m > ang_1) {
            ang_m -= 2.0 * PI;
            ang_1 -= 2.0 * PI;
        }
        const int steps = std::clamp(
            static_cast<int>(std::ceil(
                std::abs(ang_1) * radius /
                std::max(0.02, std::sqrt(std::max(1e-6, 2.0 * radius * chord_tol)))
            )),
            6,
            64
        );
        for (int s = 1; s <= steps; s++) {
            const double t = ang_1 * (static_cast<double>(s) / static_cast<double>(steps));
            pts.push_back(center + e1 * (radius * std::cos(t)) + e2 * (radius * std::sin(t)));
        }
        curr = p1;
    }
    if (pts.size() >= 3 && pts.front().distance(pts.back()) > 1e-5) {
        pts.push_back(pts.front());
    }
    return Polyline(pts);
}

/// Evaluates a BtlSimpleContour keeping only straight-wall corner vertices (ignoring relief arc detours), for fast BRep + Drill union.
Polyline straight_base_contour(const BtlSimpleContour& contour) {
    if (contour.sharp_ring.size() >= 3) {
        std::vector<Point> pts = contour.sharp_ring;
        pts.push_back(pts.front());
        return Polyline(pts);
    }
    std::vector<Point> pts;
    pts.push_back(contour.start_point);
    for (const BtlContourSegment& seg : contour.segments) {
        if (!seg.is_arc) {
            if (pts.back().distance(seg.end_point) > 1e-6) {
                pts.push_back(seg.end_point);
            }
        } else {
            return sample_simple_contour(contour);
        }
    }
    if (pts.size() >= 3 && pts.front().distance(pts.back()) > 1e-5) {
        pts.push_back(pts.front());
    }
    return Polyline(pts);
}

/// Builds a simple contour from a closed CCW XY ring, optionally inserting dogbone or tangent-flank relief arcs at trapped concave wood corners.
BtlSimpleContour build_contour_with_relief(
    const std::vector<Point>& ring_xy,
    double z_value,
    bool apply_female_relief,
    double relief_radius,
    const std::vector<bool>& corner_trapped,
    const std::vector<bool>& edge_limited
) {
    BtlSimpleContour out;
    const size_t n = ring_xy.size();
    if (n < 3) {
        return out;
    }
    out.sharp_ring.reserve(n);
    for (const Point& pt : ring_xy) {
        out.sharp_ring.emplace_back(pt[0], pt[1], z_value);
    }

    struct CornerEdit {
        bool active = false;
        Point p_in;
        Point mid_1;
        Point vertex;
        Point mid_2;
        Point p_out;
        Point center;
        double radius = 0.0;
    };

    auto make_ccw_relief_edit = [&](const Point& center,
                                    double radius,
                                    const Point& p_in,
                                    const Point& p_out) {
        const double th_in = std::atan2(p_in[1] - center[1], p_in[0] - center[0]);
        const double th_out = std::atan2(p_out[1] - center[1], p_out[0] - center[0]);
        double dth = th_out - th_in;
        while (dth <= 0.0) {
            dth += 2.0 * PI;
        }
        auto pt_at = [&](double frac) {
            const double ang = th_in + frac * dth;
            return Point(
                center[0] + radius * std::cos(ang), center[1] + radius * std::sin(ang), z_value
            );
        };
        return CornerEdit{true, p_in, pt_at(0.25), pt_at(0.50), pt_at(0.75), p_out, center, radius};
    };

    auto try_corner_edit = [&](size_t i, double rad) -> CornerEdit {
        CornerEdit none;
        if (rad <= 0.4 || (i < corner_trapped.size() && !corner_trapped[i])) {
            return none;
        }
        const Point& prev = ring_xy[(i + n - 1) % n];
        const Point& curr = ring_xy[i];
        const Point& next = ring_xy[(i + 1) % n];
        const Vector to_prev(prev[0] - curr[0], prev[1] - curr[1], 0.0);
        const Vector to_next(next[0] - curr[0], next[1] - curr[1], 0.0);
        const double len1 = to_prev.magnitude();
        const double len2 = to_next.magnitude();
        if (len1 <= EPS || len2 <= EPS) {
            return none;
        }
        const Vector u1 = to_prev / len1;
        const Vector u2 = to_next / len2;
        // For a CCW void loop, left turn at curr means (-u1) x u2 > 0.
        const double turn = (-u1[0]) * u2[1] - (-u1[1]) * u2[0];
        if (turn <= 1e-4) {
            return none; // Convex wood tab (< 180 deg wood): round tool already cuts sharp.
        }
        const double cos_beta = std::clamp(u1.dot(u2), -0.999, 0.999);
        const double beta = std::acos(cos_beta);
        if (beta > 172.0 * DEG_TO_RAD || beta < 15.0 * DEG_TO_RAD) {
            return none;
        }
        const double clear_delta = std::min(0.08, 0.015 * rad);
        const double d_center = rad - clear_delta;
        const double t1_short = std::sqrt(std::max(0.0, rad * rad - d_center * d_center));
        const double sin_b = std::sin(beta);
        const double cos_b = std::cos(beta);
        const double t_long =
            d_center * sin_b +
            std::sqrt(std::max(0.0, rad * rad - d_center * d_center * cos_b * cos_b));

        // For acute dovetail / butterfly corners (beta < 82 deg), prefer tangent-flank relief along the back wall
        // so the load-bearing angled dovetail flank remains straight and un-gouged!
        if (beta < 82.0 * DEG_TO_RAD) {
            const bool prefer_wall2_back = (len2 >= len1);
            if (prefer_wall2_back && len2 >= t_long * 1.15 && len1 >= t1_short * 1.15 &&
                len1 * sin_b >= 1.5 * rad) {
                const Vector n_in(u1[1], -u1[0], 0.0);
                const Point center(
                    curr[0] + d_center * n_in[0], curr[1] + d_center * n_in[1], z_value
                );
                const Point p_in(curr[0] + t1_short * u1[0], curr[1] + t1_short * u1[1], z_value);
                const Point p_out(curr[0] + t_long * u2[0], curr[1] + t_long * u2[1], z_value);
                return make_ccw_relief_edit(center, rad, p_in, p_out);
            }
            if (!prefer_wall2_back && len1 >= t_long * 1.15 && len2 >= t1_short * 1.15 &&
                len2 * sin_b >= 1.5 * rad) {
                const Vector n_in(-u2[1], u2[0], 0.0);
                const Point center(
                    curr[0] + d_center * n_in[0], curr[1] + d_center * n_in[1], z_value
                );
                const Point p_in(curr[0] + t_long * u1[0], curr[1] + t_long * u1[1], z_value);
                const Point p_out(curr[0] + t1_short * u2[0], curr[1] + t1_short * u2[1], z_value);
                return make_ccw_relief_edit(center, rad, p_in, p_out);
            }
        }

        // Standard symmetric bisector dogbone for square / obtuse corners (or acute fallback).
        const double cos_hb = std::cos(0.5 * beta);
        const double sin_hb = std::sin(0.5 * beta);
        const double trim =
            d_center * cos_hb +
            std::sqrt(std::max(0.0, rad * rad - d_center * d_center * sin_hb * sin_hb));
        if (len1 >= trim * 1.18 && len2 >= trim * 1.18) {
            const Vector bisector = (u1 + u2).normalized();
            const Point center(
                curr[0] + d_center * bisector[0], curr[1] + d_center * bisector[1], z_value
            );
            const Point p_in(curr[0] + trim * u1[0], curr[1] + trim * u1[1], z_value);
            const Point p_out(curr[0] + trim * u2[0], curr[1] + trim * u2[1], z_value);
            return make_ccw_relief_edit(center, rad, p_in, p_out);
        }

        // T-bone fallback along whichever wall is long enough and wide enough across the slot.
        if (len2 >= t_long * 1.12 && len1 >= t1_short * 1.15 && len1 * sin_b >= 1.8 * rad) {
            const Vector n_in(u1[1], -u1[0], 0.0);
            const Point center(curr[0] + d_center * n_in[0], curr[1] + d_center * n_in[1], z_value);
            const Point p_in(curr[0] + t1_short * u1[0], curr[1] + t1_short * u1[1], z_value);
            const Point p_out(curr[0] + t_long * u2[0], curr[1] + t_long * u2[1], z_value);
            return make_ccw_relief_edit(center, rad, p_in, p_out);
        }
        if (len1 >= t_long * 1.12 && len2 >= t1_short * 1.15 && len2 * sin_b >= 1.8 * rad) {
            const Vector n_in(-u2[1], u2[0], 0.0);
            const Point center(curr[0] + d_center * n_in[0], curr[1] + d_center * n_in[1], z_value);
            const Point p_in(curr[0] + t_long * u1[0], curr[1] + t_long * u1[1], z_value);
            const Point p_out(curr[0] + t1_short * u2[0], curr[1] + t1_short * u2[1], z_value);
            return make_ccw_relief_edit(center, rad, p_in, p_out);
        }
        return none;
    };

    auto dist_xy = [](const Point& a, const Point& b) {
        return std::hypot(a[0] - b[0], a[1] - b[1]);
    };

    std::vector<CornerEdit> edits(n);
    if (apply_female_relief && relief_radius > 0.4) {
        // Scale down relief radius gracefully only if two adjacent trapped corners on a miniature feature would collide!
        double eff_rad = relief_radius;
        for (int attempt = 0; attempt < 5; attempt++) {
            for (size_t i = 0; i < n; i++) {
                edits[i] = try_corner_edit(i, eff_rad);
            }
            bool overlap = false;
            for (size_t i = 0; i < n && !overlap; i++) {
                if (!edits[i].active) {
                    continue;
                }
                const size_t j = (i + 1) % n;
                if (edits[j].active) {
                    const double edge_len = dist_xy(ring_xy[i], ring_xy[j]);
                    const double used =
                        dist_xy(ring_xy[i], edits[i].p_out) + dist_xy(ring_xy[j], edits[j].p_in);
                    if (used >= edge_len * 0.84) {
                        overlap = true;
                    }
                }
                for (size_t k = i + 1; k < n; k++) {
                    if (edits[k].active && dist_xy(edits[i].center, edits[k].center) <
                                               (edits[i].radius + edits[k].radius) * 1.04) {
                        overlap = true;
                        break;
                    }
                }
            }
            if (!overlap || eff_rad <= 1.8) {
                break;
            }
            eff_rad = std::max(1.5, eff_rad * 0.72);
        }

        // Final strict guard against any residual overlap on degenerate edges.
        for (size_t i = 0; i < n; i++) {
            const size_t j = (i + 1) % n;
            if (edits[i].active && edits[j].active) {
                const double edge_len = dist_xy(ring_xy[i], ring_xy[j]);
                const double used =
                    dist_xy(ring_xy[i], edits[i].p_out) + dist_xy(ring_xy[j], edits[j].p_in);
                if (used >= edge_len * 0.88) {
                    edits[j].active = false;
                }
            }
        }
        for (size_t i = 0; i < n; i++) {
            if (!edits[i].active) {
                continue;
            }
            for (size_t k = i + 1; k < n; k++) {
                if (edits[k].active && dist_xy(edits[i].center, edits[k].center) <
                                           (edits[i].radius + edits[k].radius) * 1.02) {
                    edits[k].active = false;
                }
            }
        }
    }

    const Point start_pt =
        edits[0].active ? edits[0].p_out : Point(ring_xy[0][0], ring_xy[0][1], z_value);
    out.start_point = start_pt;
    Point cursor = start_pt;

    auto push_line = [&](const Point& target, bool limited) {
        if (cursor.distance(target) <= 1e-5) {
            return;
        }
        BtlContourSegment seg;
        seg.is_arc = false;
        seg.end_point = target;
        seg.face_limited = limited;
        seg.recess = apply_female_relief ? "noPassOver" : "";
        out.segments.push_back(seg);
        cursor = target;
    };

    auto push_relief_arcs = [&](const CornerEdit& edit, bool limited) {
        BtlContourSegment a1;
        a1.is_arc = true;
        a1.end_point = edit.vertex;
        a1.point_on_arc = edit.mid_1;
        a1.arc_center = edit.center;
        a1.arc_radius = edit.radius;
        a1.is_relief_arc = true;
        a1.face_limited = limited;
        a1.recess = "noPassOver";
        out.segments.push_back(a1);

        BtlContourSegment a2;
        a2.is_arc = true;
        a2.end_point = edit.p_out;
        a2.point_on_arc = edit.mid_2;
        a2.arc_center = edit.center;
        a2.arc_radius = edit.radius;
        a2.is_relief_arc = true;
        a2.face_limited = limited;
        a2.recess = "noPassOver";
        out.segments.push_back(a2);
        cursor = edit.p_out;
    };

    for (size_t i = 0; i < n; i++) {
        const size_t j = (i + 1) % n;
        const bool lim = i < edge_limited.size() ? edge_limited[i] : true;
        const Point next_target =
            edits[j].active ? edits[j].p_in : Point(ring_xy[j][0], ring_xy[j][1], z_value);
        push_line(next_target, lim);
        if (edits[j].active) {
            const bool next_lim = j < edge_limited.size() ? edge_limited[j] : true;
            push_relief_arcs(edits[j], lim && next_lim);
        }
    }

    if (cursor.distance(start_pt) > 1e-5) {
        push_line(start_pt, edge_limited.empty() ? true : edge_limited.back());
    }
    return out;
}

/// Converts a Plane (keeping the side its normal points toward, in PartRef) into a JackRafterCut on the best ReferenceSide 1..4 (or UserReferencePlane).
bool plane_to_jack_rafter_cut(
    const BtlPart& part,
    const Plane& kept_plane_part,
    const std::string& cut_name,
    const std::string& group_name,
    int process_id,
    std::vector<BtlUserPlane>& user_planes,
    BtlProcessing& out
) {
    const Vector n_part = kept_plane_part.z_axis().normalized();
    const Point p_part = kept_plane_part.origin();

    // Test whether this plane actually slices the stock box [0, L] x [0, H] x [0, W].
    double min_d = std::numeric_limits<double>::infinity();
    double max_d = -std::numeric_limits<double>::infinity();
    for (int ix = 0; ix < 2; ix++) {
        for (int iy = 0; iy < 2; iy++) {
            for (int iz = 0; iz < 2; iz++) {
                const Point corner(
                    ix ? part.length : 0.0, iy ? part.height : 0.0, iz ? part.width : 0.0
                );
                const double d = (corner - p_part).dot(n_part);
                min_d = std::min(min_d, d);
                max_d = std::max(max_d, d);
            }
        }
    }
    if (min_d >= -1e-3 || max_d <= 1e-3) {
        return false; // Either keeps everything or removes everything.
    }

    // Try standard ReferenceSides 1..4 first when the plane has a non-tiny X component.
    if (std::abs(n_part[0]) >= 0.12) {
        const bool orient_start =
            n_part[0] > 0.0; // Keeps +X -> trims start; keeps -X -> trims end.
        int best_side = -1;
        double best_score = std::numeric_limits<double>::infinity();
        double best_sx = 0.0;
        double best_angle = 90.0;
        double best_incl = 90.0;

        for (int side = 1; side <= 4; side++) {
            const BtlFrame rs = WoodBtl::reference_side_frame(part, side);
            const Vector n_rs = to_local_vec(rs, n_part);
            // From BTLx p. 10:
            // n_rs = (sin(Incl)*h_x, sin(Incl)*h_y, cos(Incl))
            // where h_start = (sin(A), -cos(A)), h_end = (-sin(A), -cos(A)).
            const double cos_incl = std::clamp(n_rs[2], -1.0, 1.0);
            const double sin_incl = std::hypot(n_rs[0], n_rs[1]);
            if (sin_incl < 0.02) {
                continue;
            }
            const double incl_deg = std::acos(cos_incl) * RAD_TO_DEG;
            if (incl_deg < 0.5 || incl_deg > 179.5) {
                continue;
            }
            const double hx = n_rs[0] / sin_incl;
            const double hy = n_rs[1] / sin_incl;
            const double sin_a = orient_start ? hx : -hx;
            const double cos_a = -hy;
            if (sin_a <= 0.01) {
                continue; // Angle must lie in (0.1, 179.9), so sin(Angle) > 0.
            }
            const double angle_deg = std::atan2(sin_a, cos_a) * RAD_TO_DEG;
            if (angle_deg < 0.5 || angle_deg > 179.5) {
                continue;
            }
            // Intersect plane with the reference edge (Y_rs = 0, Z_rs = 0):
            // (Origin_rs + sx * x_rs - p_part) . n_part = 0 => sx = ((p_part - Origin_rs) . n_part) / n_rs[0]
            if (std::abs(n_rs[0]) < 1e-4) {
                continue;
            }
            const double sx = (p_part - rs.origin).dot(n_part) / n_rs[0];
            if (sx < -95000.0 || sx > 95000.0) {
                continue;
            }
            const double score = std::abs(sx - 0.5 * part.length) +
                                 (side == 3 ? 0.0 : 5.0); // Prefer RS 3 top when clean.
            if (score < best_score) {
                best_score = score;
                best_side = side;
                best_sx = sx;
                best_angle = angle_deg;
                best_incl = incl_deg;
            }
        }

        if (best_side != -1) {
            out = BtlProcessing{};
            out.kind = BtlProcessingKind::jack_rafter_cut;
            out.name = cut_name;
            out.group_name = group_name;
            out.process_id = process_id;
            out.reference_plane_id = best_side;
            out.orientation_start = orient_start;
            out.start_x = best_sx;
            out.start_y = 0.0;
            out.start_depth = 0.0;
            out.angle = clamp_angle(best_angle);
            out.inclination = clamp_angle(best_incl);
            return true;
        }
    }

    // General half-space plane (including pure side/top bevel rips!): define a UserReferencePlane
    // whose +X_rp = n_part (pointing into the kept wood!) and origin on p_part, so a square
    // JackRafterCut (Orientation="start", StartX=0, Angle=90, Inclination=90) trims x_rp < 0 exactly!
    const int up_id = 100 + static_cast<int>(user_planes.size());
    const Vector y_hint =
        std::abs(n_part.dot(Vector::y_axis())) < 0.9 ? Vector::y_axis() : Vector::z_axis();
    const BtlFrame up_frame = make_right_handed_frame(p_part, n_part, y_hint);
    user_planes.push_back(BtlUserPlane{up_id, up_frame});

    out = BtlProcessing{};
    out.kind = BtlProcessingKind::jack_rafter_cut;
    out.name = cut_name;
    out.group_name = group_name;
    out.process_id = process_id;
    out.reference_plane_id = up_id;
    out.orientation_start = true;
    out.start_x = 0.0;
    out.start_y = 0.0;
    out.start_depth = 0.0;
    out.angle = 90.0;
    out.inclination = 90.0;
    return true;
}

/// Reconstructs the kept half-space Plane (in PartRef) of a JackRafterCut from its BTLx parameters.
Plane jack_rafter_cut_plane(const BtlPart& part, const BtlProcessing& proc) {
    const BtlFrame rs = WoodBtl::resolve_plane(part, proc.reference_plane_id);
    const Point ref = from_local(rs, Point(proc.start_x, proc.start_y, -proc.start_depth));
    const double a = proc.angle * DEG_TO_RAD;
    const double inc = proc.inclination * DEG_TO_RAD;
    const double hx = proc.orientation_start ? std::sin(a) : -std::sin(a);
    const double hy = -std::cos(a);
    const Vector n_rs(std::sin(inc) * hx, std::sin(inc) * hy, std::cos(inc));
    return Plane::from_point_normal(ref, from_local_vec(rs, n_rs).normalized());
}

/// Converts a Drill (in PartRef) clipped to stock into a BTLx <Drilling> on RS 1..6 (or UserReferencePlane).
bool drill_to_btl(
    const BtlPart& part,
    const Line& segment_part,
    double radius,
    bool through_exit,
    const std::string& drill_name,
    const std::string& group_name,
    int process_id,
    std::vector<BtlUserPlane>& user_planes,
    BtlProcessing& out
) {
    const Vector delta = segment_part.to_vector();
    const double slant_len = delta.magnitude();
    if (slant_len <= 1e-3 || radius <= 1e-4) {
        return false;
    }
    Point p_entry = segment_part.start();
    Point p_end = segment_part.end();
    Vector dir = delta / slant_len;

    // Pick the standard ReferenceSide 1..6 whose face plane is closest to p_entry (or p_end, flipping direction!)
    // and whose outward normal z_rs opposes dir (dir . z_rs < -0.2).
    int best_side = -1;
    double best_dist = std::numeric_limits<double>::infinity();
    bool flip = false;

    for (int pass = 0; pass < 2; pass++) {
        const Point cand_entry = pass == 0 ? p_entry : p_end;
        const Vector cand_dir = pass == 0 ? dir : -dir;
        for (int side = 1; side <= 6; side++) {
            const BtlFrame rs = WoodBtl::reference_side_frame(part, side);
            const double dz_dir = cand_dir.dot(rs.z_axis);
            if (dz_dir > -0.22) {
                continue;
            }
            const Point loc = to_local(rs, cand_entry);
            const double face_dist = std::abs(loc[2]) - (side == 3 ? 0.02 : 0.0);
            if (face_dist < best_dist) {
                best_dist = face_dist;
                best_side = side;
                flip = (pass == 1);
            }
        }
    }

    if (flip) {
        std::swap(p_entry, p_end);
        dir = -dir;
    }

    int plane_id = best_side;
    BtlFrame rs;
    if (best_side != -1 && best_dist <= 0.5) {
        rs = WoodBtl::reference_side_frame(part, best_side);
        // Extend entry back onto the exact ReferenceSide plane z_rs = 0 so the bore starts cleanly on the surface.
        const Point loc_entry = to_local(rs, p_entry);
        const Vector loc_dir = to_local_vec(rs, dir);
        if (std::abs(loc_dir[2]) > 1e-4 && loc_entry[2] < 0.0) {
            const double t_back = -loc_entry[2] / loc_dir[2];
            p_entry = p_entry + dir * t_back;
        }
    } else {
        // Internal or grazing bore: anchor a UserReferencePlane directly at p_entry with outward normal -dir!
        plane_id = 100 + static_cast<int>(user_planes.size());
        rs = make_frame_from_normal(p_entry, -dir, Vector::x_axis());
        user_planes.push_back(BtlUserPlane{plane_id, rs});
    }

    const Point loc_start = to_local(rs, p_entry);
    const Point loc_end = to_local(rs, p_end);
    const Vector d_rs = to_local_vec(rs, dir).normalized();

    // BTLx p. 48:
    // d_rs = (cos(Incl)*(-cos(Angle)), cos(Incl)*sin(Angle), -sin(Incl))
    // where Inclination in [0.1, 179.9] (90 = perpendicular along -z_rs) and Angle in [0, 360).
    const double sin_incl = std::clamp(-d_rs[2], 0.002, 1.0);
    const double horiz = std::hypot(d_rs[0], d_rs[1]);
    double incl_deg = 90.0;
    double angle_deg = 0.0;
    if (horiz > 1e-5) {
        incl_deg = std::atan2(sin_incl, horiz) *
                   RAD_TO_DEG; // Note: cos(Incl) >= 0 since Angle covers 0..360!
        angle_deg = std::atan2(d_rs[1], -d_rs[0]) * RAD_TO_DEG;
        if (angle_deg < 0.0) {
            angle_deg += 360.0;
        }
    }
    const double ortho_depth = std::max(0.1, -loc_end[2]);

    out = BtlProcessing{};
    out.kind = BtlProcessingKind::drilling;
    out.name = drill_name;
    out.group_name = group_name;
    out.process_id = process_id;
    out.reference_plane_id = plane_id;
    out.start_x = loc_start[0];
    out.start_y = loc_start[1];
    out.angle = std::clamp(angle_deg, 0.0, 360.0);
    out.inclination = clamp_angle(incl_deg);
    out.depth_limited = !through_exit;
    out.depth = ortho_depth;
    out.diameter = 2.0 * radius;
    return true;
}

/// Reconstructs a Drill (in PartRef) directly from a BTLx <Drilling> processing.
Drill btl_to_drill(const BtlPart& part, const BtlProcessing& proc) {
    const BtlFrame rs = WoodBtl::resolve_plane(part, proc.reference_plane_id);
    const double ang = proc.angle * DEG_TO_RAD;
    const double inc = proc.inclination * DEG_TO_RAD;
    const Vector h_rs(-std::cos(ang), std::sin(ang), 0.0);
    const Vector d_rs = (h_rs * std::cos(inc) - Vector(0.0, 0.0, 1.0) * std::sin(inc)).normalized();
    const Point p0_rs(proc.start_x, proc.start_y, 0.0);
    const double sin_inc = std::max(1e-3, std::sin(inc));
    const double max_diag = std::hypot(part.length, std::hypot(part.height, part.width)) + 50.0;
    const double slant = proc.depth_limited ? (proc.depth / sin_inc) : max_diag;
    const Point start_part = from_local(rs, p0_rs - d_rs * 2.0);
    const Point end_part =
        from_local(rs, p0_rs + d_rs * (slant + (proc.depth_limited ? 0.0 : 4.0)));
    return Drill{Line::from_points(start_part, end_part), 0.5 * proc.diameter};
}

/// Checks whether a closed planar-faced mesh piece is a right prism along some unit axis `out_axis`.
/// Always prefers standard 3-axis PartRef axes (±X, ±Y, ±Z); on plates prefers ±Y (RS 3/1), and on beams prefers
/// ±Y (RS 3/1) when the piece is a full-width stopped step (<Lap>).
bool detect_right_prism(
    const std::vector<PlanarFace>& faces,
    Vector& out_axis,
    std::vector<Point>& out_loop_xy,
    std::vector<std::vector<Point>>& out_holes_xy,
    BtlFrame& out_frame,
    double& out_depth,
    const BtlPart* part_hint = nullptr,
    const std::function<bool(const Point&)>* is_wood_fn = nullptr
) {
    (void)is_wood_fn;
    if (faces.size() < 5) {
        return false;
    }
    bool found = false;
    double best_score = -1e30;
    for (size_t i = 0; i < faces.size(); i++) {
        const Vector cand = faces[i].normal.normalized();
        bool has_opp = false;
        bool all_ortho_or_cap = true;
        int cap_count = 0;
        for (size_t j = 0; j < faces.size(); j++) {
            const double dot = faces[j].normal.dot(cand);
            if (std::abs(dot) > 1.0 - 5e-4) {
                cap_count++;
                if (dot < -0.999) {
                    has_opp = true;
                }
            } else if (std::abs(dot) > 2e-3) {
                all_ortho_or_cap = false;
                break;
            }
        }
        if (!all_ortho_or_cap || !has_opp || cap_count != 2) {
            continue;
        }
        // Found exact right prism! Pick the cap whose outward normal is +cand as top entry face (z = 0).
        const PlanarFace& top_cap = faces[i];
        double z_top = -std::numeric_limits<double>::infinity();
        double z_bot = std::numeric_limits<double>::infinity();
        double min_px = 1e30, max_px = -1e30;
        double min_py = 1e30, max_py = -1e30;
        double min_pz = 1e30, max_pz = -1e30;
        for (const PlanarFace& f : faces) {
            for (const Point& pt : f.points) {
                const double z = (pt - top_cap.points.front()).dot(cand);
                z_top = std::max(z_top, z);
                z_bot = std::min(z_bot, z);
                min_px = std::min(min_px, pt[0]);
                max_px = std::max(max_px, pt[0]);
                min_py = std::min(min_py, pt[1]);
                max_py = std::max(max_py, pt[1]);
                min_pz = std::min(min_pz, pt[2]);
                max_pz = std::max(max_pz, pt[2]);
            }
        }
        const double depth = z_top - z_bot;
        if (depth <= 1e-3) {
            continue;
        }
        const Point origin = top_cap.points.front() + cand * z_top;
        const BtlFrame cand_frame = make_frame_from_normal(origin, cand, top_cap.x);
        std::vector<Point> proj;
        for (const Point& pt : top_cap.points) {
            const Point loc = to_local(cand_frame, pt);
            proj.emplace_back(loc[0], loc[1], 0.0);
        }
        proj = clean_closed_ring(proj);
        if (proj.size() < 3) {
            continue;
        }
        if (signed_area_xy(proj) < 0.0) {
            std::reverse(proj.begin(), proj.end());
        }
        std::vector<std::vector<Point>> cand_holes;
        for (const std::vector<Point>& h : top_cap.holes) {
            std::vector<Point> hp;
            for (const Point& pt : h) {
                const Point loc = to_local(cand_frame, pt);
                hp.emplace_back(loc[0], loc[1], 0.0);
            }
            hp = clean_closed_ring(hp);
            if (hp.size() >= 3) {
                if (signed_area_xy(hp) > 0.0) {
                    std::reverse(hp.begin(), hp.end()); // Inner island clockwise.
                }
                cand_holes.push_back(std::move(hp));
            }
        }

        if (!part_hint) {
            out_axis = cand;
            out_frame = cand_frame;
            out_depth = depth;
            out_loop_xy = std::move(proj);
            out_holes_xy = std::move(cand_holes);
            return true;
        }

        // Strongly prefer standard 3-axis PartRef axes (±X, ±Y, ±Z) over slanted faces!
        double score =
            -1e-4 * static_cast<double>(i); // Preserve deterministic original order on ties.
        const bool is_x = std::abs(cand[0]) > 1.0 - 1e-5;
        const bool is_y = std::abs(cand[1]) > 1.0 - 1e-5;
        const bool is_z = std::abs(cand[2]) > 1.0 - 1e-5;
        if (is_x || is_y || is_z) {
            score += 1000.0;
        }
        if (part_hint->is_plate && is_y) {
            score += 500.0 + (cand[1] > 0.999 ? 25.0 : 0.0); // Prefer top setup RS 3 over RS 1.
        } else if (!part_hint->is_plate && faces.size() == 6 && is_y) {
            // Full-width stopped step on a beam (e.g. half-lap / cross-lap): prefer RS 3 / RS 1 so it becomes a Tier 1 <Lap>!
            const bool full_width = (min_pz <= 0.25 && max_pz >= part_hint->width - 0.25);
            const bool flush_y =
                (cand[1] > 0.999 && std::abs(max_py - part_hint->height) <= 0.25 && min_py > 0.5) ||
                (cand[1] < -0.999 && std::abs(min_py) <= 0.25 && max_py < part_hint->height - 0.5);
            if (full_width && flush_y) {
                score += 50.0;
            }
        }

        if (!found || score > best_score) {
            found = true;
            best_score = score;
            out_axis = cand;
            out_frame = cand_frame;
            out_depth = depth;
            out_loop_xy = std::move(proj);
            out_holes_xy = std::move(cand_holes);
        }
    }
    return found;
}

/// Checks whether a closed mesh piece is a ruled prism between two parallel cap faces with matched vertex count,
/// picking the parallel cap pair with the best open-air CNC entry and standard ReferenceSide alignment.
bool detect_ruled_dual_prism(
    const Mesh& piece,
    const std::vector<PlanarFace>& faces,
    const BtlPart* part_hint,
    const std::function<bool(const Point&)>& is_wood_fn,
    BtlFrame& out_frame,
    std::vector<Point>& out_top_loop,
    std::vector<Point>& out_bot_loop
) {
    if (faces.size() < 5) {
        return false;
    }
    const double v_piece = compute_volume(piece);
    if (v_piece <= 1e-3) {
        return false;
    }
    bool found = false;
    double best_score = -1e30;

    for (size_t i = 0; i < faces.size(); i++) {
        for (size_t j = i + 1; j < faces.size(); j++) {
            if (faces[i].normal.dot(faces[j].normal) > -1.0 + 1e-3) {
                continue;
            }
            if (!faces[i].holes.empty() || !faces[j].holes.empty()) {
                continue;
            }
            // Test both (i -> j) and (j -> i) so +z points out of the open entry face.
            for (int dir = 0; dir < 2; dir++) {
                const PlanarFace& cap_top = (dir == 0) ? faces[i] : faces[j];
                const PlanarFace& cap_bot = (dir == 0) ? faces[j] : faces[i];
                const Vector z_dir = cap_top.normal.normalized();
                const BtlFrame frame =
                    make_frame_from_normal(cap_top.points.front(), z_dir, cap_top.x);
                std::vector<Point> top_pts;
                for (const Point& p : cap_top.points) {
                    top_pts.push_back(to_local(frame, p));
                }
                std::vector<Point> bot_pts;
                for (const Point& p : cap_bot.points) {
                    bot_pts.push_back(to_local(frame, p));
                }
                top_pts = clean_closed_ring(top_pts);
                bot_pts = clean_closed_ring(bot_pts);
                if (top_pts.size() < 3 || top_pts.size() != bot_pts.size()) {
                    continue;
                }
                if (signed_area_xy(top_pts) < 0.0) {
                    std::reverse(top_pts.begin(), top_pts.end());
                }
                if (signed_area_xy(bot_pts) < 0.0) {
                    std::reverse(bot_pts.begin(), bot_pts.end());
                }
                // Cyclic-shift bot_pts to minimize total squared XY distance to top_pts.
                const size_t n = top_pts.size();
                size_t best_shift = 0;
                double best_cost = std::numeric_limits<double>::infinity();
                for (size_t shift = 0; shift < n; shift++) {
                    double cost = 0.0;
                    for (size_t k = 0; k < n; k++) {
                        const Point& a = top_pts[k];
                        const Point& b = bot_pts[(k + shift) % n];
                        cost += (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]);
                    }
                    if (cost < best_cost) {
                        best_cost = cost;
                        best_shift = shift;
                    }
                }
                std::vector<Point> aligned_bot(n);
                for (size_t k = 0; k < n; k++) {
                    aligned_bot[k] = bot_pts[(k + best_shift) % n];
                }
                // Verify every side wall quad (top[k], top[k+1], bot[k+1], bot[k]) is planar (no warped diagonal fold)
                // and lofting aligned_bot -> top_pts reproduces `piece` symmetrically within 0.2%.
                std::vector<Point> w_top;
                std::vector<Point> w_bot;
                for (size_t k = 0; k <= n; k++) {
                    w_top.push_back(from_local(frame, top_pts[k % n]));
                    w_bot.push_back(from_local(frame, aligned_bot[k % n]));
                }
                bool walls_planar = true;
                for (size_t k = 0; k < n; k++) {
                    const Vector n_w = (w_top[k + 1] - w_top[k]).cross(w_bot[k] - w_top[k]);
                    if (n_w.magnitude() > EPS &&
                        std::abs((w_bot[k + 1] - w_top[k]).dot(n_w.normalized())) > 0.05) {
                        walls_planar = false;
                        break;
                    }
                }
                if (!walls_planar) {
                    continue;
                }
                const Mesh loft = loft_stations({Polyline(w_bot), Polyline(w_top)});
                if (loft.number_of_faces() == 0) {
                    continue;
                }
                const double v_loft = compute_volume(loft);
                if (std::abs(v_piece - v_loft) > 2e-3 * v_piece) {
                    continue;
                }
                const Mesh diff = solid_boolean(piece, loft, SolidOperation::subtract);
                if (diff.number_of_faces() > 0 && compute_volume(diff) > 2e-3 * v_piece) {
                    continue;
                }
                const Mesh diff_rev = solid_boolean(loft, piece, SolidOperation::subtract);
                if (diff_rev.number_of_faces() > 0 && compute_volume(diff_rev) > 2e-3 * v_piece) {
                    continue;
                }

                double score = 0.0;
                if (is_wood_fn) {
                    const Point c_top_w = Point::centroid(cap_top.points);
                    const Point c_bot_w = Point::centroid(cap_bot.points);
                    if (!is_wood_fn(c_top_w + z_dir * 1.0)) {
                        score += 100.0;
                    }
                    if (!is_wood_fn(c_bot_w - z_dir * 1.0)) {
                        score += 50.0;
                    }
                }
                if (part_hint) {
                    for (int side = 1; side <= 6; side++) {
                        const BtlFrame rs = WoodBtl::reference_side_frame(*part_hint, side);
                        if (z_dir.dot(rs.z_axis) > 1.0 - 1e-5) {
                            score += 20.0;
                            if (part_hint->is_plate && (side == 3 || side == 1)) {
                                score += 15.0;
                            }
                            if (std::abs(to_local(rs, frame.origin)[2]) <= 0.2) {
                                score += 15.0;
                            }
                        }
                    }
                }

                if (score > best_score) {
                    best_score = score;
                    out_frame = frame;
                    out_top_loop = std::move(top_pts);
                    out_bot_loop = std::move(aligned_bot);
                    found = true;
                }
            }
        }
    }
    return found;
}

/// Picks a matching ReferenceSide 1..6 when frame's outward normal aligns with z_rs and origin sits on z_rs = 0, else allocates a UserReferencePlane.
int bind_plane_frame(
    const BtlPart& part,
    const BtlFrame& desired,
    std::vector<BtlUserPlane>& user_planes,
    BtlFrame& actual_frame
) {
    for (int side = 1; side <= 6; side++) {
        const BtlFrame rs = WoodBtl::reference_side_frame(part, side);
        if (desired.z_axis.dot(rs.z_axis) > 1.0 - 1e-5) {
            const Point loc = to_local(rs, desired.origin);
            if (std::abs(loc[2]) <= 1e-3) {
                actual_frame = rs;
                return side;
            }
        }
    }
    for (const BtlUserPlane& up : user_planes) {
        if (desired.z_axis.dot(up.frame.z_axis) > 1.0 - 1e-5) {
            const Point loc = to_local(up.frame, desired.origin);
            if (std::abs(loc[2]) <= 1e-3) {
                actual_frame = up.frame;
                return up.id;
            }
        }
    }
    const int id = 100 + static_cast<int>(user_planes.size());
    user_planes.push_back(BtlUserPlane{id, desired});
    actual_frame = desired;
    return id;
}

} // namespace

// ═══════════════════════════════════════════════════════════════════════════
// Public enums and static frames
// ═══════════════════════════════════════════════════════════════════════════

std::string_view to_string(Fabricability fabricability) {
    static constexpr std::array<std::string_view, 3> NAMES = {
        "three_axis",
        "five_axis",
        "manual_chisel",
    };
    const size_t idx = static_cast<size_t>(fabricability);
    return idx < NAMES.size() ? NAMES[idx] : "five_axis";
}

BtlFrame WoodBtl::reference_side_frame(const BtlPart& part, int side) {
    const double L = part.length;
    const double H = part.height;
    const double W = part.width;
    switch (side) {
    case 1: // Bottom (Y = 0), RE 1 = (X, 0, 0), outward normal -Y
        return BtlFrame{
            Point(0.0, 0.0, 0.0),
            Vector(1.0, 0.0, 0.0),
            Vector(0.0, 0.0, 1.0),
            Vector(0.0, -1.0, 0.0)
        };
    case 2: // Back (Z = 0), RE 2 = (X, H, 0), outward normal -Z
        return BtlFrame{
            Point(0.0, H, 0.0),
            Vector(1.0, 0.0, 0.0),
            Vector(0.0, -1.0, 0.0),
            Vector(0.0, 0.0, -1.0)
        };
    case 3: // Top (Y = H), RE 3 = (X, H, W), outward normal +Y
        return BtlFrame{
            Point(0.0, H, W), Vector(1.0, 0.0, 0.0), Vector(0.0, 0.0, -1.0), Vector(0.0, 1.0, 0.0)
        };
    case 4: // Front (Z = W), RE 4 = (X, 0, W), outward normal +Z
        return BtlFrame{
            Point(0.0, 0.0, W), Vector(1.0, 0.0, 0.0), Vector(0.0, 1.0, 0.0), Vector(0.0, 0.0, 1.0)
        };
    case 5: // Start end-grain (X = 0), origin (0, 0, 0), outward normal -X
        return BtlFrame{
            Point(0.0, 0.0, 0.0),
            Vector(0.0, 0.0, 1.0),
            Vector(0.0, 1.0, 0.0),
            Vector(-1.0, 0.0, 0.0)
        };
    case 6: // End end-grain (X = L), origin (L, H, 0), outward normal +X
        return BtlFrame{
            Point(L, H, 0.0), Vector(0.0, 0.0, 1.0), Vector(0.0, -1.0, 0.0), Vector(1.0, 0.0, 0.0)
        };
    default:
        return BtlFrame{
            Point(0.0, H, W), Vector(1.0, 0.0, 0.0), Vector(0.0, 0.0, -1.0), Vector(0.0, 1.0, 0.0)
        };
    }
}

BtlFrame WoodBtl::resolve_plane(const BtlPart& part, int reference_plane_id) {
    if (reference_plane_id >= 1 && reference_plane_id <= 6) {
        return reference_side_frame(part, reference_plane_id);
    }
    for (const BtlUserPlane& up : part.user_planes) {
        if (up.id == reference_plane_id) {
            return up.frame;
        }
    }
    return reference_side_frame(part, 3);
}

// ═══════════════════════════════════════════════════════════════════════════
// WoodBtl recipe constructor
// ═══════════════════════════════════════════════════════════════════════════

WoodBtl::WoodBtl(const WoodSession& scene, const BtlOptions& given_options)
    : options(given_options), _project_name(scene.name.empty() ? "wood_project" : scene.name),
      _project_guid(braced_guid(scene.guid())) {

    // stock parts: one BtlPart per timber member or wooden connector piece, in its PartRef frame
    std::pair<std::vector<BtlPart>, std::vector<SourceMember>> built = compute_stock_parts(scene);
    _parts = std::move(built.first);
    const std::vector<SourceMember> members = std::move(built.second);

    // raw parts: unprocessed stock meshes attached to EdgeRawElement members
    _raw_parts = compute_raw_parts(_parts, members);

    // joint processings: plane cuts, drills, Tier 1 macros and Tier 2/3 contours with female corner reliefs
    compute_joint_processings(scene, _parts, members);

    // composites: session groups and assembly modules
    _composites = compute_composites(scene, _parts);

    // overall scene fabricability: worst case across all exported parts
    _fabricability = compute_overall_fabricability(_parts);

    // CNC toolpaths: cutter centerlines, multi-pass step-downs, saw kerfs and drill plunges
    _toolpaths = compute_toolpaths(_parts);

    // serialized files: schema-valid BTLx XML and classic BTL V10.6 fixed-point ASCII
    _btlx = compute_btlx_xml();
    _btl = compute_btl_ascii();
}

// ═══════════════════════════════════════════════════════════════════════════
// Step 1 - Stock parts and PartRef frames
// ═══════════════════════════════════════════════════════════════════════════

std::pair<std::vector<BtlPart>, std::vector<WoodBtl::SourceMember>>
WoodBtl::compute_stock_parts(const WoodSession& scene) const {
    std::vector<BtlPart> parts;
    std::vector<SourceMember> members;

    const std::vector<std::shared_ptr<Element>> world = scene.world_elements();
    int next_member_no = 1;
    int next_uid = 1;

    for (const std::shared_ptr<Element>& element : world) {
        if (!element) {
            continue;
        }
        const bool is_conn_part =
            std::dynamic_pointer_cast<JointConnectorPartElement>(element) != nullptr;
        const bool is_joint = std::dynamic_pointer_cast<JointElement>(element) != nullptr;
        const bool is_support = std::dynamic_pointer_cast<NodeSupportElement>(element) != nullptr;
        if ((is_joint && !is_conn_part) || is_support) {
            continue;
        }

        const WoodElement* wood_el = dynamic_cast<const WoodElement*>(element.get());
        const Mesh uncut_stock = wood_el ? wood_el->stock_mesh() : element->element_geometry_mesh();
        const Mesh& cut_model = element->model_geometry_mesh();
        if (uncut_stock.number_of_vertices() == 0 && cut_model.number_of_vertices() == 0) {
            continue;
        }

        // Determine natural local axes (x = Length, y = Height, z = Width).
        Vector x_dir = Vector::x_axis();
        Vector y_dir = Vector::y_axis();
        bool is_plate = false;
        bool is_round = false;
        double round_rad = 0.0;

        if (const auto* plate = dynamic_cast<const FacePlanarElement*>(element.get())) {
            is_plate = true;
            if (plate->polylines.size() >= 2 && plate->polylines[0].point_count() >= 3) {
                const std::vector<Point> pts0 = plate->polylines[0].get_points();
                const std::vector<Point> pts1 = plate->polylines[1].get_points();
                Vector n_face = compute_newell(pts0);
                if (n_face.magnitude() <= EPS && plate->planes.size() >= 2) {
                    n_face = plate->planes[1].z_axis();
                }
                if (n_face.magnitude() > EPS) {
                    n_face = n_face.normalized();
                    if (n_face.dot(Point::centroid(pts1) - Point::centroid(pts0)) < 0.0) {
                        n_face = -n_face;
                    }
                    y_dir = n_face;
                } else {
                    const Vector off = pts1[0] - pts0[0];
                    y_dir = off.magnitude() > EPS ? off.normalized() : Vector::z_axis();
                }
                Vector edge = pts0[1] - pts0[0];
                edge = edge - y_dir * edge.dot(y_dir);
                x_dir = edge.magnitude() > EPS ? edge.normalized() : Vector::x_axis();
            } else if (const std::optional<Plane> bp = plate->base_plane()) {
                x_dir = bp->x_axis();
                y_dir = bp->z_axis();
            }
        } else if (const auto* beam = dynamic_cast<const EdgeStraightElement*>(element.get())) {
            const Vector chord = beam->chord().to_vector();
            x_dir = chord.magnitude() > EPS ? chord.normalized() : Vector::x_axis();
            if (!beam->directions.empty() && beam->directions[0].magnitude() > EPS) {
                y_dir = beam->directions[0];
            } else if (const std::optional<Plane> bp = beam->base_plane()) {
                y_dir = bp->y_axis();
            } else {
                y_dir = std::abs(x_dir.dot(Vector::z_axis())) < 0.9 ? Vector::z_axis()
                                                                    : Vector::y_axis();
            }
            if (beam->round_radius > 0.0 &&
                dynamic_cast<const EdgeRawElement*>(element.get()) == nullptr) {
                is_round = true;
                round_rad = beam->round_radius;
            }
        } else if (const auto* var_beam = dynamic_cast<const EdgeVariableElement*>(element.get())) {
            const Vector chord = var_beam->axis.to_vector();
            x_dir = chord.magnitude() > EPS ? chord.normalized() : Vector::x_axis();
            if (const std::optional<Plane> bp = var_beam->base_plane()) {
                y_dir = bp->y_axis();
            }
        } else if (const auto* curved = dynamic_cast<const EdgeCurvedElement*>(element.get())) {
            const Point c0 = curved->centreline.point_at_start();
            const Point c1 = curved->centreline.point_at_end();
            x_dir = (c1 - c0).magnitude() > EPS ? (c1 - c0).normalized() : Vector::x_axis();
            if (const std::optional<Plane> bp = curved->base_plane()) {
                y_dir = bp->y_axis();
            }
        } else if (const auto* block = dynamic_cast<const NodeBlockElement*>(element.get())) {
            if (block->loops.size() >= 2 && block->loops[0].point_count() >= 3) {
                const std::vector<Point> pts0 = block->loops[0].get_points();
                const std::vector<Point> pts1 = block->loops[1].get_points();
                Vector n_face = compute_newell(pts0);
                if (n_face.magnitude() > EPS) {
                    n_face = n_face.normalized();
                    if (n_face.dot(Point::centroid(pts1) - Point::centroid(pts0)) < 0.0) {
                        n_face = -n_face;
                    }
                    y_dir = n_face;
                } else {
                    const Vector off = pts1[0] - pts0[0];
                    y_dir = off.magnitude() > EPS ? off.normalized() : Vector::z_axis();
                }
                Vector edge = pts0[1] - pts0[0];
                edge = edge - y_dir * edge.dot(y_dir);
                x_dir = edge.magnitude() > EPS ? edge.normalized() : Vector::x_axis();
            }
        } else if (
            const auto* cpart = dynamic_cast<const JointConnectorPartElement*>(element.get())
        ) {
            const std::vector<std::array<Polyline, 2>>& bodies = cpart->parts;
            if (!bodies.empty() && bodies[0][0].point_count() >= 3) {
                const std::vector<Point> pts0 = bodies[0][0].get_points();
                const std::vector<Point> pts1 = bodies[0][1].get_points();
                Vector n_cap = compute_newell(pts0);
                const Vector span_vec = Point::centroid(pts1) - Point::centroid(pts0);
                if (n_cap.magnitude() > EPS) {
                    n_cap = n_cap.normalized();
                    if (n_cap.dot(span_vec) < 0.0) {
                        n_cap = -n_cap;
                    }
                } else {
                    n_cap = span_vec.magnitude() > EPS ? span_vec.normalized() : Vector::z_axis();
                }
                const double ortho_span = std::abs(span_vec.dot(n_cap));
                Vector edge = pts0[1] - pts0[0];
                edge = edge - n_cap * edge.dot(n_cap);
                const double edge_len = edge.magnitude();
                if (ortho_span > edge_len) {
                    // Long peg/wedge extruded between parallel end caps: X along cap normal (RS 5 -> RS 6)!
                    x_dir = n_cap;
                    y_dir = edge_len > EPS ? edge.normalized() : Vector::z_axis();
                } else {
                    // Flat key/plate between parallel major faces: Y along cap normal (RS 1 -> RS 3)!
                    is_plate = true;
                    y_dir = n_cap;
                    x_dir = edge_len > EPS ? edge.normalized() : Vector::x_axis();
                }
            }
        }

        const BtlFrame axes_only = make_right_handed_frame(Point(0.0, 0.0, 0.0), x_dir, y_dir);

        // Compute tight axis-aligned bounding box of stock + model in (x_p, y_p, z_p).
        double min_x = std::numeric_limits<double>::infinity();
        double min_y = std::numeric_limits<double>::infinity();
        double min_z = std::numeric_limits<double>::infinity();
        double max_x = -std::numeric_limits<double>::infinity();
        double max_y = -std::numeric_limits<double>::infinity();
        double max_z = -std::numeric_limits<double>::infinity();

        auto accumulate_mesh = [&](const Mesh& m) {
            for (const auto& kv : m.vertex) {
                const Point pt = kv.second.position();
                const double px = (pt - Point(0.0, 0.0, 0.0)).dot(axes_only.x_axis);
                const double py = (pt - Point(0.0, 0.0, 0.0)).dot(axes_only.y_axis);
                const double pz = (pt - Point(0.0, 0.0, 0.0)).dot(axes_only.z_axis);
                min_x = std::min(min_x, px);
                min_y = std::min(min_y, py);
                min_z = std::min(min_z, pz);
                max_x = std::max(max_x, px);
                max_y = std::max(max_y, py);
                max_z = std::max(max_z, pz);
            }
        };
        accumulate_mesh(uncut_stock);
        accumulate_mesh(cut_model);

        if (is_round && round_rad > 0.0) {
            if (const auto* beam = dynamic_cast<const EdgeStraightElement*>(element.get())) {
                const Point c_mid = beam->chord().point_at(0.5);
                const double cy = (c_mid - Point(0.0, 0.0, 0.0)).dot(axes_only.y_axis);
                const double cz = (c_mid - Point(0.0, 0.0, 0.0)).dot(axes_only.z_axis);
                min_y = cy - round_rad;
                max_y = cy + round_rad;
                min_z = cz - round_rad;
                max_z = cz + round_rad;
            }
        }

        const Point part_origin = Point(0.0, 0.0, 0.0) + axes_only.x_axis * min_x +
                                  axes_only.y_axis * min_y + axes_only.z_axis * min_z;
        const BtlFrame part_ref{part_origin, axes_only.x_axis, axes_only.y_axis, axes_only.z_axis};

        BtlPart part;
        part.single_member_number = next_member_no;
        part.order_number = next_member_no;
        next_member_no++;
        part.designation = element->name.empty()
                               ? fmt::format("member_{}", part.single_member_number)
                               : element->name;
        part.annotation = element->element_type_name();
        part.element_guid = element->guid();
        part.element_type = element->element_type_name();
        part.is_plate = is_plate;
        part.is_round = is_round;
        part.round_radius = round_rad;
        part.length = std::max(0.1, max_x - min_x);
        part.height = std::max(0.1, max_y - min_y);
        part.width = std::max(0.1, max_z - min_z);
        part.grain_direction = Vector(1.0, 0.0, 0.0);
        part.reference_side = 3;

        if (const auto* beam = dynamic_cast<const EdgeStraightElement*>(element.get())) {
            if (beam->extension > 0.0) {
                part.start_offset = beam->extension;
                part.end_offset = beam->extension;
            }
        }

        BtlPlacement placement;
        placement.guid = braced_guid(element->guid());
        placement.uid = next_uid++;
        placement.position = part_ref;
        part.transformations.push_back(placement);

        const Xform world_to_part = to_frame_xform(part_ref);
        const Xform part_to_world = from_frame_xform(part_ref);
        if (options.emit_x3d_shape ||
            dynamic_cast<const EdgeCurvedElement*>(element.get()) != nullptr ||
            dynamic_cast<const FaceCurvedElement*>(element.get()) != nullptr) {
            part.shape_mesh = cut_model.transformed(world_to_part);
        }

        // Round beam cross-section outline on RS 5 (Start face, two 180-deg arcs per BTLx manual p. 104).
        if (is_round && round_rad > 0.0) {
            BtlOutline round_outline;
            round_outline.reference_plane_id = 5;
            round_outline.process = false;
            round_outline.body.is_dual = false;
            round_outline.body.depth = part.length;
            round_outline.body.depth_bounded = false;
            const Point center_rs5(round_rad, round_rad, 0.0);
            const Point p_east(2.0 * round_rad, round_rad, 0.0);
            const Point p_north(round_rad, 2.0 * round_rad, 0.0);
            const Point p_west(0.0, round_rad, 0.0);
            const Point p_south(round_rad, 0.0, 0.0);
            round_outline.body.principal.start_point = p_east;
            BtlContourSegment top_half;
            top_half.is_arc = true;
            top_half.end_point = p_west;
            top_half.point_on_arc = p_north;
            top_half.arc_center = center_rs5;
            top_half.arc_radius = round_rad;
            BtlContourSegment bot_half;
            bot_half.is_arc = true;
            bot_half.end_point = p_east;
            bot_half.point_on_arc = p_south;
            bot_half.arc_center = center_rs5;
            bot_half.arc_radius = round_rad;
            round_outline.body.principal.segments = {top_half, bot_half};
            part.outlines.push_back(std::move(round_outline));
        } else if (const auto* beam = dynamic_cast<const EdgeStraightElement*>(element.get())) {
            // Custom non-rectangular beam profile on RS 5.
            if (!beam->profile.empty() &&
                dynamic_cast<const EdgeRawElement*>(element.get()) == nullptr) {
                const std::vector<Polyline> secs = beam->sections();
                if (!secs.empty()) {
                    const BtlFrame rs5 = reference_side_frame(part, 5);
                    std::vector<Point> ring;
                    for (const Point& wp : secs.front().get_points()) {
                        const Point pp = to_local(part_ref, wp);
                        const Point rp = to_local(rs5, pp);
                        ring.emplace_back(rp[0], rp[1], 0.0);
                    }
                    ring = clean_closed_ring(ring);
                    if (ring.size() >= 3) {
                        const double box_area = part.width * part.height;
                        const double poly_area = std::abs(signed_area_xy(ring));
                        if (std::abs(poly_area - box_area) > 1e-2 * box_area) {
                            if (signed_area_xy(ring) < 0.0) {
                                std::reverse(ring.begin(), ring.end());
                            }
                            BtlOutline prof_outline;
                            prof_outline.reference_plane_id = 5;
                            prof_outline.process = true;
                            prof_outline.body.is_dual = false;
                            prof_outline.body.depth = part.length;
                            prof_outline.body.depth_bounded = false;
                            prof_outline.body.principal =
                                build_contour_with_relief(ring, 0.0, false, 0.0, {}, {});
                            part.outlines.push_back(std::move(prof_outline));
                        }
                    }
                }
            }
        }

        // Curved freeform surfaces (EdgeCurvedElement and FaceCurvedElement): emit <FreeSurface> NURBS patches!
        if (dynamic_cast<const EdgeCurvedElement*>(element.get()) != nullptr ||
            dynamic_cast<const FaceCurvedElement*>(element.get()) != nullptr) {
            part.fabricability = Fabricability::five_axis;
            const BRep uncut_brep = element->element_geometry_brep();
            int pid = 1;
            for (const Surface& surf : uncut_brep.m_surfaces) {
                const NurbsSurface ns = surf.nurbs().transformed(world_to_part);
                if (!ns.is_valid() || ns.is_planar()) {
                    continue;
                }
                BtlProcessing fs;
                fs.kind = BtlProcessingKind::free_surface;
                fs.name = fmt::format("FreeSurface_{}", pid);
                fs.process_id = pid++;
                fs.reference_plane_id = 3;
                fs.surface = ns;
                part.processings.push_back(std::move(fs));
            }
        }

        parts.push_back(std::move(part));
        members.push_back(
            SourceMember{
                element, element->guid(), part_ref, world_to_part, part_to_world, is_conn_part
            }
        );
    }

    // Also capture any loose JointPlateElement keys (e.g. side_side_rotated_keys, side_side_inplane_butterfly_keys, tooth_keys).
    for (const std::shared_ptr<JointPlateElement>& jp : scene.get_elements<JointPlateElement>()) {
        Mesh key = jp->key_mesh();
        if (key.number_of_faces() == 0 && jp->drill_axes().empty()) {
            const Mesh raw_bodies = jp->element_geometry_mesh();
            if (raw_bodies.number_of_faces() > 0) {
                for (const Mesh& piece : solid_pieces(raw_bodies)) {
                    key = key.number_of_faces() == 0
                              ? piece
                              : solid_boolean(key, piece, SolidOperation::add);
                }
            }
        }
        if (key.number_of_faces() == 0) {
            continue;
        }
        const Mesh world_key = key.transformed(scene.world_xform(jp->guid()));
        std::vector<Mesh> key_pieces = solid_pieces(world_key);
        for (Mesh& kp_item : key_pieces) {
            if (manifold_solid(kp_item)) {
                kp_item = solid_merged(kp_item);
            }
        }
        for (size_t ki = 0; ki < key_pieces.size(); ki++) {
            const Mesh& kp = key_pieces[ki];
            const std::vector<PlanarFace> kfaces = planar_faces(kp);
            Vector axis;
            std::vector<Point> loop_xy;
            std::vector<std::vector<Point>> holes_xy;
            BtlFrame pframe;
            double pdepth = 0.0;
            BtlFrame part_ref;
            if (detect_right_prism(kfaces, axis, loop_xy, holes_xy, pframe, pdepth)) {
                part_ref =
                    make_right_handed_frame(Point(0.0, 0.0, 0.0), pframe.x_axis, pframe.z_axis);
            } else {
                part_ref = make_right_handed_frame(
                    Point(0.0, 0.0, 0.0), Vector::x_axis(), Vector::y_axis()
                );
            }
            double min_x = 1e30, min_y = 1e30, min_z = 1e30;
            double max_x = -1e30, max_y = -1e30, max_z = -1e30;
            for (const auto& kv : kp.vertex) {
                const Point pt = kv.second.position();
                const double px = (pt - Point(0.0, 0.0, 0.0)).dot(part_ref.x_axis);
                const double py = (pt - Point(0.0, 0.0, 0.0)).dot(part_ref.y_axis);
                const double pz = (pt - Point(0.0, 0.0, 0.0)).dot(part_ref.z_axis);
                min_x = std::min(min_x, px);
                min_y = std::min(min_y, py);
                min_z = std::min(min_z, pz);
                max_x = std::max(max_x, px);
                max_y = std::max(max_y, py);
                max_z = std::max(max_z, pz);
            }
            part_ref.origin = Point(0.0, 0.0, 0.0) + part_ref.x_axis * min_x +
                              part_ref.y_axis * min_y + part_ref.z_axis * min_z;
            BtlPart kpart;
            kpart.single_member_number = next_member_no;
            kpart.order_number = next_member_no;
            next_member_no++;
            kpart.designation =
                fmt::format("{}_key_{}", jp->name.empty() ? "plate_joint" : jp->name, ki);
            kpart.annotation = "JointPlateKey";
            kpart.element_guid = jp->guid();
            kpart.element_type = "JointPlateKey";
            kpart.is_plate = true;
            kpart.length = std::max(0.1, max_x - min_x);
            kpart.height = std::max(0.1, max_y - min_y);
            kpart.width = std::max(0.1, max_z - min_z);
            BtlPlacement pl;
            pl.guid = braced_guid(jp->guid(), ki + 101);
            pl.uid = next_uid++;
            pl.position = part_ref;
            kpart.transformations.push_back(pl);
            auto block = std::make_shared<NodeBlockElement>(kp, kpart.designation);
            const Xform w2p = to_frame_xform(part_ref);
            const Xform p2w = from_frame_xform(part_ref);
            parts.push_back(std::move(kpart));
            members.push_back(SourceMember{block, block->guid(), part_ref, w2p, p2w, true});
        }
    }

    return {std::move(parts), std::move(members)};
}

// ═══════════════════════════════════════════════════════════════════════════
// Step 2 - Rawparts (EdgeRawElement scanned stock blanks)
// ═══════════════════════════════════════════════════════════════════════════

std::vector<BtlRawPart> WoodBtl::compute_raw_parts(
    const std::vector<BtlPart>& parts, const std::vector<SourceMember>& members
) const {
    std::vector<BtlRawPart> raws;
    int raw_no = 1000;
    int raw_uid = 10000;
    for (size_t i = 0; i < members.size(); i++) {
        const auto* raw_el = dynamic_cast<const EdgeRawElement*>(members[i].element.get());
        if (!raw_el || !raw_el->has_raw_mesh()) {
            continue;
        }
        BtlRawPart rp;
        rp.single_member_number = raw_no++;
        rp.designation = parts[i].designation + "_raw";
        rp.part_type = "blank";
        rp.length = parts[i].length;
        rp.height = parts[i].height;
        rp.width = parts[i].width;
        rp.transformation.guid = braced_guid(parts[i].element_guid, 9001);
        rp.transformation.uid = raw_uid++;
        rp.transformation.position = members[i].part_ref;
        rp.raw_mesh_local = raw_el->placed_raw_mesh().transformed(members[i].world_to_part);

        BtlPlacement pref;
        pref.guid = parts[i].transformations.front().guid;
        pref.uid = parts[i].transformations.front().uid;
        pref.position = BtlFrame{}; // Identity inside Rawpart since both share PartRef!
        rp.part_refs.push_back(pref);
        raws.push_back(std::move(rp));
    }
    return raws;
}

// ═══════════════════════════════════════════════════════════════════════════
// Step 3 - Joint & element processings (3-Tier Lowering + Female Dogbones)
// ═══════════════════════════════════════════════════════════════════════════

void WoodBtl::compute_joint_processings(
    const WoodSession& scene, std::vector<BtlPart>& parts, const std::vector<SourceMember>& members
) const {
    // Build fast lookup: target element GUID -> (is_female_target, joint_name, has_posts)
    struct JointRole {
        std::string name;
        bool is_female = false;
        bool has_posts = false;
    };

    std::unordered_map<std::string, std::vector<JointRole>> roles_by_target;
    std::unordered_map<std::string, JointRole> role_by_source_and_target;

    for (const std::shared_ptr<JointElement>& joint : scene.get_elements<JointElement>()) {
        if (!joint || std::dynamic_pointer_cast<JointConnectorPartElement>(joint)) {
            continue;
        }
        const std::string jname =
            !joint->design.empty() ? joint->design : (!joint->name.empty() ? joint->name : "joint");
        if (const auto jp = std::dynamic_pointer_cast<JointPlateElement>(joint)) {
            const bool has_plate_keys =
                jp->key_mesh().number_of_faces() > 0 ||
                (jp->drill_axes().empty() && jp->element_geometry_mesh().number_of_faces() > 0);
            for (const InteractionFeaturePlate& conn : jp->connections) {
                const std::string cname = !conn.name.empty() ? conn.name : jname;
                const bool is_keyed_conn =
                    has_plate_keys || (cname.find("_keys") != std::string::npos);
                if (!conn.element_a.empty()) {
                    roles_by_target[conn.element_a].push_back(
                        JointRole{cname, is_keyed_conn, false}
                    );
                    role_by_source_and_target[joint->guid() + ":" + conn.element_a] =
                        JointRole{cname, is_keyed_conn, false};
                }
                if (!conn.element_b.empty()) {
                    roles_by_target[conn.element_b].push_back(JointRole{cname, true, false});
                    role_by_source_and_target[joint->guid() + ":" + conn.element_b] =
                        JointRole{cname, true, false};
                }
            }
            continue;
        }
        const auto jb = std::dynamic_pointer_cast<JointBeamElement>(joint);
        const bool is_connector_housing =
            (jb && (!jb->parts.empty() || !jb->cutters.empty())) || jname == "support";
        const bool is_single_pocket =
            (joint->targets.size() <= 1 && joint->operation == SolidOperation::subtract);
        for (size_t ti = 0; ti < joint->targets.size(); ti++) {
            const std::string& tguid = joint->targets[ti];
            const bool has_posts =
                ti < joint->target_posts.size() && !joint->target_posts[ti].empty();
            // Target 0 is male on pairwise/library joints; connector housings and 1-target pocket cutters cut female pockets.
            const bool is_female = is_connector_housing || is_single_pocket || (ti >= 1);
            roles_by_target[tguid].push_back(JointRole{jname, is_female, has_posts});
            role_by_source_and_target[joint->guid() + ":" + tguid] =
                JointRole{jname, is_female, has_posts};
        }
    }

    for (size_t idx = 0; idx < parts.size(); idx++) {
        BtlPart& part = parts[idx];
        const SourceMember& src = members[idx];
        const Element& element = *src.element;
        const WoodElement* wood_el = dynamic_cast<const WoodElement*>(&element);
        int next_pid = static_cast<int>(part.processings.size()) + 1;
        const double tool_diam =
            part.is_plate ? options.plate_tool_diameter : options.beam_tool_diameter;
        const double relief_rad = tool_diam > 0.0 ? (0.5 * tool_diam + options.relief_margin) : 0.0;

        // Cut model in PartRef for testing which walls/corners truly bound remaining wood!
        const Mesh cut_part_mesh = element.model_geometry_mesh().transformed(src.world_to_part);
        const std::vector<PlanarFace> remaining_faces = planar_faces(cut_part_mesh);

        auto is_wood_at = [&](const Point& pt_part) {
            if (pt_part[0] < -1e-2 || pt_part[0] > part.length + 1e-2 || pt_part[1] < -1e-2 ||
                pt_part[1] > part.height + 1e-2 || pt_part[2] < -1e-2 ||
                pt_part[2] > part.width + 1e-2) {
                return false;
            }
            return !remaining_faces.empty() && is_inside(remaining_faces, pt_part);
        };

        // -------------------------------------------------------------------
        // 3A. Half-space Plane Cuts (EdgeElement::cuts, NodeBlockElement::cuts, WoodElement::plane_features)
        // -------------------------------------------------------------------
        std::vector<std::pair<Plane, std::string>> all_planes;
        if (const auto* edge_el = dynamic_cast<const EdgeElement*>(&element)) {
            for (const Plane& pl : edge_el->cuts) {
                all_planes.emplace_back(pl, "EndCut");
            }
        } else if (const auto* block_el = dynamic_cast<const NodeBlockElement*>(&element)) {
            for (const Plane& pl : block_el->cuts) {
                all_planes.emplace_back(pl, "BlockCut");
            }
        }
        if (wood_el) {
            for (const InteractionFeaturePlane& pf : wood_el->plane_features) {
                std::string gname = "PlaneCut";
                const auto it = role_by_source_and_target.find(pf.source + ":" + src.guid);
                if (it != role_by_source_and_target.end()) {
                    gname = it->second.name;
                }
                all_planes.emplace_back(pf.plane, gname);
            }
        }

        // Start from the full stock box [0, L] x [0, H] x [0, W] (or exact round/raw stock) and track what plane cuts & outlines already remove!
        Mesh working_stock_part;
        if (part.is_round && part.round_radius > 0.0) {
            working_stock_part = element.element_geometry_mesh().transformed(src.world_to_part);
        } else if (
            const auto* raw_el = dynamic_cast<const EdgeRawElement*>(&element);
            raw_el && raw_el->using_raw_mesh()
        ) {
            working_stock_part = raw_el->placed_raw_mesh().transformed(src.world_to_part);
        } else if (
            dynamic_cast<const EdgeCurvedElement*>(&element) != nullptr ||
            dynamic_cast<const FaceCurvedElement*>(&element) != nullptr
        ) {
            working_stock_part = element.element_geometry_mesh().transformed(src.world_to_part);
        } else {
            const Polyline bot({
                Point(0.0, 0.0, 0.0),
                Point(part.length, 0.0, 0.0),
                Point(part.length, 0.0, part.width),
                Point(0.0, 0.0, part.width),
                Point(0.0, 0.0, 0.0),
            });
            const Polyline top({
                Point(0.0, part.height, 0.0),
                Point(part.length, part.height, 0.0),
                Point(part.length, part.height, part.width),
                Point(0.0, part.height, part.width),
                Point(0.0, part.height, 0.0),
            });
            working_stock_part = loft_stations({bot, top});
        }

        for (const auto& [world_pl, gname] : all_planes) {
            const Plane part_pl = world_pl.transformed(src.world_to_part);
            BtlProcessing proc;
            if (plane_to_jack_rafter_cut(
                    part, part_pl, "JackRafterCut", gname, next_pid, part.user_planes, proc
                )) {
                next_pid++;
                if (proc.reference_plane_id >= 100 || (std::abs(proc.angle - 90.0) > 0.2 &&
                                                       std::abs(proc.inclination - 90.0) > 0.2)) {
                    part.fabricability = std::max(part.fabricability, Fabricability::five_axis);
                }
                working_stock_part =
                    cut_mesh(working_stock_part, {jack_rafter_cut_plane(part, proc)});
                part.processings.push_back(std::move(proc));
            }
        }

        // -------------------------------------------------------------------
        // 3B. FacePlanarElement / 2-loop Prism Outlines & Apertures (DualContour on RS 3)
        // -------------------------------------------------------------------
        auto emit_plate_outline = [&](
                                      const Polyline& bot_world,
                                      const Polyline& top_world,
                                      const std::vector<std::pair<Polyline, Polyline>>& holes_world
                                  ) {
            const BtlFrame rs3 = reference_side_frame(part, 3);
            auto to_rs3_ring = [&](const Polyline& pl) {
                std::vector<Point> pts;
                for (const Point& wp : pl.get_points()) {
                    pts.push_back(to_local(rs3, to_local(src.part_ref, wp)));
                }
                return clean_closed_ring(pts);
            };
            std::vector<Point> top_ring = to_rs3_ring(top_world);
            std::vector<Point> bot_ring = to_rs3_ring(bot_world);
            if (top_ring.size() < 3) {
                return;
            }
            if (signed_area_xy(top_ring) < 0.0) {
                std::reverse(top_ring.begin(), top_ring.end());
            }
            if (signed_area_xy(bot_ring) < 0.0) {
                std::reverse(bot_ring.begin(), bot_ring.end());
            }

            // Determine whether the outer boundary differs from the full rectangular [0, L] x [0, W] stock box or has beveled edges.
            bool is_beveled = (top_ring.size() != bot_ring.size());
            if (!is_beveled) {
                // Cyclic-align bot_ring to top_ring in XY.
                const size_t n = top_ring.size();
                size_t best_shift = 0;
                double best_cost = 1e30;
                for (size_t sh = 0; sh < n; sh++) {
                    double cost = 0.0;
                    for (size_t k = 0; k < n; k++) {
                        const double dx = top_ring[k][0] - bot_ring[(k + sh) % n][0];
                        const double dy = top_ring[k][1] - bot_ring[(k + sh) % n][1];
                        cost += dx * dx + dy * dy;
                    }
                    if (cost < best_cost) {
                        best_cost = cost;
                        best_shift = sh;
                    }
                }
                std::vector<Point> shifted(n);
                for (size_t k = 0; k < n; k++) {
                    shifted[k] = bot_ring[(k + best_shift) % n];
                    if (std::hypot(top_ring[k][0] - shifted[k][0], top_ring[k][1] - shifted[k][1]) >
                        0.05) {
                        is_beveled = true;
                    }
                }
                bot_ring = std::move(shifted);
            }

            const double rect_area = part.length * part.width;
            const double top_area = std::abs(signed_area_xy(top_ring));
            const bool need_outline = is_beveled || !holes_world.empty() ||
                                      std::abs(top_area - rect_area) > 1e-3 * rect_area;
            if (!need_outline) {
                return;
            }

            // Check if any role on this plate is female when three_axis_plates is requested on outer notches.
            bool has_female_role = false;
            if (const auto rit = roles_by_target.find(src.guid); rit != roles_by_target.end()) {
                for (const JointRole& jr : rit->second) {
                    has_female_role = has_female_role || jr.is_female;
                }
            }

            BtlOutline outline;
            outline.reference_plane_id = 3;
            outline.process = true;
            outline.body.face_limited_top = false;
            outline.body.face_limited_bottom = false;
            if (is_beveled && top_ring.size() == bot_ring.size()) {
                part.fabricability = std::max(part.fabricability, Fabricability::five_axis);
                outline.body.is_dual = true;
                outline.body.principal =
                    build_contour_with_relief(top_ring, 0.0, false, 0.0, {}, {});
                outline.body.associated =
                    build_contour_with_relief(bot_ring, -part.height, false, 0.0, {}, {});
            } else {
                outline.body.is_dual = false;
                outline.body.depth = part.height;
                outline.body.depth_bounded = false;
                if (has_female_role && relief_rad > 0.1) {
                    // For a CCW outer wood perimeter, concave pockets indented into the plate are LEFT turns of the reversed CW ring!
                    std::vector<Point> cw_ring(top_ring.rbegin(), top_ring.rend());
                    const BtlSimpleContour cw_rel =
                        build_contour_with_relief(cw_ring, 0.0, true, relief_rad, {}, {});
                    if (!cw_rel.segments.empty()) {
                        BtlSimpleContour ccw_rel;
                        ccw_rel.sharp_ring = top_ring;
                        std::vector<Point> starts;
                        starts.reserve(cw_rel.segments.size());
                        Point cur = cw_rel.start_point;
                        for (const BtlContourSegment& s : cw_rel.segments) {
                            starts.push_back(cur);
                            cur = s.end_point;
                        }
                        ccw_rel.start_point = cw_rel.segments.back().end_point;
                        for (size_t si = cw_rel.segments.size(); si-- > 0;) {
                            BtlContourSegment rev = cw_rel.segments[si];
                            rev.end_point = starts[si];
                            rev.recess
                                .clear(); // <Outline><Contour> segments only allow Process/Inclination in XSD.
                            ccw_rel.segments.push_back(std::move(rev));
                        }
                        outline.body.principal = std::move(ccw_rel);
                    } else {
                        outline.body.principal =
                            build_contour_with_relief(top_ring, 0.0, false, 0.0, {}, {});
                    }
                } else {
                    outline.body.principal =
                        build_contour_with_relief(top_ring, 0.0, false, 0.0, {}, {});
                }
            }

            // Interior through-holes (<Apertures>): ALWAYS female housings!
            for (const auto& [h_bot_w, h_top_w] : holes_world) {
                std::vector<Point> h_top = to_rs3_ring(h_top_w);
                std::vector<Point> h_bot = to_rs3_ring(h_bot_w);
                if (h_top.size() < 3) {
                    continue;
                }
                if (signed_area_xy(h_top) < 0.0) {
                    std::reverse(h_top.begin(), h_top.end());
                }
                if (signed_area_xy(h_bot) < 0.0) {
                    std::reverse(h_bot.begin(), h_bot.end());
                }
                bool h_beveled = (h_top.size() != h_bot.size());
                if (!h_beveled) {
                    const size_t n = h_top.size();
                    size_t best_shift = 0;
                    double best_cost = 1e30;
                    for (size_t sh = 0; sh < n; sh++) {
                        double cost = 0.0;
                        for (size_t k = 0; k < n; k++) {
                            const double dx = h_top[k][0] - h_bot[(k + sh) % n][0];
                            const double dy = h_top[k][1] - h_bot[(k + sh) % n][1];
                            cost += dx * dx + dy * dy;
                        }
                        if (cost < best_cost) {
                            best_cost = cost;
                            best_shift = sh;
                        }
                    }
                    std::vector<Point> shifted(n);
                    for (size_t k = 0; k < n; k++) {
                        shifted[k] = h_bot[(k + best_shift) % n];
                        if (std::hypot(h_top[k][0] - shifted[k][0], h_top[k][1] - shifted[k][1]) >
                            0.05) {
                            h_beveled = true;
                        }
                    }
                    h_bot = std::move(shifted);
                }
                BtlContourBody ap;
                ap.face_limited_top = false;
                ap.face_limited_bottom = false;
                if (h_beveled && h_top.size() == h_bot.size()) {
                    part.fabricability = std::max(part.fabricability, Fabricability::five_axis);
                    ap.is_dual = true;
                    const std::vector<bool> trapped(h_top.size(), true);
                    ap.principal =
                        build_contour_with_relief(h_top, 0.0, true, relief_rad, trapped, {});
                    ap.associated = build_contour_with_relief(
                        h_bot, -part.height, true, relief_rad, trapped, {}
                    );
                    if (ap.principal.segments.size() != ap.associated.segments.size()) {
                        // Fallback if taper changed trim threshold on one face: keep sharp dual contour + separate relief drills or non-relieved dual.
                        ap.principal = build_contour_with_relief(h_top, 0.0, false, 0.0, {}, {});
                        ap.associated =
                            build_contour_with_relief(h_bot, -part.height, false, 0.0, {}, {});
                    }
                } else {
                    ap.is_dual = false;
                    ap.depth = part.height;
                    ap.depth_bounded = false;
                    const std::vector<bool> trapped(h_top.size(), true);
                    ap.principal =
                        build_contour_with_relief(h_top, 0.0, true, relief_rad, trapped, {});
                }
                outline.apertures.push_back(std::move(ap));
            }

            // Update working_stock_part to match the outlined plate (before solid_features) so we don't emit duplicate cuts!
            std::vector<Point> w_top_pts;
            std::vector<Point> w_bot_pts;
            const Polyline p_top_pl = straight_base_contour(outline.body.principal);
            const Polyline p_bot_pl =
                outline.body.is_dual
                    ? straight_base_contour(outline.body.associated)
                    : p_top_pl.transformed(Xform::translation(0.0, 0.0, -part.height));
            if (p_top_pl.point_count() == p_bot_pl.point_count() && p_top_pl.point_count() >= 4) {
                for (const Point& pt : p_top_pl.get_points()) {
                    w_top_pts.push_back(from_local(rs3, pt));
                }
                for (const Point& pt : p_bot_pl.get_points()) {
                    w_bot_pts.push_back(from_local(rs3, pt));
                }
                Mesh outlined = loft_stations({Polyline(w_bot_pts), Polyline(w_top_pts)});
                if (outlined.number_of_faces() > 0) {
                    for (const BtlContourBody& ap : outline.apertures) {
                        const Polyline ap_top = straight_base_contour(ap.principal);
                        const Polyline ap_bot =
                            ap.is_dual
                                ? straight_base_contour(ap.associated)
                                : ap_top.transformed(Xform::translation(0.0, 0.0, -part.height));
                        if (ap_top.point_count() == ap_bot.point_count() &&
                            ap_top.point_count() >= 4) {
                            std::vector<Point> at;
                            std::vector<Point> ab;
                            for (size_t ki = 0; ki < ap_top.point_count(); ki++) {
                                const Point pt_t = ap_top.get_point(ki);
                                const Point pt_b = ap_bot.get_point(ki);
                                const Vector ruled = pt_b - pt_t;
                                const double dz = std::abs(ruled[2]);
                                const double s = dz > 1e-6 ? (1.0 / dz) : 0.0;
                                at.push_back(from_local(rs3, pt_t - ruled * s));
                                ab.push_back(from_local(rs3, pt_b + ruled * s));
                            }
                            const Mesh hole_m = loft_stations({Polyline(ab), Polyline(at)});
                            if (hole_m.number_of_faces() > 0) {
                                outlined =
                                    solid_boolean(outlined, hole_m, SolidOperation::subtract);
                            }
                        }
                    }
                    // Guard against clipping mid-thickness tongues/splines that protrude outside loft(bot, top)!
                    const Mesh clipped_away =
                        solid_boolean(cut_part_mesh, outlined, SolidOperation::subtract);
                    if (clipped_away.number_of_faces() > 0 && compute_volume(clipped_away) > 5.0) {
                        return;
                    }
                    working_stock_part = std::move(outlined);
                }
            }
            part.outlines.push_back(std::move(outline));
        };

        bool has_add_features = false;
        bool solid_feats_reproduce_cut = false;
        if (const std::vector<InteractionFeatureSolid>* sf_check = solid_features_of(element)) {
            bool has_sub = false;
            for (const InteractionFeatureSolid& sf : *sf_check) {
                if (sf.operation == SolidOperation::add) {
                    has_add_features = true;
                } else if (
                    sf.operation == SolidOperation::subtract && sf.mesh.number_of_faces() > 0 &&
                    sf.profile.empty()
                ) {
                    has_sub = true;
                }
            }
            if (has_sub && !has_add_features && part.is_plate) {
                const Mesh base_slab = element.element_geometry_mesh();
                const Mesh via_sf = apply_solid_features(base_slab, *sf_check);
                if (via_sf.number_of_faces() > 0 &&
                    std::abs(compute_volume(via_sf) - compute_volume(cut_part_mesh)) <= 5.0) {
                    solid_feats_reproduce_cut = true;
                }
            }
        }
        auto emit_stock_slab_outline = [&]() {
            const Mesh slab_stock_part =
                (wood_el ? wood_el->stock_mesh() : element.element_geometry_mesh())
                    .transformed(src.world_to_part);
            const std::vector<PlanarFace> sfaces = planar_faces(slab_stock_part);
            const PlanarFace* f_top = nullptr;
            const PlanarFace* f_bot = nullptr;
            double best_top_a = 0.0;
            double best_bot_a = 0.0;
            for (const PlanarFace& pf : sfaces) {
                if (pf.normal.dot(Vector(0.0, 1.0, 0.0)) > 0.999) {
                    std::vector<Point> pr;
                    for (const Point& p : pf.points) {
                        pr.emplace_back(p[0], p[2], 0.0);
                    }
                    const double a = std::abs(signed_area_xy(pr));
                    if (a > best_top_a) {
                        best_top_a = a;
                        f_top = &pf;
                    }
                } else if (pf.normal.dot(Vector(0.0, -1.0, 0.0)) > 0.999) {
                    std::vector<Point> pr;
                    for (const Point& p : pf.points) {
                        pr.emplace_back(p[0], p[2], 0.0);
                    }
                    const double a = std::abs(signed_area_xy(pr));
                    if (a > best_bot_a) {
                        best_bot_a = a;
                        f_bot = &pf;
                    }
                }
            }
            if (f_top && f_bot) {
                std::vector<Point> bw = f_bot->points;
                bw.push_back(bw.front());
                std::vector<Point> tw = f_top->points;
                tw.push_back(tw.front());
                std::vector<std::pair<Polyline, Polyline>> hw;
                if (f_top->holes.size() == f_bot->holes.size()) {
                    for (size_t hi = 0; hi < f_top->holes.size(); hi++) {
                        std::vector<Point> hb = f_bot->holes[hi];
                        hb.push_back(hb.front());
                        std::vector<Point> ht = f_top->holes[hi];
                        ht.push_back(ht.front());
                        hw.emplace_back(
                            Polyline(hb).transformed(src.part_to_world),
                            Polyline(ht).transformed(src.part_to_world)
                        );
                    }
                }
                emit_plate_outline(
                    Polyline(bw).transformed(src.part_to_world),
                    Polyline(tw).transformed(src.part_to_world),
                    hw
                );
            }
        };

        if (const auto* plate = dynamic_cast<const FacePlanarElement*>(&element)) {
            bool plate_has_female_role = false;
            if (const auto rit = roles_by_target.find(src.guid); rit != roles_by_target.end()) {
                for (const JointRole& jr : rit->second) {
                    plate_has_female_role = plate_has_female_role || jr.is_female;
                }
            }
            if (has_add_features) {
                emit_stock_slab_outline();
            } else if (
                !plate->features.top.empty() &&
                plate->features.top.size() == plate->features.bottom.size() &&
                (!(plate_has_female_role && solid_feats_reproduce_cut) ||
                 plate->features.top.size() > 1)
            ) {
                std::vector<std::pair<Polyline, Polyline>> holes;
                for (size_t hi = 1; hi < plate->features.top.size(); hi++) {
                    holes.emplace_back(plate->features.bottom[hi], plate->features.top[hi]);
                }
                emit_plate_outline(plate->features.bottom[0], plate->features.top[0], holes);
            } else if (plate->polylines.size() >= 2) {
                emit_plate_outline(plate->polylines[0], plate->polylines[1], {});
            }
        } else if (const auto* block = dynamic_cast<const NodeBlockElement*>(&element)) {
            if (has_add_features) {
                emit_stock_slab_outline();
            } else if (
                block->loops.size() >= 2 &&
                block->loops[0].point_count() == block->loops[1].point_count()
            ) {
                std::vector<std::pair<Polyline, Polyline>> holes;
                for (size_t hi = 2; hi + 1 < block->loops.size(); hi += 2) {
                    holes.emplace_back(block->loops[hi], block->loops[hi + 1]);
                }
                emit_plate_outline(block->loops[0], block->loops[1], holes);
            }
        } else if (const auto* cpart = dynamic_cast<const JointConnectorPartElement*>(&element)) {
            const std::vector<std::array<Polyline, 2>>& bodies = cpart->parts;
            if (bodies.size() == 1 && part.is_plate) {
                emit_plate_outline(bodies[0][0], bodies[0][1], {});
            } else if (bodies.size() == 1 && !part.is_plate) {
                // Wedge / spline extruded along X (RS 5): emit profile outline on RS 5!
                const BtlFrame rs5 = reference_side_frame(part, 5);
                auto to_rs5 = [&](const Polyline& pl) {
                    std::vector<Point> pts;
                    for (const Point& wp : pl.get_points()) {
                        pts.push_back(to_local(rs5, to_local(src.part_ref, wp)));
                    }
                    return clean_closed_ring(pts);
                };
                std::vector<Point> r0 = to_rs5(bodies[0][0]);
                std::vector<Point> r1 = to_rs5(bodies[0][1]);
                // Pick the end near X=0 (Z_rs5 ~ 0) as principal and X=L (Z_rs5 ~ -L) as associated.
                const Point c0 = to_local(src.part_ref, bodies[0][0].get_point(0));
                const Point c1 = to_local(src.part_ref, bodies[0][1].get_point(0));
                if (c0[0] > c1[0]) {
                    std::swap(r0, r1);
                }
                if (r0.size() >= 3 && r0.size() == r1.size()) {
                    if (signed_area_xy(r0) < 0.0) {
                        std::reverse(r0.begin(), r0.end());
                    }
                    if (signed_area_xy(r1) < 0.0) {
                        std::reverse(r1.begin(), r1.end());
                    }
                    const double rect_a = part.width * part.height;
                    bool tapered = false;
                    const size_t n = r0.size();
                    size_t best_sh = 0;
                    double best_c = 1e30;
                    for (size_t sh = 0; sh < n; sh++) {
                        double cost = 0.0;
                        for (size_t k = 0; k < n; k++) {
                            const double dx = r0[k][0] - r1[(k + sh) % n][0];
                            const double dy = r0[k][1] - r1[(k + sh) % n][1];
                            cost += dx * dx + dy * dy;
                        }
                        if (cost < best_c) {
                            best_c = cost;
                            best_sh = sh;
                        }
                    }
                    std::vector<Point> r1_al(n);
                    for (size_t k = 0; k < n; k++) {
                        r1_al[k] = r1[(k + best_sh) % n];
                        if (std::hypot(r0[k][0] - r1_al[k][0], r0[k][1] - r1_al[k][1]) > 0.05) {
                            tapered = true;
                        }
                    }
                    if (tapered ||
                        std::abs(std::abs(signed_area_xy(r0)) - rect_a) > 1e-3 * rect_a) {
                        BtlOutline outl;
                        outl.reference_plane_id = 5;
                        outl.process = true;
                        if (tapered) {
                            part.fabricability =
                                std::max(part.fabricability, Fabricability::five_axis);
                            outl.body.is_dual = true;
                            outl.body.principal =
                                build_contour_with_relief(r0, 0.0, false, 0.0, {}, {});
                            outl.body.associated =
                                build_contour_with_relief(r1_al, -part.length, false, 0.0, {}, {});
                        } else {
                            outl.body.is_dual = false;
                            outl.body.depth = part.length;
                            outl.body.depth_bounded = false;
                            outl.body.principal =
                                build_contour_with_relief(r0, 0.0, false, 0.0, {}, {});
                        }
                        std::vector<Point> p_start;
                        std::vector<Point> p_end;
                        for (size_t k = 0; k <= n; k++) {
                            const Point& a = r0[k % n];
                            const Point& b = (tapered ? r1_al : r0)[k % n];
                            p_start.push_back(from_local(rs5, Point(a[0], a[1], 0.0)));
                            p_end.push_back(from_local(rs5, Point(b[0], b[1], -part.length)));
                        }
                        Mesh outlined_rs5 = loft_stations({Polyline(p_end), Polyline(p_start)});
                        if (outlined_rs5.number_of_faces() > 0) {
                            const Mesh clipped_rs5 = solid_boolean(
                                cut_part_mesh, outlined_rs5, SolidOperation::subtract
                            );
                            if (clipped_rs5.number_of_faces() == 0 ||
                                compute_volume(clipped_rs5) <= 5.0) {
                                working_stock_part = std::move(outlined_rs5);
                                part.outlines.push_back(std::move(outl));
                            }
                        }
                    }
                }
            }
        } else if (const auto* var_el = dynamic_cast<const EdgeVariableElement*>(&element)) {
            if (var_el->sections.size() == 2) {
                const BtlFrame rs5 = reference_side_frame(part, 5);
                auto to_rs5 = [&](const Polyline& pl) {
                    std::vector<Point> pts;
                    for (const Point& wp : pl.get_points()) {
                        pts.push_back(to_local(rs5, to_local(src.part_ref, wp)));
                    }
                    return clean_closed_ring(pts);
                };
                std::vector<Point> r0 = to_rs5(var_el->sections[0]);
                std::vector<Point> r1 = to_rs5(var_el->sections[1]);
                if (r0.size() >= 3 && r0.size() == r1.size()) {
                    if (signed_area_xy(r0) < 0.0) {
                        std::reverse(r0.begin(), r0.end());
                    }
                    if (signed_area_xy(r1) < 0.0) {
                        std::reverse(r1.begin(), r1.end());
                    }
                    const size_t n = r0.size();
                    size_t best_sh = 0;
                    double best_c = 1e30;
                    for (size_t sh = 0; sh < n; sh++) {
                        double cost = 0.0;
                        for (size_t k = 0; k < n; k++) {
                            const double dx = r0[k][0] - r1[(k + sh) % n][0];
                            const double dy = r0[k][1] - r1[(k + sh) % n][1];
                            cost += dx * dx + dy * dy;
                        }
                        if (cost < best_c) {
                            best_c = cost;
                            best_sh = sh;
                        }
                    }
                    std::vector<Point> r1_al(n);
                    for (size_t k = 0; k < n; k++) {
                        r1_al[k] = r1[(k + best_sh) % n];
                    }
                    BtlOutline outl;
                    outl.reference_plane_id = 5;
                    outl.process = true;
                    outl.body.is_dual = true;
                    outl.body.principal = build_contour_with_relief(r0, 0.0, false, 0.0, {}, {});
                    outl.body.associated =
                        build_contour_with_relief(r1_al, -part.length, false, 0.0, {}, {});
                    part.fabricability = std::max(part.fabricability, Fabricability::five_axis);
                    working_stock_part =
                        element.element_geometry_mesh().transformed(src.world_to_part);
                    part.outlines.push_back(std::move(outl));
                }
            }
        }

        // -------------------------------------------------------------------
        // 3C. Drills (InteractionFeatureSolid::drills + pre_drill_lines)
        // -------------------------------------------------------------------
        const std::vector<InteractionFeatureSolid>* solid_feats = solid_features_of(element);
        std::vector<Drill> raw_drills;
        if (solid_feats) {
            for (const InteractionFeatureSolid& sf : *solid_feats) {
                if (sf.operation == SolidOperation::subtract && sf.drill_radius > 0.0) {
                    for (const Line& dl : sf.drills) {
                        raw_drills.push_back(
                            Drill{dl.transformed(src.world_to_part), sf.drill_radius}
                        );
                    }
                }
            }
        }
        for (const Line& pdl : scene.pre_drill_lines(src.guid)) {
            // Find pin radius from targeting pre_drill connector (default 2.0 mm).
            double pin_r = 2.0;
            for (const std::shared_ptr<JointBeamElement>& jb :
                 scene.get_elements<JointBeamElement>()) {
                if (jb && jb->pre_drill &&
                    std::find(jb->targets.begin(), jb->targets.end(), src.guid) !=
                        jb->targets.end()) {
                    pin_r = jb->line_radius > 0.0 ? jb->line_radius : 2.0;
                }
            }
            raw_drills.push_back(Drill{pdl.transformed(src.world_to_part), pin_r});
        }

        const std::vector<Drill> drills = merged_drills(std::move(raw_drills));
        const std::vector<PlanarFace> stock_faces = planar_faces(working_stock_part);
        const std::vector<PlanarFace> uncut_member_faces = stock_faces;
        for (const Drill& dr : drills) {
            const std::vector<std::array<double, 2>> intervals =
                !stock_faces.empty() ? inside_stretches(stock_faces, dr.axis)
                                     : std::vector<std::array<double, 2>>{};
            const double line_len = dr.axis.to_vector().magnitude();
            if (line_len <= 1e-4) {
                continue;
            }
            const Vector d_unit = dr.axis.to_vector() / line_len;
            for (const std::array<double, 2>& iv : intervals) {
                if (iv[1] - iv[0] <= 0.2) {
                    continue;
                }
                const Point p0 = dr.axis.start() + d_unit * iv[0];
                const Point p1 = dr.axis.start() + d_unit * iv[1];
                // Through-bore if both ends lie on outer faces of working_stock_part (within 0.5 mm of interval ends or outside).
                const bool exits = !is_wood_at(p1 + d_unit * 1.0) && !is_wood_at(p0 - d_unit * 1.0);
                BtlProcessing dproc;
                if (drill_to_btl(
                        part,
                        Line::from_points(p0, p1),
                        dr.radius,
                        exits,
                        "Drilling",
                        "Drillings",
                        next_pid,
                        part.user_planes,
                        dproc
                    )) {
                    next_pid++;
                    if (dproc.reference_plane_id >= 100 ||
                        std::abs(dproc.inclination - 90.0) > 0.2) {
                        part.fabricability = std::max(part.fabricability, Fabricability::five_axis);
                    } else if (
                        part.is_plate && dproc.reference_plane_id != 3 &&
                        dproc.reference_plane_id != 1
                    ) {
                        part.fabricability = std::max(part.fabricability, Fabricability::five_axis);
                    }
                    part.processings.push_back(std::move(dproc));
                }
            }
        }

        // -------------------------------------------------------------------
        // 3D. Solid Cuts -> Tier 1 Macros, Tier 2 DualContours (with Female Dogbones), Tier 3 Multi-Plane / Manual
        // -------------------------------------------------------------------
        auto emit_cut_piece = [&](const Mesh& piece_part,
                                  const std::string& group_name,
                                  bool is_female,
                                  bool has_posts,
                                  bool prefer_saw) {
            if (piece_part.number_of_faces() == 0 || compute_volume(piece_part) <= 1.0) {
                return;
            }
            if (has_posts) {
                part.fabricability = Fabricability::manual_chisel;
            }
            const std::vector<PlanarFace> pfaces = planar_faces(piece_part);
            const double v_piece = compute_volume(piece_part);

            // Case 0: Single half-space planar slice off `working_stock_part` (e.g. miter bevel, diagonal birdsmouth corner, trimmed key) -> Tier 1 <JackRafterCut>!
            if (!has_posts && working_stock_part.number_of_faces() > 0 && pfaces.size() <= 12) {
                const double v_stock_now = compute_volume(working_stock_part);
                for (const PlanarFace& pf : pfaces) {
                    if (pf.normal.magnitude() <= EPS || pf.points.empty()) {
                        continue;
                    }
                    const Vector n_keep = pf.normal.normalized();
                    bool supports_final_part = true;
                    for (const auto& kv : cut_part_mesh.vertex) {
                        if ((kv.second.position() - pf.points.front()).dot(n_keep) < -2e-2) {
                            supports_final_part = false;
                            break;
                        }
                    }
                    if (!supports_final_part) {
                        continue;
                    }
                    const Plane cand_pl = Plane::from_point_normal(pf.points.front(), n_keep);
                    const Mesh kept = cut_mesh(working_stock_part, {cand_pl});
                    if (kept.number_of_faces() == 0) {
                        continue;
                    }
                    const double v_removed = v_stock_now - compute_volume(kept);
                    if (std::abs(v_removed - v_piece) <= std::max(5.0, 2e-3 * v_piece)) {
                        const Mesh leak =
                            solid_boolean(kept, piece_part, SolidOperation::intersect);
                        if (leak.number_of_faces() == 0 ||
                            compute_volume(leak) <= std::max(5.0, 2e-3 * v_piece)) {
                            BtlProcessing jproc;
                            if (plane_to_jack_rafter_cut(
                                    part,
                                    cand_pl,
                                    group_name.empty() ? "JackRafterCut" : group_name,
                                    group_name,
                                    next_pid,
                                    part.user_planes,
                                    jproc
                                )) {
                                next_pid++;
                                if (jproc.reference_plane_id >= 100 ||
                                    (std::abs(jproc.angle - 90.0) > 0.2 &&
                                     std::abs(jproc.inclination - 90.0) > 0.2)) {
                                    part.fabricability =
                                        std::max(part.fabricability, Fabricability::five_axis);
                                }
                                part.processings.push_back(std::move(jproc));
                                return;
                            }
                        }
                    }
                }
            }

            const std::function<bool(const Point&)> is_wood_fn = is_wood_at;
            // Case 1: Right prism along some axis `axis`!
            Vector axis;
            std::vector<Point> loop_xy;
            std::vector<std::vector<Point>> holes_xy;
            BtlFrame desired_frame;
            double depth = 0.0;
            if (detect_right_prism(
                    pfaces, axis, loop_xy, holes_xy, desired_frame, depth, &part, &is_wood_fn
                ) &&
                holes_xy.empty() && !has_posts) {
                // Orient prism frame so +z points OUTWARD toward the nearest open face of the stock!
                BtlFrame frame_pos = desired_frame;
                const Point center_top =
                    from_local(frame_pos, Point(loop_xy[0][0], loop_xy[0][1], 0.0));
                const Point center_bot =
                    from_local(frame_pos, Point(loop_xy[0][0], loop_xy[0][1], -depth));
                if (is_wood_at(center_top + frame_pos.z_axis * 1.5) &&
                    !is_wood_at(center_bot - frame_pos.z_axis * 1.5)) {
                    // Flip so entry is from the open face!
                    frame_pos = make_frame_from_normal(
                        frame_pos.origin - frame_pos.z_axis * depth,
                        -frame_pos.z_axis,
                        frame_pos.x_axis
                    );
                    loop_xy.clear();
                    for (const PlanarFace& f : pfaces) {
                        if (f.normal.dot(frame_pos.z_axis) > 0.999) {
                            for (const Point& pt : f.points) {
                                const Point loc = to_local(frame_pos, pt);
                                loop_xy.emplace_back(loc[0], loc[1], 0.0);
                            }
                            break;
                        }
                    }
                    loop_xy = clean_closed_ring(loop_xy);
                    if (signed_area_xy(loop_xy) < 0.0) {
                        std::reverse(loop_xy.begin(), loop_xy.end());
                    }
                }

                // Shift frame_pos origin along +z_axis onto a standard RS 1..6 face if parallel and within stock!
                for (int side = 1; side <= 6; side++) {
                    const BtlFrame rs = reference_side_frame(part, side);
                    if (frame_pos.z_axis.dot(rs.z_axis) > 1.0 - 1e-5) {
                        const Point loc_o = to_local(rs, frame_pos.origin);
                        if (loc_o[2] <= 0.5 &&
                            loc_o[2] >= -part.height - part.width - part.length) {
                            // Project loop_xy directly into rs coordinates at z_start = loc_o[2]!
                            const double z_start = clean_zero(loc_o[2]);
                            // Only snap to RS plane z=0 when entry face is flush with RS (z_start >= -0.2)!
                            if (z_start >= -0.2) {
                                std::vector<Point> rs_loop;
                                for (const Point& pt : loop_xy) {
                                    const Point p_part = from_local(frame_pos, pt);
                                    const Point p_rs = to_local(rs, p_part);
                                    rs_loop.emplace_back(p_rs[0], p_rs[1], 0.0);
                                }
                                loop_xy = clean_closed_ring(rs_loop);
                                if (signed_area_xy(loop_xy) < 0.0) {
                                    std::reverse(loop_xy.begin(), loop_xy.end());
                                }
                                depth += std::max(0.0, -z_start);
                                frame_pos = rs;
                            }
                        }
                        break;
                    }
                }

                BtlFrame bound_frame;
                const int plane_id =
                    bind_plane_frame(part, frame_pos, part.user_planes, bound_frame);
                if (bound_frame.x_axis.dot(frame_pos.x_axis) < 0.999999 ||
                    bound_frame.origin.distance(frame_pos.origin) > 1e-5) {
                    std::vector<Point> remapped;
                    for (const Point& pt : loop_xy) {
                        const Point p_part = from_local(frame_pos, pt);
                        const Point p_b = to_local(bound_frame, p_part);
                        remapped.emplace_back(p_b[0], p_b[1], 0.0);
                    }
                    loop_xy = clean_closed_ring(remapped);
                    if (signed_area_xy(loop_xy) < 0.0) {
                        std::reverse(loop_xy.begin(), loop_xy.end());
                    }
                }

                if (plane_id >= 100 || (part.is_plate && plane_id != 3 && plane_id != 1)) {
                    part.fabricability = std::max(part.fabricability, Fabricability::five_axis);
                }

                // Classify each edge, interior cap point (safe on non-convex polygons!) and corner against remaining wood!
                const size_t n = loop_xy.size();
                double min_lx = 1e30, min_ly = 1e30, max_lx = -1e30, max_ly = -1e30;
                for (const Point& pt : loop_xy) {
                    min_lx = std::min(min_lx, pt[0]);
                    min_ly = std::min(min_ly, pt[1]);
                    max_lx = std::max(max_lx, pt[0]);
                    max_ly = std::max(max_ly, pt[1]);
                }
                std::vector<Point> interior_samples_xy;
                for (size_t ei = 0; ei < n; ei++) {
                    const Point& a = loop_xy[ei];
                    const Point& b = loop_xy[(ei + 1) % n];
                    const Vector edge(b[0] - a[0], b[1] - a[1], 0.0);
                    const double elen = edge.magnitude();
                    if (elen <= 1e-3) {
                        continue;
                    }
                    // For CCW loop, inward normal is (-edge_y, edge_x).
                    const Vector n_in = Vector(-edge[1], edge[0], 0.0) / elen;
                    const double inset = std::min(0.25, 0.1 * elen);
                    interior_samples_xy.emplace_back(
                        0.5 * (a[0] + b[0]) + inset * n_in[0],
                        0.5 * (a[1] + b[1]) + inset * n_in[1],
                        0.0
                    );
                }
                if (interior_samples_xy.empty()) {
                    interior_samples_xy.emplace_back(
                        0.5 * (min_lx + max_lx), 0.5 * (min_ly + max_ly), 0.0
                    );
                }
                bool top_bounded = false;
                bool bot_bounded = false;
                for (const Point& sp : interior_samples_xy) {
                    if (is_wood_at(from_local(bound_frame, Point(sp[0], sp[1], 0.15)))) {
                        top_bounded = true;
                    }
                    if (is_wood_at(from_local(bound_frame, Point(sp[0], sp[1], -depth - 0.15)))) {
                        bot_bounded = true;
                    }
                }
                if (!bot_bounded && !uncut_member_faces.empty()) {
                    // If the cut stops inside the uncut member (e.g. a half-seam cut meeting an opposite cut across a thin bridge),
                    // its depth is bounded so it never over-travels across the bridge; if it exits through a beveled outer face, it stays open!
                    for (const Point& sp : interior_samples_xy) {
                        const Point p_beyond =
                            from_local(bound_frame, Point(sp[0], sp[1], -depth - 0.25));
                        if (is_inside(uncut_member_faces, p_beyond)) {
                            bot_bounded = true;
                            break;
                        }
                    }
                }

                // Recognize a circular right prism (e.g. round counterbore / circular pocket) as an exact <Drilling>!
                if (n >= 16 && !top_bounded) {
                    const double cx = 0.5 * (min_lx + max_lx);
                    const double cy = 0.5 * (min_ly + max_ly);
                    double r_sum = 0.0;
                    for (const Point& pt : loop_xy) {
                        r_sum += std::hypot(pt[0] - cx, pt[1] - cy);
                    }
                    const double r_mean = r_sum / static_cast<double>(n);
                    bool all_on_circle = (r_mean > 0.5);
                    const double r_tol = std::max(0.15, 0.02 * r_mean);
                    for (const Point& pt : loop_xy) {
                        if (std::abs(std::hypot(pt[0] - cx, pt[1] - cy) - r_mean) > r_tol) {
                            all_on_circle = false;
                            break;
                        }
                    }
                    const double circle_area = PI * r_mean * r_mean;
                    if (all_on_circle &&
                        std::abs(std::abs(signed_area_xy(loop_xy)) - circle_area) <=
                            0.04 * circle_area) {
                        const Point p0_part = from_local(bound_frame, Point(cx, cy, 0.0));
                        const Point p1_part = from_local(bound_frame, Point(cx, cy, -depth));
                        BtlProcessing cproc;
                        if (drill_to_btl(
                                part,
                                Line::from_points(p0_part, p1_part),
                                r_mean,
                                !bot_bounded,
                                "Counterbore",
                                group_name,
                                next_pid,
                                part.user_planes,
                                cproc
                            )) {
                            next_pid++;
                            if (cproc.reference_plane_id >= 100 ||
                                std::abs(cproc.inclination - 90.0) > 0.2) {
                                part.fabricability =
                                    std::max(part.fabricability, Fabricability::five_axis);
                            } else if (
                                part.is_plate && cproc.reference_plane_id != 3 &&
                                cproc.reference_plane_id != 1
                            ) {
                                part.fabricability =
                                    std::max(part.fabricability, Fabricability::five_axis);
                            }
                            part.processings.push_back(std::move(cproc));
                            return;
                        }
                    }
                }

                std::vector<bool> edge_limited(n, false);

                // If BOTH top and bottom along this prism axis are blocked by remaining wood and ALL walls are blocked, it's a blind internal cavity!
                int open_edges = 0;
                for (size_t ei = 0; ei < n; ei++) {
                    const Point& a = loop_xy[ei];
                    const Point& b = loop_xy[(ei + 1) % n];
                    const Vector edge(b[0] - a[0], b[1] - a[1], 0.0);
                    if (edge.magnitude() <= EPS) {
                        continue;
                    }
                    // For CCW void loop, outward normal into wood is (edge_y, -edge_x).
                    // Probe at 3 stations along the wall so a perpendicular crossing slot at the midpoint never masks a bounded wall!
                    const Vector n_out = Vector(edge[1], -edge[0], 0.0).normalized();
                    bool wall_has_wood = false;
                    for (const double ts : {0.15, 0.50, 0.85}) {
                        const Point sample_xy(
                            a[0] + ts * (b[0] - a[0]), a[1] + ts * (b[1] - a[1]), -0.5 * depth
                        );
                        if (is_wood_at(from_local(bound_frame, sample_xy + n_out * 0.35))) {
                            wall_has_wood = true;
                            break;
                        }
                    }
                    edge_limited[ei] = wall_has_wood;
                    if (!edge_limited[ei]) {
                        open_edges++;
                    }
                }

                if (top_bounded && bot_bounded && open_edges == 0) {
                    part.fabricability = Fabricability::manual_chisel;
                }

                // An unobstructed open through-kerf with at most 2 bounded planar walls (e.g. an L-step lap or 2-plane V-notch thrust heel)
                // has zero opposing cheeks and is machined razor-sharp by <Lap>, saw or 5-axis tilted endmill without a dogbone trough.
                const bool open_two_plane_notch =
                    (!top_bounded && !bot_bounded && static_cast<int>(n) - open_edges <= 2);
                std::vector<bool> corner_trapped(n, false);
                if (!open_two_plane_notch) {
                    for (size_t ci = 0; ci < n; ci++) {
                        const size_t prev_edge = (ci + n - 1) % n;
                        const size_t next_edge = ci;
                        // A corner needs relief ONLY when BOTH adjacent walls bound remaining wood!
                        corner_trapped[ci] = edge_limited[prev_edge] && edge_limited[next_edge];
                    }
                }

                // Tier 1 Rectangular Macro Recognition on standard longitudinal ReferenceSides 1..4:
                // Recognize axis-aligned Lap (open across full width or >= 2 open sides) and Pocket / Mortise!
                if (plane_id >= 1 && plane_id <= 4 && n == 4 && !top_bounded && !prefer_saw) {
                    double min_rx = 1e30, max_rx = -1e30, min_ry = 1e30, max_ry = -1e30;
                    for (const Point& pt : loop_xy) {
                        min_rx = std::min(min_rx, pt[0]);
                        max_rx = std::max(max_rx, pt[0]);
                        min_ry = std::min(min_ry, pt[1]);
                        max_ry = std::max(max_ry, pt[1]);
                    }
                    const double dx = max_rx - min_rx;
                    const double dy = max_ry - min_ry;
                    const double rect_area = dx * dy;
                    const double poly_area = std::abs(signed_area_xy(loop_xy));
                    const bool is_axis_rect =
                        rect_area > 1.0 && std::abs(poly_area - rect_area) <= 1e-3 * rect_area;
                    if (is_axis_rect && dx > 0.5 && dy > 0.5) {
                        const double wrs =
                            (plane_id == 1 || plane_id == 3) ? part.width : part.height;
                        const bool any_trapped = corner_trapped[0] || corner_trapped[1] ||
                                                 corner_trapped[2] || corner_trapped[3];
                        const bool full_across = (min_ry <= 0.2 && max_ry >= wrs - 0.2);

                        // Full-width through-lap (e.g. half-lap, cross-lap, rabbet): ZERO trapped vertical corners!
                        if (full_across && !any_trapped && bot_bounded) {
                            BtlProcessing lap;
                            lap.kind = BtlProcessingKind::lap;
                            lap.name = group_name.empty() ? "Lap" : group_name;
                            lap.group_name = group_name;
                            lap.process_id = next_pid++;
                            lap.reference_plane_id = plane_id;
                            lap.orientation_start = true;
                            lap.start_x = min_rx;
                            lap.start_y = std::max(0.0, min_ry);
                            lap.angle = 90.0;
                            lap.inclination = 90.0;
                            lap.slope = 0.0;
                            lap.length = dx;
                            lap.width = std::min(wrs, max_ry) - std::max(0.0, min_ry);
                            lap.depth = depth;
                            lap.has_limits = true;
                            lap.limits.start =
                                (min_rx > 0.25) ||
                                is_wood_at(from_local(
                                    bound_frame,
                                    Point(min_rx - 0.35, 0.5 * (min_ry + max_ry), -0.5 * depth)
                                ));
                            lap.limits.end =
                                (max_rx < part.length - 0.25) ||
                                is_wood_at(from_local(
                                    bound_frame,
                                    Point(max_rx + 0.35, 0.5 * (min_ry + max_ry), -0.5 * depth)
                                ));
                            lap.limits.front = false;
                            lap.limits.back = false;
                            lap.limits.top = false;
                            lap.limits.bottom = true;
                            part.processings.push_back(std::move(lap));
                            return;
                        }

                        // Thin end/through slot (Thickness <= 40 mm, no female dogbone needed when running through):
                        if (dy <= 40.0 && !any_trapped && !bot_bounded) {
                            BtlProcessing slot;
                            slot.kind = BtlProcessingKind::slot;
                            slot.name = group_name.empty() ? "Slot" : group_name;
                            slot.group_name = group_name;
                            slot.process_id = next_pid++;
                            slot.reference_plane_id = plane_id;
                            slot.orientation_start = true;
                            slot.start_x = min_rx;
                            slot.start_y = min_ry;
                            slot.start_depth = 0.0;
                            slot.angle = 0.0;
                            slot.inclination = 90.0;
                            slot.length = dx;
                            slot.depth = depth;
                            slot.thickness = dy;
                            slot.angle_ref_point = 90.0;
                            slot.angle_opp_point = 90.0;
                            slot.has_limits = true;
                            slot.limits.start =
                                (min_rx > 0.25) ||
                                is_wood_at(from_local(
                                    bound_frame,
                                    Point(min_rx - 0.35, 0.5 * (min_ry + max_ry), -0.5 * depth)
                                ));
                            slot.limits.end =
                                (max_rx < part.length - 0.25) ||
                                is_wood_at(from_local(
                                    bound_frame,
                                    Point(max_rx + 0.35, 0.5 * (min_ry + max_ry), -0.5 * depth)
                                ));
                            slot.limits.front = true;
                            slot.limits.back = true;
                            slot.limits.top = false;
                            slot.limits.bottom = false;
                            part.processings.push_back(std::move(slot));
                            return;
                        }
                    }
                }

                // Tier 2 Contour (<MillContour> or <SawContour>) with baked female dogbone/T-bone <Arc>s!
                BtlProcessing cproc;
                cproc.kind =
                    prefer_saw ? BtlProcessingKind::saw_contour : BtlProcessingKind::mill_contour;
                cproc.name =
                    group_name.empty() ? (prefer_saw ? "SawContour" : "MillContour") : group_name;
                cproc.group_name = group_name;
                cproc.process_id = next_pid++;
                cproc.reference_plane_id = plane_id;
                cproc.tool_position = "left";
                if (part.fabricability == Fabricability::manual_chisel && top_bounded &&
                    bot_bounded) {
                    cproc.recess = "manual";
                }
                cproc.contour.is_dual = false;
                cproc.contour.depth = depth;
                cproc.contour.depth_bounded = bot_bounded;
                cproc.contour.inclination = 0.0;
                cproc.contour.face_limited_top = top_bounded;
                cproc.contour.face_limited_bottom = bot_bounded;
                cproc.contour.principal = build_contour_with_relief(
                    loop_xy,
                    0.0,
                    is_female && !prefer_saw && relief_rad > 0.1,
                    relief_rad,
                    corner_trapped,
                    edge_limited
                );
                part.processings.push_back(std::move(cproc));
                return;
            }

            // Case 2: Ruled tapered / inclined DualContour prism!
            BtlFrame dual_frame;
            std::vector<Point> top_loop;
            std::vector<Point> bot_loop;
            if (!has_posts &&
                detect_ruled_dual_prism(
                    piece_part, pfaces, &part, is_wood_at, dual_frame, top_loop, bot_loop
                )) {
                BtlFrame bound_frame;
                const int plane_id =
                    bind_plane_frame(part, dual_frame, part.user_planes, bound_frame);
                if (bound_frame.x_axis.dot(dual_frame.x_axis) < 0.999999 ||
                    bound_frame.origin.distance(dual_frame.origin) > 1e-5) {
                    for (Point& pt : top_loop) {
                        pt = to_local(bound_frame, from_local(dual_frame, pt));
                    }
                    for (Point& pt : bot_loop) {
                        pt = to_local(bound_frame, from_local(dual_frame, pt));
                    }
                    if (signed_area_xy(top_loop) < 0.0) {
                        std::reverse(top_loop.begin(), top_loop.end());
                        std::reverse(bot_loop.begin(), bot_loop.end());
                    }
                }

                part.fabricability = std::max(part.fabricability, Fabricability::five_axis);
                const size_t n = top_loop.size();
                std::vector<bool> edge_limited(n, true);
                std::vector<bool> corner_trapped(n, false);
                for (size_t ei = 0; ei < n; ei++) {
                    const Point mid = Point(
                        0.25 * (top_loop[ei][0] + top_loop[(ei + 1) % n][0] + bot_loop[ei][0] +
                                bot_loop[(ei + 1) % n][0]),
                        0.25 * (top_loop[ei][1] + top_loop[(ei + 1) % n][1] + bot_loop[ei][1] +
                                bot_loop[(ei + 1) % n][1]),
                        0.5 * (top_loop[ei][2] + bot_loop[ei][2])
                    );
                    const Vector ed(
                        top_loop[(ei + 1) % n][0] - top_loop[ei][0],
                        top_loop[(ei + 1) % n][1] - top_loop[ei][1],
                        0.0
                    );
                    const Vector n_out = ed.magnitude() > EPS
                                             ? Vector(ed[1], -ed[0], 0.0).normalized()
                                             : Vector(1.0, 0.0, 0.0);
                    edge_limited[ei] = is_wood_at(from_local(bound_frame, mid + n_out * 0.5));
                }
                for (size_t ci = 0; ci < n; ci++) {
                    corner_trapped[ci] = edge_limited[(ci + n - 1) % n] && edge_limited[ci];
                }

                BtlProcessing cproc;
                cproc.kind =
                    prefer_saw ? BtlProcessingKind::saw_contour : BtlProcessingKind::mill_contour;
                cproc.name = group_name.empty() ? "DualContour" : group_name;
                cproc.group_name = group_name;
                cproc.process_id = next_pid++;
                cproc.reference_plane_id = plane_id;
                cproc.tool_position = "left";
                cproc.contour.is_dual = true;
                const double z_top = top_loop.front()[2];
                const double z_bot = bot_loop.front()[2];
                cproc.contour.face_limited_top = is_wood_at(
                    from_local(bound_frame, Point(top_loop[0][0], top_loop[0][1], z_top + 0.5))
                );
                cproc.contour.face_limited_bottom = is_wood_at(
                    from_local(bound_frame, Point(bot_loop[0][0], bot_loop[0][1], z_bot - 0.5))
                );
                BtlSimpleContour p_rel = build_contour_with_relief(
                    top_loop,
                    z_top,
                    is_female && !prefer_saw && relief_rad > 0.1,
                    relief_rad,
                    corner_trapped,
                    edge_limited
                );
                BtlSimpleContour a_rel = build_contour_with_relief(
                    bot_loop,
                    z_bot,
                    is_female && !prefer_saw && relief_rad > 0.1,
                    relief_rad,
                    corner_trapped,
                    edge_limited
                );
                if (p_rel.segments.size() == a_rel.segments.size()) {
                    cproc.contour.principal = std::move(p_rel);
                    cproc.contour.associated = std::move(a_rel);
                } else {
                    cproc.contour.principal =
                        build_contour_with_relief(top_loop, z_top, false, 0.0, {}, edge_limited);
                    cproc.contour.associated =
                        build_contour_with_relief(bot_loop, z_bot, false, 0.0, {}, edge_limited);
                }
                part.processings.push_back(std::move(cproc));
                return;
            }

            // Case 3 (Tier 3): Non-prism 3D polyhedron or preserved round posts (e.g. Kawai sectors, Chidori, blind undercuts)!
            // Slice `piece_part` into thin ruled slabs or tetrahedral/convex planar pockets along its shallowest open face,
            // and flag manual_chisel (`Recess="manual"`) whenever posts or blind internal faces exist.
            part.fabricability = Fabricability::manual_chisel;
            // Find the reference side 1..6 with the largest exposed open cap area on `piece_part`.
            int best_side = 3;
            double best_open_area = -1.0;
            for (int side = 1; side <= 6; side++) {
                const BtlFrame rs = reference_side_frame(part, side);
                double area = 0.0;
                for (const PlanarFace& pf : pfaces) {
                    if (pf.normal.dot(rs.z_axis) > 0.5) {
                        std::vector<Point> proj;
                        for (const Point& pt : pf.points) {
                            proj.push_back(to_local(rs, pt));
                        }
                        area += std::abs(signed_area_xy(proj));
                    }
                }
                if (area > best_open_area) {
                    best_open_area = area;
                    best_side = side;
                }
            }
            const BtlFrame rs = reference_side_frame(part, best_side);
            double max_z = -1e30;
            double min_z = 1e30;
            for (const auto& kv : piece_part.vertex) {
                const Point loc = to_local(rs, kv.second.position());
                max_z = std::max(max_z, loc[2]);
                min_z = std::min(min_z, loc[2]);
            }
            // Emit planar-face-bounded FreeContour with Recess="manual" (and attach X3D <Shape> on manual_chisel parts so any BTLx 3D viewer shows the exact target!).
            if (part.shape_mesh.number_of_faces() == 0) {
                part.shape_mesh = cut_part_mesh;
            }
            // Collect convex hull / projected footprint on `rs` for the manual-recess roughing pocket contour.
            std::vector<Point> footprint;
            for (const PlanarFace& pf : pfaces) {
                if (pf.normal.dot(rs.z_axis) > 0.2) {
                    for (const Point& pt : pf.points) {
                        const Point loc = to_local(rs, pt);
                        footprint.emplace_back(loc[0], loc[1], 0.0);
                    }
                }
            }
            if (footprint.size() >= 3) {
                // 2D convex hull of footprint in XY.
                std::sort(footprint.begin(), footprint.end(), [](const Point& a, const Point& b) {
                    return a[0] < b[0] || (a[0] == b[0] && a[1] < b[1]);
                });
                std::vector<Point> hull;
                auto cross2 = [](const Point& o, const Point& a, const Point& b) {
                    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
                };
                for (const Point& pt : footprint) {
                    while (hull.size() >= 2 &&
                           cross2(hull[hull.size() - 2], hull.back(), pt) <= 1e-6) {
                        hull.pop_back();
                    }
                    hull.push_back(pt);
                }
                const size_t lower_sz = hull.size();
                for (size_t hi = footprint.size(); hi > 0; hi--) {
                    const Point& pt = footprint[hi - 1];
                    while (hull.size() > lower_sz &&
                           cross2(hull[hull.size() - 2], hull.back(), pt) <= 1e-6) {
                        hull.pop_back();
                    }
                    hull.push_back(pt);
                }
                if (!hull.empty()) {
                    hull.pop_back();
                }
                hull = clean_closed_ring(hull);
                if (hull.size() >= 3) {
                    BtlProcessing fproc;
                    fproc.kind = BtlProcessingKind::free_contour;
                    fproc.name = group_name.empty() ? "ManualPocket" : group_name;
                    fproc.group_name = group_name;
                    fproc.process_id = next_pid++;
                    fproc.reference_plane_id = best_side;
                    fproc.recess = "manual";
                    fproc.tool_position = "left";
                    fproc.contour.is_dual = false;
                    fproc.contour.depth = std::max(0.1, -min_z);
                    fproc.contour.depth_bounded = true;
                    fproc.contour.face_limited_top = false;
                    fproc.contour.face_limited_bottom = true;
                    fproc.contour.principal = build_contour_with_relief(
                        hull, clean_zero(std::min(0.0, max_z)), false, 0.0, {}, {}
                    );
                    part.processings.push_back(std::move(fproc));
                }
            }
        };

        // Compute what wood remains to be cut from `working_stock_part` to reach `cut_part_mesh`!
        // Group cuts per `InteractionFeatureSolid` source joint when available so <ProcessingGroup> preserves joint names and male/female roles!
        if (solid_feats && !solid_feats->empty()) {
            for (const InteractionFeatureSolid& sf : *solid_feats) {
                if (sf.operation != SolidOperation::subtract || sf.mesh.number_of_faces() == 0) {
                    continue;
                }
                std::string gname = "Cut";
                bool is_female = true;
                bool has_posts = !sf.posts.empty();
                bool prefer_saw = false;

                if (!sf.source.empty()) {
                    const auto it = role_by_source_and_target.find(sf.source + ":" + src.guid);
                    if (it != role_by_source_and_target.end()) {
                        gname = it->second.name;
                        is_female = it->second.is_female;
                        has_posts = has_posts || it->second.has_posts;
                    } else if (const auto src_el = scene.get_element<Element>(sf.source)) {
                        gname = src_el->name.empty() ? "Cut" : src_el->name;
                    }
                    // Check if JointPlateElement specifies slice/cut FabricationType -> prefer SawContour!
                    if (const auto jp = scene.get_element<JointPlateElement>(sf.source)) {
                        for (const InteractionFeaturePlate& conn : jp->connections) {
                            const auto& fab_lists = is_female ? conn.female_fabrication_types
                                                              : conn.male_fabrication_types;
                            if (!fab_lists.empty() && !fab_lists[0].empty()) {
                                const int ftype = fab_lists[0][0];
                                if (ftype == FabricationType::slice ||
                                    ftype == FabricationType::slice_projectsheer ||
                                    ftype == FabricationType::cut ||
                                    ftype == FabricationType::cut_project ||
                                    ftype == FabricationType::cut_projectsheer ||
                                    ftype == FabricationType::cut_reverse) {
                                    prefer_saw = true;
                                }
                            }
                        }
                    }
                }

                // When the source joint carries procedural cutting steps (`JointCutStep`), lower them step-by-step
                // in exact carpentry order instead of lowering their merged boolean union!
                std::vector<Mesh> step_cutters_part;
                if (!sf.source.empty()) {
                    if (const auto proc_joint = scene.get_element<JointElement>(sf.source);
                        proc_joint && !proc_joint->steps.empty()) {
                        const auto tit = std::find(
                            proc_joint->targets.begin(), proc_joint->targets.end(), src.guid
                        );
                        if (tit != proc_joint->targets.end()) {
                            const size_t ti =
                                static_cast<size_t>(tit - proc_joint->targets.begin());
                            const Xform j2part =
                                src.world_to_part * scene.world_xform(proc_joint->guid());
                            for (const JointCutStep& step : proc_joint->target_steps(ti)) {
                                if (step.removal.number_of_faces() > 0) {
                                    step_cutters_part.push_back(step.removal.transformed(j2part));
                                }
                            }
                        }
                    }
                }
                if (step_cutters_part.empty()) {
                    step_cutters_part.push_back(sf.mesh.transformed(src.world_to_part));
                }

                for (Mesh& cutter_part : step_cutters_part) {
                    if (!sf.posts.empty() && sf.post_radius > 0.0) {
                        for (const Line& post : sf.posts) {
                            const Line p_part = post.transformed(src.world_to_part);
                            cutter_part = solid_boolean(
                                cutter_part,
                                drill_mesh(p_part, sf.post_radius, 0.02),
                                SolidOperation::subtract
                            );
                        }
                    }
                    const Mesh taken =
                        solid_boolean(working_stock_part, cutter_part, SolidOperation::intersect);
                    if (taken.number_of_faces() == 0 || compute_volume(taken) <= 1.0) {
                        continue;
                    }
                    for (const Mesh& piece : solid_pieces(taken)) {
                        emit_cut_piece(piece, gname, is_female, has_posts, prefer_saw);
                        working_stock_part =
                            solid_boolean(working_stock_part, piece, SolidOperation::subtract);
                    }
                }
            }
        }
        if (working_stock_part.number_of_faces() > 0 && cut_part_mesh.number_of_faces() > 0 &&
            !part.is_round && dynamic_cast<const EdgeCurvedElement*>(&element) == nullptr &&
            dynamic_cast<const FaceCurvedElement*>(&element) == nullptr) {
            // First peel any global supporting half-space planes of `cut_part_mesh` (e.g. 45-deg miter ridge roofs on butterfly/dovetail/spline keys)
            // as clean Tier 1 <JackRafterCut>s before checking remaining concave pocket residuals!
            for (const PlanarFace& pf : remaining_faces) {
                if (pf.normal.magnitude() <= EPS || pf.points.empty()) {
                    continue;
                }
                const Vector n_keep = -pf.normal.normalized();
                bool supports_all = true;
                for (const auto& kv : cut_part_mesh.vertex) {
                    if ((kv.second.position() - pf.points.front()).dot(n_keep) < -2e-2) {
                        supports_all = false;
                        break;
                    }
                }
                if (!supports_all) {
                    continue;
                }
                const Plane cand_pl = Plane::from_point_normal(pf.points.front(), n_keep);
                const double v_before = compute_volume(working_stock_part);
                const Mesh kept = cut_mesh(working_stock_part, {cand_pl});
                if (kept.number_of_faces() == 0 || v_before - compute_volume(kept) <= 15.0) {
                    continue;
                }
                BtlProcessing jproc;
                if (plane_to_jack_rafter_cut(
                        part,
                        cand_pl,
                        "StockTrimCut",
                        "StockTrim",
                        next_pid,
                        part.user_planes,
                        jproc
                    )) {
                    next_pid++;
                    if (jproc.reference_plane_id >= 100 ||
                        (std::abs(jproc.angle - 90.0) > 0.2 &&
                         std::abs(jproc.inclination - 90.0) > 0.2)) {
                        part.fabricability = std::max(part.fabricability, Fabricability::five_axis);
                    }
                    part.processings.push_back(std::move(jproc));
                    working_stock_part = kept;
                }
            }

            // Subtract already-emitted drills from working_stock_part before checking residual stock difference
            // (e.g. EdgeCurvedElement::cross_laps or stepped miter bevels where a 2D <Outline> was skipped to preserve a mid-thickness tongue).
            Mesh stock_less_drills = working_stock_part;
            for (const Drill& dr : drills) {
                if (dr.axis.to_vector().magnitude() > 1e-3 && dr.radius > 0.0) {
                    stock_less_drills = solid_boolean(
                        stock_less_drills,
                        drill_mesh(dr.axis, dr.radius, 0.05),
                        SolidOperation::subtract
                    );
                }
            }
            const Mesh diff =
                solid_boolean(stock_less_drills, cut_part_mesh, SolidOperation::subtract);
            if (diff.number_of_faces() > 0 && compute_volume(diff) > 15.0) {
                for (const Mesh& piece : solid_pieces(diff)) {
                    emit_cut_piece(piece, "StockTrim", false, false, false);
                    working_stock_part =
                        solid_boolean(working_stock_part, piece, SolidOperation::subtract);
                }
            }
        }

        // -------------------------------------------------------------------
        // 3E. Markings & Member Text Labels (<Marking> and <Text>)
        // -------------------------------------------------------------------
        if (options.emit_markings) {
            BtlProcessing label;
            label.kind = BtlProcessingKind::text;
            label.name = "PartLabel";
            label.process_id = next_pid++;
            label.reference_plane_id = 3;
            label.start_x = std::min(20.0, 0.25 * part.length);
            label.start_y = std::min(20.0, 0.25 * part.width);
            label.angle = 0.0;
            label.height = std::clamp(0.15 * part.width, 8.0, 25.0);
            label.text_value = fmt::format("#{} {}", part.single_member_number, part.designation);
            part.processings.push_back(std::move(label));
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// Step 4 & 5 - Composites and Fabricability summary
// ═══════════════════════════════════════════════════════════════════════════

std::vector<BtlComposite>
WoodBtl::compute_composites(const WoodSession& scene, const std::vector<BtlPart>& parts) const {
    std::vector<BtlComposite> out;
    if (scene.assemblies.empty()) {
        return out;
    }
    std::unordered_map<std::string, const BtlPart*> by_guid;
    for (const BtlPart& p : parts) {
        by_guid[p.element_guid] = &p;
    }
    int comp_uid = 500;
    for (size_t i = 0; i < scene.assemblies.size(); i++) {
        const AssemblyModule& mod = scene.assemblies[i];
        BtlComposite comp;
        comp.name = mod.name.empty() ? fmt::format("module_{}", i) : mod.name;
        comp.guid = braced_guid(scene.guid(), 500 + i);
        comp.uid = comp_uid++;
        for (const std::string& eguid : mod.every_element()) {
            const auto it = by_guid.find(eguid);
            if (it != by_guid.end() && !it->second->transformations.empty()) {
                comp.part_refs.push_back(it->second->transformations.front());
            }
        }
        if (!comp.part_refs.empty()) {
            out.push_back(std::move(comp));
        }
    }
    return out;
}

Fabricability WoodBtl::compute_overall_fabricability(const std::vector<BtlPart>& parts) const {
    Fabricability worst = Fabricability::three_axis;
    for (const BtlPart& p : parts) {
        worst = std::max(worst, p.fabricability);
    }
    return worst;
}

// ═══════════════════════════════════════════════════════════════════════════
// Step 6A - BTLx XML Serializer (Schema-valid BTLx 2.1 / 2.2 / 2.4)
// ═══════════════════════════════════════════════════════════════════════════

std::string WoodBtl::compute_btlx_xml() const {
    const std::string ver = options.btlx_version.empty() ? "2.2.0" : options.btlx_version;
    std::string schema_file = "BTLx_2_2_0.xsd";
    if (ver.starts_with("2.1")) {
        schema_file = "BTLx_2_1_0.xsd";
    } else if (ver.starts_with("2.3")) {
        schema_file = "BTLx_2_3_0.xsd";
    } else if (ver.starts_with("2.4")) {
        schema_file = "BTLx_2_4_0.xsd";
    }

    std::ostringstream os;
    os << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
    os << "<BTLx xmlns=\"https://www.design2machine.com\" Version=\"" << xml_escape(ver)
       << "\" Language=\"en\" xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\" "
          "xsi:schemaLocation=\"https://www.design2machine.com https://www.design2machine.com/btlx/"
       << schema_file << "\">\n";
    os << "  <FileHistory>\n";
    os << "    <InitialExportProgram CompanyName=\"TimberCraft\" ProgramName=\"wood\" "
          "ProgramVersion=\"0.1.0\" FileName=\""
       << xml_escape(_project_name) << ".btlx\"/>\n";
    os << "  </FileHistory>\n";
    os << "  <Project Name=\"" << xml_escape(_project_name) << "\" GUID=\"" << _project_guid
       << "\" ProcessingQuality=\"automatic\" Recess=\"automatic\">\n";

    auto write_coord = [&](const char* tag, const Point& pt, const std::string& indent) {
        os << indent << "<" << tag << " X=\"" << fmt_num(pt[0]) << "\" Y=\"" << fmt_num(pt[1])
           << "\" Z=\"" << fmt_num(pt[2]) << "\"/>\n";
    };
    auto write_vec = [&](const char* tag, const Vector& v, const std::string& indent) {
        os << indent << "<" << tag << " X=\"" << fmt_num(v[0]) << "\" Y=\"" << fmt_num(v[1])
           << "\" Z=\"" << fmt_num(v[2]) << "\"/>\n";
    };
    auto write_position = [&](const BtlFrame& f, const std::string& indent) {
        os << indent << "<Position>\n";
        write_coord("ReferencePoint", f.origin, indent + "  ");
        write_vec("XVector", f.x_axis, indent + "  ");
        write_vec("YVector", f.y_axis, indent + "  ");
        os << indent << "</Position>\n";
    };

    // SegMode:
    //   0 = Outline/Aperture single contour (Inclination + Process)
    //   1 = Outline/Aperture PrincipalContour (Process only)
    //   2 = AssociatedContour (no segment attributes: SimpleContourBaseType)
    //   3 = MillContour/SawContour single contour (Inclination + Recess + FaceLimited)
    //   4 = MillContour/SawContour PrincipalContour (Recess + FaceLimited)
    //   5 = FreeContour single contour (Inclination + Recess)
    //   6 = FreeContour PrincipalContour (Recess only)
    auto write_simple_contour = [&](const char* tag,
                                    const BtlSimpleContour& sc,
                                    int seg_mode,
                                    const std::string& extra_attrs,
                                    const std::string& indent) {
        os << indent << "<" << tag << extra_attrs << ">\n";
        write_coord("StartPoint", sc.start_point, indent + "  ");
        for (const BtlContourSegment& seg : sc.segments) {
            std::string attrs;
            if (seg_mode == 0 || seg_mode == 3 || seg_mode == 5) {
                if (std::abs(seg.inclination) > 1e-4) {
                    attrs += " Inclination=\"" + fmt_num(std::clamp(seg.inclination, -89.9, 89.9)) +
                             "\"";
                }
            }
            if (seg_mode == 0 || seg_mode == 1) {
                attrs += " Process=\"yes\"";
            }
            if (seg_mode == 3 || seg_mode == 4 || seg_mode == 5 || seg_mode == 6) {
                if (!seg.recess.empty()) {
                    attrs += " Recess=\"" + xml_escape(seg.recess) + "\"";
                }
            }
            if (seg_mode == 3 || seg_mode == 4) {
                attrs += std::string(" FaceLimited=\"") + (seg.face_limited ? "yes" : "no") + "\"";
            }
            if (!seg.is_arc) {
                os << indent << "  <Line" << attrs << ">\n";
                write_coord("EndPoint", seg.end_point, indent + "    ");
                os << indent << "  </Line>\n";
            } else {
                os << indent << "  <Arc" << attrs << ">\n";
                write_coord("EndPoint", seg.end_point, indent + "    ");
                write_coord("PointOnArc", seg.point_on_arc, indent + "    ");
                os << indent << "  </Arc>\n";
            }
        }
        os << indent << "</" << tag << ">\n";
    };

    auto write_shape = [&](const Mesh& m, const std::string& indent) {
        if (m.number_of_faces() == 0) {
            return;
        }
        std::map<size_t, size_t> vmap;
        std::vector<Point> pts;
        for (const auto& kv : m.vertex) {
            vmap[kv.first] = pts.size();
            pts.push_back(kv.second.position());
        }
        os << indent << "<Shape>\n";
        os << indent << "  <IndexedFaceSet convex=\"false\" coordIndex=\"";
        bool first_idx = true;
        for (const auto& fkv : m.face) {
            for (const size_t vk : fkv.second) {
                if (!first_idx) {
                    os << " ";
                }
                os << vmap.at(vk);
                first_idx = false;
            }
            os << " -1";
        }
        os << "\">\n";
        os << indent << "    <Coordinate point=\"";
        for (size_t pi = 0; pi < pts.size(); pi++) {
            if (pi > 0) {
                os << " ";
            }
            os << fmt_num(pts[pi][0]) << " " << fmt_num(pts[pi][1]) << " " << fmt_num(pts[pi][2]);
        }
        os << "\"/>\n";
        os << indent << "  </IndexedFaceSet>\n";
        os << indent << "</Shape>\n";
    };

    if (!_raw_parts.empty()) {
        os << "    <Rawparts>\n";
        for (const BtlRawPart& rp : _raw_parts) {
            os << "      <Rawpart SingleMemberNumber=\"" << rp.single_member_number
               << "\" Designation=\"" << xml_escape(rp.designation) << "\" Count=\"1\" Length=\""
               << fmt_num(rp.length) << "\" Height=\"" << fmt_num(rp.height) << "\" Width=\""
               << fmt_num(rp.width) << "\" PartType=\"" << xml_escape(rp.part_type) << "\">\n";
            os << "        <Transformations>\n";
            os << "          <Transformation GUID=\"" << rp.transformation.guid << "\">\n";
            write_position(rp.transformation.position, "            ");
            os << "          </Transformation>\n";
            os << "        </Transformations>\n";
            write_shape(rp.raw_mesh_local, "        ");
            if (!rp.part_refs.empty()) {
                os << "        <PartRefs>\n";
                for (const BtlPlacement& pref : rp.part_refs) {
                    os << "          <PartRef GUID=\"" << pref.guid << "\">\n";
                    write_position(pref.position, "            ");
                    os << "          </PartRef>\n";
                }
                os << "        </PartRefs>\n";
            }
            os << "      </Rawpart>\n";
        }
        os << "    </Rawparts>\n";
    }

    if (!_parts.empty()) {
        os << "    <Parts>\n";
        for (const BtlPart& part : _parts) {
            os << "      <Part SingleMemberNumber=\"" << part.single_member_number
               << "\" OrderNumber=\"" << part.order_number << "\" Designation=\""
               << xml_escape(part.designation) << "\" Annotation=\"" << xml_escape(part.annotation)
               << "\" Count=\"" << part.transformations.size() << "\" Length=\""
               << fmt_num(part.length) << "\" Height=\"" << fmt_num(part.height) << "\" Width=\""
               << fmt_num(part.width) << "\"";
            if (part.start_offset > 0.0) {
                os << " StartOffset=\"" << fmt_num(part.start_offset) << "\"";
            }
            if (part.end_offset > 0.0) {
                os << " EndOffset=\"" << fmt_num(part.end_offset) << "\"";
            }
            os << " ProcessingQuality=\"automatic\">\n";

            os << "        <Transformations>\n";
            for (const BtlPlacement& tr : part.transformations) {
                os << "          <Transformation GUID=\"" << tr.guid << "\">\n";
                write_position(tr.position, "            ");
                os << "          </Transformation>\n";
            }
            os << "        </Transformations>\n";

            if (!part.outlines.empty()) {
                os << "        <Outlines>\n";
                for (const BtlOutline& outl : part.outlines) {
                    os << "          <Outline ReferencePlaneID=\"" << outl.reference_plane_id
                       << "\" Process=\"" << (outl.process ? "yes" : "no") << "\">\n";
                    if (outl.body.is_dual) {
                        os << "            <DualContour>\n";
                        write_simple_contour(
                            "PrincipalContour", outl.body.principal, 1, "", "              "
                        );
                        write_simple_contour(
                            "AssociatedContour", outl.body.associated, 2, "", "              "
                        );
                        os << "            </DualContour>\n";
                    } else {
                        write_simple_contour("Contour", outl.body.principal, 0, "", "            ");
                    }
                    if (!outl.apertures.empty()) {
                        os << "            <Apertures>\n";
                        for (const BtlContourBody& ap : outl.apertures) {
                            os << "              <Aperture Process=\"yes\">\n";
                            if (ap.is_dual) {
                                os << "                <DualContour>\n";
                                write_simple_contour(
                                    "PrincipalContour", ap.principal, 1, "", "                  "
                                );
                                write_simple_contour(
                                    "AssociatedContour", ap.associated, 2, "", "                  "
                                );
                                os << "                </DualContour>\n";
                            } else {
                                write_simple_contour(
                                    "Contour", ap.principal, 0, "", "                "
                                );
                            }
                            os << "              </Aperture>\n";
                        }
                        os << "            </Apertures>\n";
                    }
                    os << "          </Outline>\n";
                }
                os << "        </Outlines>\n";
            }

            os << "        <UserAttributes>\n";
            os << "          <UserAttribute Name=\"Fabricability\" Value=\""
               << to_string(part.fabricability) << "\" Type=\"string\"/>\n";
            os << "        </UserAttributes>\n";

            os << "        <GrainDirection X=\"" << fmt_num(part.grain_direction[0]) << "\" Y=\""
               << fmt_num(part.grain_direction[1]) << "\" Z=\"" << fmt_num(part.grain_direction[2])
               << "\" Align=\"no\"/>\n";
            os << "        <ReferenceSide Side=\"" << std::clamp(part.reference_side, 1, 4)
               << "\" Align=\"no\"/>\n";

            if (!part.user_planes.empty()) {
                os << "        <UserReferencePlanes>\n";
                for (const BtlUserPlane& up : part.user_planes) {
                    os << "          <UserReferencePlane ID=\"" << up.id << "\">\n";
                    write_position(up.frame, "            ");
                    os << "          </UserReferencePlane>\n";
                }
                os << "        </UserReferencePlanes>\n";
            }

            if (!part.processings.empty()) {
                os << "        <Processings>\n";
                for (const BtlProcessing& p : part.processings) {
                    std::string base_attrs = fmt::format(
                        " Name=\"{}\" Process=\"{}\" ProcessID=\"{}\" ReferencePlaneID=\"{}\"",
                        xml_escape(p.name),
                        p.process ? "yes" : "no",
                        p.process_id,
                        p.reference_plane_id
                    );
                    if (!p.recess.empty()) {
                        base_attrs += " Recess=\"" + xml_escape(p.recess) + "\"";
                    }
                    if (!p.group_name.empty()) {
                        base_attrs += " Comment=\"" + xml_escape(p.group_name) + "\"";
                    }

                    auto write_limits = [&](const std::string& ind) {
                        if (!p.has_limits) {
                            return;
                        }
                        os << ind << "<MachiningLimits"
                           << " FaceLimitedStart=\"" << (p.limits.start ? "yes" : "no") << "\""
                           << " FaceLimitedEnd=\"" << (p.limits.end ? "yes" : "no") << "\""
                           << " FaceLimitedFront=\"" << (p.limits.front ? "yes" : "no") << "\""
                           << " FaceLimitedBack=\"" << (p.limits.back ? "yes" : "no") << "\""
                           << " FaceLimitedTop=\"" << (p.limits.top ? "yes" : "no") << "\""
                           << " FaceLimitedBottom=\"" << (p.limits.bottom ? "yes" : "no")
                           << "\"/>\n";
                    };

                    switch (p.kind) {
                    case BtlProcessingKind::jack_rafter_cut:
                        os << "          <JackRafterCut" << base_attrs << ">\n";
                        os << "            <Orientation>" << (p.orientation_start ? "start" : "end")
                           << "</Orientation>\n";
                        os << "            <StartX>" << fmt_num(p.start_x) << "</StartX>\n";
                        os << "            <StartY>" << fmt_num(std::max(0.0, p.start_y))
                           << "</StartY>\n";
                        os << "            <StartDepth>" << fmt_num(std::max(0.0, p.start_depth))
                           << "</StartDepth>\n";
                        os << "            <Angle>" << fmt_num(clamp_angle(p.angle))
                           << "</Angle>\n";
                        os << "            <Inclination>" << fmt_num(clamp_angle(p.inclination))
                           << "</Inclination>\n";
                        os << "          </JackRafterCut>\n";
                        break;

                    case BtlProcessingKind::saw_cut:
                        os << "          <SawCut" << base_attrs << " ToolPosition=\""
                           << p.tool_position << "\">\n";
                        os << "            <StartX>" << fmt_num(p.start_x) << "</StartX>\n";
                        os << "            <StartY>" << fmt_num(p.start_y) << "</StartY>\n";
                        os << "            <StartDepth>" << fmt_num(p.start_depth)
                           << "</StartDepth>\n";
                        os << "            <Angle>" << fmt_num(std::clamp(p.angle, -180.0, 180.0))
                           << "</Angle>\n";
                        os << "            <Inclination>" << fmt_num(clamp_angle(p.inclination))
                           << "</Inclination>\n";
                        os << "            <Bevel>" << fmt_num(std::clamp(p.bevel, -89.9, 89.9))
                           << "</Bevel>\n";
                        os << "            <Length>" << fmt_num(std::max(0.0, p.length))
                           << "</Length>\n";
                        os << "            <Depth>" << fmt_num(std::max(0.0, p.depth))
                           << "</Depth>\n";
                        os << "          </SawCut>\n";
                        break;

                    case BtlProcessingKind::slot:
                        os << "          <Slot" << base_attrs << ">\n";
                        os << "            <Orientation>" << (p.orientation_start ? "start" : "end")
                           << "</Orientation>\n";
                        os << "            <StartX>" << fmt_num(p.start_x) << "</StartX>\n";
                        os << "            <StartY>" << fmt_num(p.start_y) << "</StartY>\n";
                        os << "            <StartDepth>" << fmt_num(std::max(0.0, p.start_depth))
                           << "</StartDepth>\n";
                        os << "            <Angle>" << fmt_num(std::clamp(p.angle, -90.0, 90.0))
                           << "</Angle>\n";
                        os << "            <Inclination>" << fmt_num(clamp_angle(p.inclination))
                           << "</Inclination>\n";
                        os << "            <Length>" << fmt_num(std::max(0.0, p.length))
                           << "</Length>\n";
                        os << "            <Depth>" << fmt_num(std::max(0.0, p.depth))
                           << "</Depth>\n";
                        os << "            <Thickness>" << fmt_num(std::max(0.1, p.thickness))
                           << "</Thickness>\n";
                        os << "            <AngleRefPoint>"
                           << fmt_num(clamp_angle(p.angle_ref_point)) << "</AngleRefPoint>\n";
                        os << "            <AngleOppPoint>"
                           << fmt_num(clamp_angle(p.angle_opp_point)) << "</AngleOppPoint>\n";
                        write_limits("            ");
                        os << "          </Slot>\n";
                        break;

                    case BtlProcessingKind::lap:
                        os << "          <Lap" << base_attrs << ">\n";
                        os << "            <Orientation>" << (p.orientation_start ? "start" : "end")
                           << "</Orientation>\n";
                        os << "            <StartX>" << fmt_num(p.start_x) << "</StartX>\n";
                        os << "            <StartY>" << fmt_num(p.start_y) << "</StartY>\n";
                        os << "            <Angle>" << fmt_num(clamp_angle(p.angle))
                           << "</Angle>\n";
                        os << "            <Inclination>" << fmt_num(clamp_angle(p.inclination))
                           << "</Inclination>\n";
                        os << "            <Slope>" << fmt_num(std::clamp(p.slope, -89.9, 89.9))
                           << "</Slope>\n";
                        os << "            <Length>" << fmt_num(std::max(0.0, p.length))
                           << "</Length>\n";
                        os << "            <Width>" << fmt_num(std::max(0.0, p.width))
                           << "</Width>\n";
                        os << "            <Depth>" << fmt_num(p.depth) << "</Depth>\n";
                        write_limits("            ");
                        os << "          </Lap>\n";
                        break;

                    case BtlProcessingKind::drilling:
                        os << "          <Drilling" << base_attrs << ">\n";
                        os << "            <StartX>" << fmt_num(p.start_x) << "</StartX>\n";
                        os << "            <StartY>" << fmt_num(p.start_y) << "</StartY>\n";
                        os << "            <Angle>" << fmt_num(std::clamp(p.angle, 0.0, 360.0))
                           << "</Angle>\n";
                        os << "            <Inclination>" << fmt_num(clamp_angle(p.inclination))
                           << "</Inclination>\n";
                        os << "            <DepthLimited>" << (p.depth_limited ? "yes" : "no")
                           << "</DepthLimited>\n";
                        os << "            <Depth>" << fmt_num(std::max(0.0, p.depth))
                           << "</Depth>\n";
                        os << "            <Diameter>"
                           << fmt_num(std::clamp(p.diameter, 0.1, 1000.0)) << "</Diameter>\n";
                        os << "          </Drilling>\n";
                        break;

                    case BtlProcessingKind::free_contour:
                    case BtlProcessingKind::mill_contour:
                    case BtlProcessingKind::saw_contour: {
                        const bool is_saw = (p.kind == BtlProcessingKind::saw_contour);
                        const bool is_free = (p.kind == BtlProcessingKind::free_contour);
                        const char* tag =
                            is_saw ? "SawContour" : (is_free ? "FreeContour" : "MillContour");
                        os << "          <" << tag << base_attrs;
                        if (!is_saw) {
                            os << " CounterSink=\"" << (p.counter_sink ? "yes" : "no") << "\"";
                        }
                        os << " ToolPosition=\"" << p.tool_position << "\">\n";
                        if (p.contour.is_dual) {
                            os << "            <DualContour>\n";
                            write_simple_contour(
                                "PrincipalContour",
                                p.contour.principal,
                                is_free ? 6 : 4,
                                "",
                                "              "
                            );
                            write_simple_contour(
                                "AssociatedContour", p.contour.associated, 2, "", "              "
                            );
                            os << "              <MachiningLimits FaceLimitedTop=\""
                               << (p.contour.face_limited_top ? "yes" : "no")
                               << "\" FaceLimitedBottom=\""
                               << (p.contour.face_limited_bottom ? "yes" : "no") << "\"/>\n";
                            os << "            </DualContour>\n";
                        } else {
                            const std::string cattrs = fmt::format(
                                " DepthBounded=\"{}\" Depth=\"{}\" Inclination=\"{}\"",
                                p.contour.depth_bounded ? "yes" : "no",
                                fmt_num(std::max(0.0, p.contour.depth)),
                                fmt_num(std::clamp(p.contour.inclination, -89.9, 89.9))
                            );
                            // Note: in BTLx XSD, <MachiningLimits> is a child INSIDE <Contour> right after the segments!
                            os << "            <Contour" << cattrs << ">\n";
                            write_coord(
                                "StartPoint", p.contour.principal.start_point, "              "
                            );
                            for (const BtlContourSegment& seg : p.contour.principal.segments) {
                                std::string sattrs;
                                if (!seg.recess.empty()) {
                                    sattrs += " Recess=\"" + xml_escape(seg.recess) + "\"";
                                }
                                if (!is_free) {
                                    sattrs += std::string(" FaceLimited=\"") +
                                              (seg.face_limited ? "yes" : "no") + "\"";
                                }
                                if (!seg.is_arc) {
                                    os << "              <Line" << sattrs << ">\n";
                                    write_coord("EndPoint", seg.end_point, "                ");
                                    os << "              </Line>\n";
                                } else {
                                    os << "              <Arc" << sattrs << ">\n";
                                    write_coord("EndPoint", seg.end_point, "                ");
                                    write_coord("PointOnArc", seg.point_on_arc, "                ");
                                    os << "              </Arc>\n";
                                }
                            }
                            os << "              <MachiningLimits FaceLimitedTop=\""
                               << (p.contour.face_limited_top ? "yes" : "no")
                               << "\" FaceLimitedBottom=\""
                               << (p.contour.face_limited_bottom ? "yes" : "no") << "\"/>\n";
                            os << "            </Contour>\n";
                        }
                        os << "          </" << tag << ">\n";
                        break;
                    }

                    case BtlProcessingKind::free_surface: {
                        const NurbsSurface& ns = p.surface;
                        const int deg_u = std::max(1, ns.degree(0));
                        const int deg_v = std::max(1, ns.degree(1));
                        const int cnt_u = ns.cv_count(0);
                        const int cnt_v = ns.cv_count(1);
                        if (cnt_u >= 2 && cnt_v >= 2) {
                            os << "          <FreeSurface" << base_attrs << ">\n";
                            os << "            <Surface DegreeU=\"" << deg_u << "\" DegreeV=\""
                               << deg_v << "\" CountU=\"" << cnt_u << "\" CountV=\"" << cnt_v
                               << "\">\n";
                            os << "              <ControlPoints>\n";
                            for (int iv = 0; iv < cnt_v; iv++) {
                                for (int iu = 0; iu < cnt_u; iu++) {
                                    const Point cv = ns.get_cv(iu, iv);
                                    const double w = ns.is_rational() ? ns.weight(iu, iv) : 1.0;
                                    os << "                <ControlPoint X=\"" << fmt_num(cv[0])
                                       << "\" Y=\"" << fmt_num(cv[1]) << "\" Z=\"" << fmt_num(cv[2])
                                       << "\" W=\"" << fmt_num(w) << "\"/>\n";
                                }
                            }
                            os << "              </ControlPoints>\n";
                            auto write_knots = [&](const char* ktag, int dir) {
                                std::vector<double> knots = ns.get_nurbsknots(dir);
                                os << "              <" << ktag << ">";
                                if (!knots.empty()) {
                                    os << fmt_num(knots.front());
                                    for (const double kv : knots) {
                                        os << " " << fmt_num(kv);
                                    }
                                    os << " " << fmt_num(knots.back());
                                }
                                os << "</" << ktag << ">\n";
                            };
                            write_knots("KnotsU", 0);
                            write_knots("KnotsV", 1);
                            os << "            </Surface>\n";
                            os << "          </FreeSurface>\n";
                        }
                        break;
                    }

                    case BtlProcessingKind::marking:
                        os << "          <Marking" << base_attrs << ">\n";
                        os << "            <StartX>" << fmt_num(p.start_x) << "</StartX>\n";
                        os << "            <StartY>" << fmt_num(p.start_y) << "</StartY>\n";
                        os << "            <Angle>" << fmt_num(std::clamp(p.angle, -180.0, 180.0))
                           << "</Angle>\n";
                        os << "            <LengthLimited>yes</LengthLimited>\n";
                        os << "            <Length>" << fmt_num(std::max(1.0, p.length))
                           << "</Length>\n";
                        os << "            <Style>single</Style>\n";
                        os << "          </Marking>\n";
                        break;

                    case BtlProcessingKind::text:
                        os << "          <Text" << base_attrs << ">\n";
                        os << "            <StartX>" << fmt_num(p.start_x) << "</StartX>\n";
                        os << "            <StartY>" << fmt_num(p.start_y) << "</StartY>\n";
                        os << "            <Angle>" << fmt_num(std::clamp(p.angle, -180.0, 180.0))
                           << "</Angle>\n";
                        os << "            <TextHeightAuto>no</TextHeightAuto>\n";
                        os << "            <TextHeight>" << fmt_num(std::max(1.0, p.height))
                           << "</TextHeight>\n";
                        os << "            <Text>" << xml_escape(p.text_value) << "</Text>\n";
                        os << "          </Text>\n";
                        break;

                    default:
                        break;
                    }
                }
                os << "        </Processings>\n";
            }

            write_shape(part.shape_mesh, "        ");
            os << "      </Part>\n";
        }
        os << "    </Parts>\n";
    }

    if (!_composites.empty()) {
        os << "    <Composites>\n";
        os << "      <Modules>\n";
        for (const BtlComposite& comp : _composites) {
            os << "        <Module Designation=\"" << xml_escape(comp.name)
               << "\" Count=\"1\" Length=\"1000\" Height=\"100\" Width=\"100\">\n";
            os << "          <Transformations>\n";
            os << "            <Transformation GUID=\"" << comp.guid << "\">\n";
            write_position(comp.position, "              ");
            os << "            </Transformation>\n";
            os << "          </Transformations>\n";
            os << "          <PartRefs>\n";
            for (const BtlPlacement& pref : comp.part_refs) {
                os << "            <PartRef GUID=\"" << pref.guid << "\">\n";
                write_position(pref.position, "              ");
                os << "            </PartRef>\n";
            }
            os << "          </PartRefs>\n";
            os << "        </Module>\n";
        }
        os << "      </Modules>\n";
        os << "    </Composites>\n";
    }

    os << "  </Project>\n";
    os << "</BTLx>\n";
    return os.str();
}

// ═══════════════════════════════════════════════════════════════════════════
// Step 6B - Classic BTL V10.6 Fixed-Point ASCII Serializer
// ═══════════════════════════════════════════════════════════════════════════

std::string WoodBtl::compute_btl_ascii() const {
    const int su = std::clamp(options.btl_scale_unit, 1, 3);
    auto fx = [&](double v) {
        return btl_fixed(v, su);
    };
    // Direction vectors in BTL 10.6 TRANSFORMATION / REFERENCEPLANE always use 4 decimals (e.g. 00008192 = 0.8192).
    auto fvec = [&](double v) {
        return btl_fixed(v, 4);
    };

    std::ostringstream os;
    os << "VERSION: \"BTL V10.6\"\n";
    os << "BUILD:   \"10601\"\n";
    os << "[GENERAL]\n";
    os << "PROJECTNUMBER: \"001\"\n";
    os << "PROJECTNAME:   " << btl_quote(_project_name) << "\n";
    os << "PROJECTGUID:   " << btl_quote(_project_guid) << "\n";
    os << "EXPORTRELEASE: \"TimberCraft wood 0.1.0\"\n";
    os << "LANGUAGE:      \"EN\"\n";
    os << "SCALEUNIT:     " << su << "\n";
    os << "PROCESSINGQUALITY: AUTOMATIC\n";

    auto write_refplane = [&](const BtlFrame& f) {
        os << "REFERENCEPLANE: OX:" << fx(f.origin[0]) << "  OY:" << fx(f.origin[1])
           << "  OZ:" << fx(f.origin[2]) << "  XX:" << fvec(f.x_axis[0])
           << "  XY:" << fvec(f.x_axis[1]) << "  XZ:" << fvec(f.x_axis[2])
           << "  YX:" << fvec(f.y_axis[0]) << "  YY:" << fvec(f.y_axis[1])
           << "  YZ:" << fvec(f.y_axis[2]) << "\n";
    };

    for (const BtlPart& part : _parts) {
        os << "[PART]\n";
        os << "SINGLEMEMBERNUMBER: " << part.single_member_number << "\n";
        os << "ORDERNUMBER:        " << part.order_number << "\n";
        os << "DESIGNATION:        " << btl_quote(part.designation) << "\n";
        os << "ANNOTATION:         " << btl_quote(part.annotation) << "\n";
        os << "COUNT:              " << part.transformations.size() << "\n";
        os << "LENGTH:             " << fx(part.length) << "\n";
        os << "HEIGHT:             " << fx(part.height) << "\n";
        os << "WIDTH:              " << fx(part.width) << "\n";
        if (part.start_offset > 0.0) {
            os << "STARTOFFSET:        " << fx(part.start_offset) << "\n";
        }
        if (part.end_offset > 0.0) {
            os << "ENDOFFSET:          " << fx(part.end_offset) << "\n";
        }
        for (const BtlPlacement& tr : part.transformations) {
            os << "UID:                " << tr.uid << "\n";
            os << "TRANSFORMATION:     OX:" << fx(tr.position.origin[0])
               << "  OY:" << fx(tr.position.origin[1]) << "  OZ:" << fx(tr.position.origin[2])
               << "  XX:" << fvec(tr.position.x_axis[0]) << "  XY:" << fvec(tr.position.x_axis[1])
               << "  XZ:" << fvec(tr.position.x_axis[2]) << "  YX:" << fvec(tr.position.y_axis[0])
               << "  YY:" << fvec(tr.position.y_axis[1]) << "  YZ:" << fvec(tr.position.y_axis[2])
               << "\n";
        }
        os << "GRAINDIRECTION:     X:" << fvec(part.grain_direction[0])
           << "  Y:" << fvec(part.grain_direction[1]) << "  Z:" << fvec(part.grain_direction[2])
           << "  ALIGN:NO\n";
        os << "REFERENCESIDE:      SIDE:" << std::clamp(part.reference_side, 1, 4)
           << "  ALIGN:NO\n";
        os << "USERATTRIBUTE:      \"Fabricability\": " << btl_quote(to_string(part.fabricability))
           << "\n";
        os << "PROCESSINGQUALITY:  AUTOMATIC\n";

        int ident = 1;
        auto emit_contour_250 = [&](const BtlContourBody& body,
                                    int plane_id,
                                    int p13_type,
                                    const std::string& label,
                                    const std::string& recess_mode) {
            const int side_key = (plane_id >= 1 && plane_id <= 4) ? plane_id : 0;
            const BtlFrame custom_rp = resolve_plane(part, plane_id);
            if (!body.is_dual) {
                const int start_id = ident++;
                const size_t seg_count = body.principal.segments.size();
                os << "PROCESSKEY:  4-250-" << side_key << "  " << label << "\n";
                if (side_key == 0) {
                    write_refplane(custom_rp);
                }
                const int next_first = seg_count > 0 ? ident : 0;
                os << "PROCESSPARAMETERS:  P01:" << fx(body.principal.start_point[0])
                   << "  P02:" << fx(body.principal.start_point[1]) << "  P03:" << fx(-body.depth)
                   << "  P06:" << fx(body.inclination) << "  P08:" << fx(0.0)
                   << "  P09:" << fx(static_cast<double>(next_first))
                   << "  P13:" << fx(static_cast<double>(p13_type)) << "  P15:" << fx(1.0) << "\n";
                if (recess_mode == "manual") {
                    os << "RECESS: MANUAL\n";
                }
                os << "PROCESSIDENT: " << start_id << "\n";
                for (size_t si = 0; si < seg_count; si++) {
                    const BtlContourSegment& seg = body.principal.segments[si];
                    const int cur_id = ident++;
                    const int nxt_id = (si + 1 < seg_count) ? ident : 0;
                    os << "PROCESSKEY:  4-250-" << side_key << "\n";
                    os << "PROCESSPARAMETERS:  P01:" << fx(seg.end_point[0])
                       << "  P02:" << fx(seg.end_point[1]) << "  P03:" << fx(seg.end_point[2])
                       << "  P08:" << fx(seg.is_arc ? 2.0 : 1.0)
                       << "  P09:" << fx(static_cast<double>(nxt_id));
                    if (seg.is_arc) {
                        os << "  P10:" << fx(seg.point_on_arc[0])
                           << "  P11:" << fx(seg.point_on_arc[1])
                           << "  P12:" << fx(seg.point_on_arc[2]);
                    }
                    os << "\nPROCESSIDENT: " << cur_id << "\n";
                }
            } else {
                const size_t seg_count = body.principal.segments.size();
                const int p_start_id = ident;
                const int a_start_id = ident + 1 + static_cast<int>(seg_count);
                // Principal contour (P08 = 100 at startpoint, P06 = a_start_id)
                const int p0_id = ident++;
                os << "PROCESSKEY:  4-250-" << side_key << "  " << label << "\n";
                if (side_key == 0) {
                    write_refplane(custom_rp);
                }
                os << "PROCESSPARAMETERS:  P01:" << fx(body.principal.start_point[0])
                   << "  P02:" << fx(body.principal.start_point[1])
                   << "  P03:" << fx(body.principal.start_point[2])
                   << "  P06:" << fx(static_cast<double>(a_start_id)) << "  P08:" << fx(100.0)
                   << "  P09:" << fx(static_cast<double>(seg_count > 0 ? ident : 0))
                   << "  P13:" << fx(static_cast<double>(p13_type)) << "  P15:" << fx(1.0) << "\n";
                os << "PROCESSIDENT: " << p0_id << "\n";
                for (size_t si = 0; si < seg_count; si++) {
                    const BtlContourSegment& seg = body.principal.segments[si];
                    const int cur_id = ident++;
                    const int nxt_id = (si + 1 < seg_count) ? ident : 0;
                    os << "PROCESSKEY:  4-250-" << side_key << "\n";
                    os << "PROCESSPARAMETERS:  P01:" << fx(seg.end_point[0])
                       << "  P02:" << fx(seg.end_point[1]) << "  P03:" << fx(seg.end_point[2])
                       << "  P08:" << fx(seg.is_arc ? 2.0 : 1.0)
                       << "  P09:" << fx(static_cast<double>(nxt_id));
                    if (seg.is_arc) {
                        os << "  P10:" << fx(seg.point_on_arc[0])
                           << "  P11:" << fx(seg.point_on_arc[1])
                           << "  P12:" << fx(seg.point_on_arc[2]);
                    }
                    os << "\nPROCESSIDENT: " << cur_id << "\n";
                }
                // Associated contour (P08 = 101 at startpoint, P06 = p_start_id)
                const int a0_id = ident++;
                const size_t aseg_count = body.associated.segments.size();
                os << "PROCESSKEY:  4-250-" << side_key << "\n";
                os << "PROCESSPARAMETERS:  P01:" << fx(body.associated.start_point[0])
                   << "  P02:" << fx(body.associated.start_point[1])
                   << "  P03:" << fx(body.associated.start_point[2])
                   << "  P06:" << fx(static_cast<double>(p_start_id)) << "  P08:" << fx(101.0)
                   << "  P09:" << fx(static_cast<double>(aseg_count > 0 ? ident : 0)) << "\n";
                os << "PROCESSIDENT: " << a0_id << "\n";
                for (size_t si = 0; si < aseg_count; si++) {
                    const BtlContourSegment& seg = body.associated.segments[si];
                    const int cur_id = ident++;
                    const int nxt_id = (si + 1 < aseg_count) ? ident : 0;
                    os << "PROCESSKEY:  4-250-" << side_key << "\n";
                    os << "PROCESSPARAMETERS:  P01:" << fx(seg.end_point[0])
                       << "  P02:" << fx(seg.end_point[1]) << "  P03:" << fx(seg.end_point[2])
                       << "  P08:" << fx(seg.is_arc ? 2.0 : 1.0)
                       << "  P09:" << fx(static_cast<double>(nxt_id));
                    if (seg.is_arc) {
                        os << "  P10:" << fx(seg.point_on_arc[0])
                           << "  P11:" << fx(seg.point_on_arc[1])
                           << "  P12:" << fx(seg.point_on_arc[2]);
                    }
                    os << "\nPROCESSIDENT: " << cur_id << "\n";
                }
            }
        };

        // Emit processed Outlines & Apertures as 4-250-X contours in BTL 10.6 so legacy viewers machine them too!
        for (const BtlOutline& outl : part.outlines) {
            if (outl.process) {
                emit_contour_250(outl.body, outl.reference_plane_id, 2, "Outline", "");
            }
            for (const BtlContourBody& ap : outl.apertures) {
                emit_contour_250(ap, outl.reference_plane_id, 2, "Aperture", "");
            }
        }

        for (const BtlProcessing& p : part.processings) {
            const int side_key =
                (p.reference_plane_id >= 1 && p.reference_plane_id <= 4) ? p.reference_plane_id : 0;
            const BtlFrame rp = resolve_plane(part, p.reference_plane_id);
            switch (p.kind) {
            case BtlProcessingKind::jack_rafter_cut:
                os << "PROCESSKEY:  " << (p.orientation_start ? 1 : 2) << "-010-" << side_key
                   << "  " << p.name << "\n";
                if (side_key == 0) {
                    write_refplane(rp);
                }
                os << "PROCESSPARAMETERS:  P01:" << fx(p.start_x) << "  P02:" << fx(p.start_y)
                   << "  P03:" << fx(p.start_depth) << "  P06:" << fx(p.angle)
                   << "  P07:" << fx(p.inclination) << "\n";
                os << "PROCESSIDENT: " << ident++ << "\n";
                break;

            case BtlProcessingKind::saw_cut:
                os << "PROCESSKEY:  0-013-" << side_key << "  " << p.name << "\n";
                if (side_key == 0) {
                    write_refplane(rp);
                }
                os << "PROCESSPARAMETERS:  P01:" << fx(p.start_x) << "  P02:" << fx(p.start_y)
                   << "  P03:" << fx(p.start_depth) << "  P06:" << fx(p.angle)
                   << "  P07:" << fx(p.inclination) << "  P08:" << fx(p.bevel)
                   << "  P11:" << fx(p.depth) << "  P12:" << fx(p.length) << "\n";
                os << "PROCESSIDENT: " << ident++ << "\n";
                break;

            case BtlProcessingKind::slot:
                os << "PROCESSKEY:  3-016-" << side_key << "  " << p.name << "\n";
                if (side_key == 0) {
                    write_refplane(rp);
                }
                os << "PROCESSPARAMETERS:  P01:" << fx(p.start_x) << "  P02:" << fx(p.start_y)
                   << "  P03:" << fx(p.start_depth) << "  P06:" << fx(p.angle)
                   << "  P07:" << fx(p.inclination) << "  P11:" << fx(p.depth)
                   << "  P12:" << fx(p.length) << "  P13:" << fx(p.thickness) << "\n";
                os << "PROCESSIDENT: " << ident++ << "\n";
                break;

            case BtlProcessingKind::lap:
                os << "PROCESSKEY:  3-030-" << side_key << "  " << p.name << "\n";
                if (side_key == 0) {
                    write_refplane(rp);
                }
                os << "PROCESSPARAMETERS:  P01:" << fx(p.start_x) << "  P02:" << fx(p.start_y)
                   << "  P06:" << fx(p.angle) << "  P07:" << fx(p.inclination)
                   << "  P08:" << fx(p.slope) << "  P11:" << fx(p.depth) << "  P12:" << fx(p.length)
                   << "  P14:" << fx(p.width) << "\n";
                os << "PROCESSIDENT: " << ident++ << "\n";
                break;

            case BtlProcessingKind::drilling:
                os << "PROCESSKEY:  3-040-" << side_key << "  " << p.name << "\n";
                if (side_key == 0) {
                    write_refplane(rp);
                }
                os << "PROCESSPARAMETERS:  P01:" << fx(p.start_x) << "  P02:" << fx(p.start_y)
                   << "  P03:" << fx(0.0) << "  P06:" << fx(p.angle)
                   << "  P07:" << fx(p.inclination)
                   << "  P11:" << fx(p.depth_limited ? p.depth : 0.0) << "  P12:" << fx(p.diameter)
                   << "\n";
                os << "PROCESSIDENT: " << ident++ << "\n";
                break;

            case BtlProcessingKind::free_contour:
            case BtlProcessingKind::mill_contour:
            case BtlProcessingKind::saw_contour: {
                const int p13 = (p.kind == BtlProcessingKind::saw_contour)
                                    ? 1
                                    : (p.kind == BtlProcessingKind::mill_contour ? 2 : 0);
                emit_contour_250(p.contour, p.reference_plane_id, p13, p.name, p.recess);
                break;
            }

            case BtlProcessingKind::text:
                if (side_key >= 1 && side_key <= 4) {
                    os << "PROCESSKEY:  4-061-" << side_key << "  " << p.name << "\n";
                    os << "PROCESSPARAMETERS:  P01:" << fx(p.start_x) << "  P02:" << fx(p.start_y)
                       << "  P06:" << fx(p.angle) << "  P11:" << fx(p.height)
                       << "  P15:" << btl_quote(p.text_value) << "\n";
                    os << "PROCESSIDENT: " << ident++ << "\n";
                }
                break;

            default:
                break;
            }
        }
    }
    return os.str();
}

// ═══════════════════════════════════════════════════════════════════════════
// Step 7 - CNC Toolpath Generator & Session Visualizer
// ═══════════════════════════════════════════════════════════════════════════

namespace {

/// Offsets a 2D XY ring using Clipper2 round cutter compensation (`delta > 0` outward, `delta < 0` inward).
std::vector<std::vector<Point>>
offset_contour_rings_xy(const std::vector<Point>& ring_xy, double delta, double z_val) {
    std::vector<std::vector<Point>> out;
    if (ring_xy.size() < 3) {
        return out;
    }
    Clipper2Lib::PathD subj;
    subj.reserve(ring_xy.size());
    for (const Point& pt : ring_xy) {
        if (subj.empty() || std::hypot(pt[0] - subj.back().x, pt[1] - subj.back().y) > 1e-4) {
            subj.emplace_back(pt[0], pt[1]);
        }
    }
    if (subj.size() >= 3 &&
        std::hypot(subj.front().x - subj.back().x, subj.front().y - subj.back().y) <= 1e-4) {
        subj.pop_back();
    }
    if (subj.size() < 3) {
        return out;
    }
    const Clipper2Lib::PathsD res = Clipper2Lib::InflatePaths(
        Clipper2Lib::PathsD{subj},
        delta,
        Clipper2Lib::JoinType::Round,
        Clipper2Lib::EndType::Polygon,
        2.0,
        4
    );
    for (const Clipper2Lib::PathD& path : res) {
        if (path.size() < 3 || std::abs(Clipper2Lib::Area(path)) < 0.25) {
            continue;
        }
        std::vector<Point> loop;
        loop.reserve(path.size() + 1);
        for (const Clipper2Lib::PointD& p : path) {
            loop.emplace_back(p.x, p.y, z_val);
        }
        loop.push_back(loop.front());
        out.push_back(std::move(loop));
    }
    return out;
}

/// Samples a BtlSimpleContour into an open 2D XY ring, optionally pushing `FaceLimited="no"` open mouth segments outward into air by `open_push`.
std::vector<Point> sample_contour_with_open_push(
    const BtlSimpleContour& sc, double open_push, double chord_tol = 0.12
) {
    if (open_push <= 1e-4) {
        std::vector<Point> pts = sample_simple_contour(sc, chord_tol).get_points();
        if (pts.size() > 1 && pts.front().distance(pts.back()) <= 1e-4) {
            pts.pop_back();
        }
        return pts;
    }
    // Union the void polygon with an air-entry tab of depth `open_push` across every `!face_limited` line segment!
    std::vector<Point> base_pts = sample_simple_contour(sc, chord_tol).get_points();
    if (base_pts.size() > 1 && base_pts.front().distance(base_pts.back()) <= 1e-4) {
        base_pts.pop_back();
    }
    if (base_pts.size() < 3) {
        return base_pts;
    }
    Clipper2Lib::PathsD pieces;
    Clipper2Lib::PathD main_ring;
    for (const Point& p : base_pts) {
        main_ring.emplace_back(p[0], p[1]);
    }
    pieces.push_back(std::move(main_ring));

    Point curr = sc.start_point;
    for (const BtlContourSegment& seg : sc.segments) {
        const Point next = seg.end_point;
        if (!seg.is_arc && !seg.face_limited) {
            const Vector ed(next[0] - curr[0], next[1] - curr[1], 0.0);
            if (ed.magnitude() > 1e-3) {
                const Vector n_out = Vector(ed[1], -ed[0], 0.0).normalized();
                const Point a0 = curr - n_out * 0.1;
                const Point b0 = next - n_out * 0.1;
                const Point b1 = next + n_out * open_push;
                const Point a1 = curr + n_out * open_push;
                Clipper2Lib::PathD tab = {
                    Clipper2Lib::PointD(a0[0], a0[1]),
                    Clipper2Lib::PointD(b0[0], b0[1]),
                    Clipper2Lib::PointD(b1[0], b1[1]),
                    Clipper2Lib::PointD(a1[0], a1[1]),
                };
                if (Clipper2Lib::Area(tab) < 0.0) {
                    std::reverse(tab.begin(), tab.end());
                }
                pieces.push_back(std::move(tab));
            }
        }
        curr = next;
    }
    const Clipper2Lib::PathsD merged =
        Clipper2Lib::Union(pieces, Clipper2Lib::FillRule::NonZero, 4);
    size_t best_i = 0;
    double best_a = -1.0;
    for (size_t i = 0; i < merged.size(); i++) {
        const double a = std::abs(Clipper2Lib::Area(merged[i]));
        if (a > best_a) {
            best_a = a;
            best_i = i;
        }
    }
    if (merged.empty() || merged[best_i].size() < 3) {
        return base_pts;
    }
    std::vector<Point> out;
    out.reserve(merged[best_i].size());
    for (const Clipper2Lib::PointD& p : merged[best_i]) {
        out.emplace_back(p.x, p.y, sc.start_point[2]);
    }
    return out;
}

/// Transforms a local ReferencePlane Polyline into PartRef coordinates.
Polyline rp_polyline_to_part(const BtlFrame& rp, const std::vector<Point>& pts_rp) {
    std::vector<Point> pts;
    pts.reserve(pts_rp.size());
    for (const Point& p : pts_rp) {
        pts.push_back(from_local(rp, p));
    }
    return Polyline(pts);
}

/// Clips a Plane (in PartRef) against the stock box `[0, L] x [0, H] x [0, W]`, returning the ordered intersection polygon.
std::vector<Point> stock_plane_polygon(const BtlPart& part, const Plane& pl) {
    const Vector n = pl.z_axis().normalized();
    const Point o = pl.origin();
    const std::array<Point, 8> c = {
        Point(0.0, 0.0, 0.0),
        Point(part.length, 0.0, 0.0),
        Point(part.length, part.height, 0.0),
        Point(0.0, part.height, 0.0),
        Point(0.0, 0.0, part.width),
        Point(part.length, 0.0, part.width),
        Point(part.length, part.height, part.width),
        Point(0.0, part.height, part.width),
    };
    static constexpr std::array<std::array<int, 2>, 12> EDGES = {{
        {0, 1},
        {1, 2},
        {2, 3},
        {3, 0},
        {4, 5},
        {5, 6},
        {6, 7},
        {7, 4},
        {0, 4},
        {1, 5},
        {2, 6},
        {3, 7},
    }};
    std::vector<Point> hits;
    for (const auto& [ia, ib] : EDGES) {
        const double da = (c[ia] - o).dot(n);
        const double db = (c[ib] - o).dot(n);
        if (std::abs(da) <= 1e-5) {
            hits.push_back(c[ia]);
        }
        if (std::abs(db) <= 1e-5) {
            hits.push_back(c[ib]);
        }
        if ((da < -1e-5 && db > 1e-5) || (da > 1e-5 && db < -1e-5)) {
            const double t = da / (da - db);
            hits.push_back(c[ia] + (c[ib] - c[ia]) * t);
        }
    }
    std::vector<Point> uniq;
    for (const Point& h : hits) {
        bool dup = false;
        for (const Point& u : uniq) {
            if (u.distance(h) < 1e-3) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            uniq.push_back(h);
        }
    }
    if (uniq.size() < 3) {
        return {};
    }
    const Point ctr = Point::centroid(uniq);
    const Vector ref_x = std::abs(n.dot(Vector::x_axis())) < 0.9
                             ? (Vector::x_axis() - n * Vector::x_axis().dot(n)).normalized()
                             : (Vector::y_axis() - n * Vector::y_axis().dot(n)).normalized();
    const Vector ref_y = n.cross(ref_x).normalized();
    std::sort(uniq.begin(), uniq.end(), [&](const Point& a, const Point& b) {
        const Vector va = a - ctr;
        const Vector vb = b - ctr;
        return std::atan2(va.dot(ref_y), va.dot(ref_x)) < std::atan2(vb.dot(ref_y), vb.dot(ref_x));
    });
    return uniq;
}

} // namespace

std::vector<BtlToolpath> WoodBtl::compute_toolpaths(const std::vector<BtlPart>& parts) const {
    std::vector<BtlToolpath> all_tps;

    for (const BtlPart& part : parts) {
        if (part.element_type == "JointPlateKey" && part.outlines.empty() &&
            part.processings.size() <= 1) {
            // Even rectangular/butterfly keys get an outer perimeter profiling toolpath if outlined below!
        }
        const double nom_diam =
            std::max(4.0, part.is_plate ? options.plate_tool_diameter : options.beam_tool_diameter);
        const double z_safe = 14.0;

        auto emit_contour_tp = [&](const BtlContourBody& body,
                                   int plane_id,
                                   const std::string& op_name,
                                   bool is_outer_perimeter,
                                   bool is_saw) {
            const BtlFrame rp = resolve_plane(part, plane_id);
            double tool_d = nom_diam;
            // Match effective relief radius if this contour was shrunk for a miniature feature.
            for (const BtlContourSegment& s : body.principal.segments) {
                if (s.is_relief_arc && s.arc_radius > 0.2) {
                    tool_d = std::min(
                        tool_d, std::max(2.0, 2.0 * (s.arc_radius - options.relief_margin))
                    );
                }
            }
            const double r = 0.5 * tool_d;
            const double z_top = body.principal.start_point[2];
            const double z_bot =
                body.is_dual ? body.associated.start_point[2] : (z_top - std::max(0.5, body.depth));
            const double total_dz = std::max(0.5, z_top - z_bot);

            bool has_open_seg = false;
            for (const BtlContourSegment& s : body.principal.segments) {
                if (!s.is_arc && !s.face_limited) {
                    has_open_seg = true;
                    break;
                }
            }
            const double open_push = (!is_outer_perimeter && has_open_seg) ? (1.65 * r) : 0.0;
            const std::vector<Point> ring_top =
                sample_contour_with_open_push(body.principal, open_push);
            const std::vector<Point> ring_bot =
                body.is_dual ? sample_contour_with_open_push(body.associated, open_push) : ring_top;
            if (ring_top.size() < 3) {
                return;
            }

            const double delta = is_outer_perimeter ? +r : -r;
            std::vector<std::vector<Point>> off_top =
                offset_contour_rings_xy(ring_top, delta, z_top);
            std::vector<std::vector<Point>> off_bot =
                offset_contour_rings_xy(ring_bot, delta, z_bot);
            if (off_top.empty()) {
                // Fallback for ultra-thin kerf narrower than nominal tool: trace exact contour centerline!
                std::vector<Point> cl_t = ring_top;
                cl_t.push_back(cl_t.front());
                off_top.push_back(std::move(cl_t));
                std::vector<Point> cl_b = ring_bot;
                for (Point& p : cl_b) {
                    p[2] = z_bot;
                }
                cl_b.push_back(cl_b.front());
                off_bot.push_back(std::move(cl_b));
            }

            BtlToolpath tp;
            tp.single_member_number = part.single_member_number;
            tp.part_name = part.designation;
            tp.operation_name = op_name;
            tp.tool_kind = is_saw ? BtlToolKind::saw_blade : BtlToolKind::end_mill;
            tp.tool_diameter = tool_d;
            tp.reference_plane_id = plane_id;
            tp.five_axis = body.is_dual || plane_id >= 100;

            const int n_passes = std::clamp(
                static_cast<int>(std::ceil(total_dz / std::max(12.0, 1.8 * tool_d))), 1, 2
            );

            for (size_t ri = 0; ri < off_top.size(); ri++) {
                const std::vector<Point>& loop_t = off_top[ri];
                const std::vector<Point>& loop_b = (ri < off_bot.size()) ? off_bot[ri] : loop_t;
                if (loop_t.size() < 3) {
                    continue;
                }
                const Point entry_safe(loop_t.front()[0], loop_t.front()[1], z_top + z_safe);
                Point last_end = entry_safe;

                // Optional inner pocket-clearing ring on wide closed cavities (at finish depth).
                if (!is_outer_perimeter && !has_open_seg) {
                    const std::vector<std::vector<Point>> inner_clear =
                        offset_contour_rings_xy(ring_top, -2.3 * r, 0.5 * (z_top + z_bot));
                    for (const std::vector<Point>& ic : inner_clear) {
                        if (ic.size() >= 4) {
                            const Point ic_safe(ic.front()[0], ic.front()[1], z_top + z_safe);
                            tp.segments.push_back(
                                BtlToolSegment{
                                    BtlMotionKind::lead_in,
                                    rp_polyline_to_part(rp, {ic_safe, ic.front()})
                                }
                            );
                            tp.segments.push_back(
                                BtlToolSegment{BtlMotionKind::cut, rp_polyline_to_part(rp, ic)}
                            );
                            tp.segments.push_back(
                                BtlToolSegment{
                                    BtlMotionKind::retract,
                                    rp_polyline_to_part(rp, {ic.back(), ic_safe})
                                }
                            );
                        }
                    }
                }

                for (int pass = 1; pass <= n_passes; pass++) {
                    const double alpha = static_cast<double>(pass) / static_cast<double>(n_passes);
                    std::vector<Point> pass_pts;
                    pass_pts.reserve(loop_t.size());
                    if (body.is_dual && loop_t.size() == loop_b.size()) {
                        for (size_t k = 0; k < loop_t.size(); k++) {
                            pass_pts.push_back(loop_t[k] + (loop_b[k] - loop_t[k]) * alpha);
                        }
                    } else {
                        const double z_p = z_top * (1.0 - alpha) + z_bot * alpha;
                        for (const Point& pt : loop_t) {
                            pass_pts.emplace_back(pt[0], pt[1], z_p);
                        }
                    }
                    tp.segments.push_back(
                        BtlToolSegment{
                            BtlMotionKind::lead_in,
                            rp_polyline_to_part(rp, {last_end, pass_pts.front()})
                        }
                    );
                    tp.segments.push_back(
                        BtlToolSegment{BtlMotionKind::cut, rp_polyline_to_part(rp, pass_pts)}
                    );
                    last_end = pass_pts.back();
                }

                const Point exit_safe(last_end[0], last_end[1], z_top + z_safe);
                tp.segments.push_back(
                    BtlToolSegment{
                        BtlMotionKind::retract, rp_polyline_to_part(rp, {last_end, exit_safe})
                    }
                );

                // For 5-axis DualContours, emit periodic flank tool-axis orientation rulings!
                if (body.is_dual && !off_bot.empty()) {
                    const std::vector<Point>& lb = off_bot[std::min(ri, off_bot.size() - 1)];
                    const size_t step = std::max<size_t>(1, loop_t.size() / 6);
                    for (size_t k = 0; k + 1 < loop_t.size(); k += step) {
                        const Point& pt_top = loop_t[k];
                        // Closest XY point on lb for clean flank ruling direction.
                        size_t best_j = 0;
                        double best_d2 = 1e30;
                        for (size_t j = 0; j < lb.size(); j++) {
                            const double d2 = (lb[j][0] - pt_top[0]) * (lb[j][0] - pt_top[0]) +
                                              (lb[j][1] - pt_top[1]) * (lb[j][1] - pt_top[1]);
                            if (d2 < best_d2) {
                                best_d2 = d2;
                                best_j = j;
                            }
                        }
                        const Point pt_bot = lb[best_j];
                        const Vector axis_dir = (pt_top - pt_bot).normalized();
                        const Point shank_tip = pt_top + axis_dir * (0.8 * z_safe);
                        tp.segments.push_back(
                            BtlToolSegment{
                                BtlMotionKind::tool_axis,
                                rp_polyline_to_part(rp, {pt_bot, shank_tip})
                            }
                        );
                    }
                }
            }

            if (!tp.segments.empty()) {
                all_tps.push_back(std::move(tp));
            }
        };

        for (const BtlOutline& outl : part.outlines) {
            if (outl.process) {
                emit_contour_tp(outl.body, outl.reference_plane_id, "Outline", true, false);
            }
            for (const BtlContourBody& ap : outl.apertures) {
                emit_contour_tp(ap, outl.reference_plane_id, "Aperture", false, false);
            }
        }

        std::vector<std::pair<size_t, Plane>> all_jack_planes;
        for (size_t pi = 0; pi < part.processings.size(); pi++) {
            const BtlProcessing& jp = part.processings[pi];
            if (jp.process && jp.kind == BtlProcessingKind::jack_rafter_cut) {
                all_jack_planes.emplace_back(pi, jack_rafter_cut_plane(part, jp));
            }
        }
        for (size_t proc_idx = 0; proc_idx < part.processings.size(); proc_idx++) {
            const BtlProcessing& proc = part.processings[proc_idx];
            if (!proc.process) {
                continue;
            }
            switch (proc.kind) {
            case BtlProcessingKind::free_contour:
            case BtlProcessingKind::mill_contour:
            case BtlProcessingKind::saw_contour:
                emit_contour_tp(
                    proc.contour,
                    proc.reference_plane_id,
                    proc.name,
                    false,
                    proc.kind == BtlProcessingKind::saw_contour
                );
                break;

            case BtlProcessingKind::drilling: {
                const BtlFrame rp = resolve_plane(part, proc.reference_plane_id);
                const double ang = proc.angle * DEG_TO_RAD;
                const double inc = proc.inclination * DEG_TO_RAD;
                const Vector h_rs(-std::cos(ang), std::sin(ang), 0.0);
                const Vector d_rs =
                    (h_rs * std::cos(inc) - Vector(0.0, 0.0, 1.0) * std::sin(inc)).normalized();
                const Point p_entry_rs(proc.start_x, proc.start_y, 0.0);
                const double sin_inc = std::max(1e-3, std::sin(inc));
                const double slant = proc.depth / sin_inc;
                const Point p_bot_rs = p_entry_rs + d_rs * slant;
                const Point p_safe_rs = p_entry_rs - d_rs * z_safe;

                BtlToolpath tp;
                tp.single_member_number = part.single_member_number;
                tp.part_name = part.designation;
                tp.operation_name = proc.name;
                tp.tool_kind = BtlToolKind::drill_bit;
                tp.tool_diameter = proc.diameter;
                tp.reference_plane_id = proc.reference_plane_id;
                tp.five_axis =
                    proc.reference_plane_id >= 100 || std::abs(proc.inclination - 90.0) > 0.2;

                tp.segments.push_back(
                    BtlToolSegment{
                        BtlMotionKind::lead_in, rp_polyline_to_part(rp, {p_safe_rs, p_entry_rs})
                    }
                );
                tp.segments.push_back(
                    BtlToolSegment{
                        BtlMotionKind::cut, rp_polyline_to_part(rp, {p_entry_rs, p_bot_rs})
                    }
                );

                // Entry bore perimeter circle (and bottom circle for blind counterbores) so bore diameter is visually verified!
                const double rad = 0.5 * proc.diameter;
                if (rad >= 1.0) {
                    const Vector u_perp =
                        std::abs(d_rs.dot(Vector::x_axis())) < 0.9
                            ? (Vector::x_axis() - d_rs * Vector::x_axis().dot(d_rs)).normalized()
                            : (Vector::y_axis() - d_rs * Vector::y_axis().dot(d_rs)).normalized();
                    const Vector v_perp = d_rs.cross(u_perp).normalized();
                    std::vector<Point> ring_e;
                    std::vector<Point> ring_b;
                    constexpr int N_SEG = 24;
                    for (int s = 0; s <= N_SEG; s++) {
                        const double th = (2.0 * PI * static_cast<double>(s)) / N_SEG;
                        const Vector off =
                            u_perp * (rad * std::cos(th)) + v_perp * (rad * std::sin(th));
                        Point pt_e = p_entry_rs + off;
                        if (std::abs(d_rs[2]) > 0.15) {
                            pt_e =
                                pt_e - d_rs * (pt_e[2] / d_rs[2]); // Project flush onto z_rs = 0!
                        }
                        ring_e.push_back(pt_e);
                        if (proc.depth_limited) {
                            ring_b.push_back(p_bot_rs + off);
                        }
                    }
                    tp.segments.push_back(
                        BtlToolSegment{BtlMotionKind::cut, rp_polyline_to_part(rp, ring_e)}
                    );
                    if (proc.depth_limited) {
                        tp.segments.push_back(
                            BtlToolSegment{BtlMotionKind::cut, rp_polyline_to_part(rp, ring_b)}
                        );
                    }
                }

                tp.segments.push_back(
                    BtlToolSegment{
                        BtlMotionKind::retract, rp_polyline_to_part(rp, {p_bot_rs, p_safe_rs})
                    }
                );
                all_tps.push_back(std::move(tp));
                break;
            }

            case BtlProcessingKind::jack_rafter_cut: {
                const Plane pl = jack_rafter_cut_plane(part, proc);
                std::vector<Point> poly = stock_plane_polygon(part, pl);
                // Clip saw polygon against all other JackRafterCuts on this part so saw passes wrap the actual finished cut face!
                for (const auto& [other_idx, other_pl] : all_jack_planes) {
                    if (other_idx == proc_idx || poly.size() < 3) {
                        continue;
                    }
                    const Vector pn = other_pl.z_axis().normalized();
                    const Point po = other_pl.origin();
                    std::vector<Point> clipped;
                    for (size_t i = 0; i < poly.size(); i++) {
                        const Point& a = poly[i];
                        const Point& b = poly[(i + 1) % poly.size()];
                        const double da = (a - po).dot(pn);
                        const double db = (b - po).dot(pn);
                        if (da >= -1e-4) {
                            clipped.push_back(a);
                        }
                        if ((da < -1e-4 && db > 1e-4) || (da > 1e-4 && db < -1e-4)) {
                            clipped.push_back(a + (b - a) * (da / (da - db)));
                        }
                    }
                    poly = std::move(clipped);
                }
                if (poly.size() >= 3) {
                    BtlToolpath tp;
                    tp.single_member_number = part.single_member_number;
                    tp.part_name = part.designation;
                    tp.operation_name = proc.name;
                    tp.tool_kind = BtlToolKind::saw_blade;
                    tp.tool_diameter = 4.0;
                    tp.reference_plane_id = proc.reference_plane_id;
                    tp.five_axis =
                        proc.reference_plane_id >= 100 || (std::abs(proc.angle - 90.0) > 0.2 &&
                                                           std::abs(proc.inclination - 90.0) > 0.2);

                    const Point ctr = Point::centroid(poly);
                    const Vector out_n = -pl.z_axis().normalized();
                    std::vector<Point> closed_poly = poly;
                    closed_poly.push_back(poly.front());
                    const Point safe_in =
                        poly.front() + (poly.front() - ctr).normalized() * 10.0 + out_n * 8.0;
                    tp.segments.push_back(
                        BtlToolSegment{BtlMotionKind::lead_in, Polyline({safe_in, poly.front()})}
                    );
                    tp.segments.push_back(
                        BtlToolSegment{BtlMotionKind::cut, Polyline(closed_poly)}
                    );
                    // Saw-blade crosshatch pass through centroid to clearly distinguish plane saw cut from router pocket!
                    const Point mid0 = poly[0] + (poly[1] - poly[0]) * 0.5;
                    const Point& p_half = poly[poly.size() / 2];
                    const Point& p_next = poly[(poly.size() / 2 + 1) % poly.size()];
                    const Point mid2 = p_half + (p_next - p_half) * 0.5;
                    tp.segments.push_back(
                        BtlToolSegment{BtlMotionKind::cut, Polyline({mid0, mid2})}
                    );
                    tp.segments.push_back(
                        BtlToolSegment{BtlMotionKind::retract, Polyline({mid2, safe_in})}
                    );
                    all_tps.push_back(std::move(tp));
                }
                break;
            }

            case BtlProcessingKind::lap: {
                const BtlFrame rp = resolve_plane(part, proc.reference_plane_id);
                const double r = 0.5 * nom_diam;
                const double x0 =
                    proc.start_x + (proc.has_limits && !proc.limits.start ? -0.6 * r : +r);
                const double x1 = proc.start_x + proc.length +
                                  (proc.has_limits && !proc.limits.end ? +0.6 * r : -r);
                const double y0 =
                    proc.start_y + (proc.has_limits && !proc.limits.front ? -0.5 * r : +r);
                const double y1 = proc.start_y + proc.width +
                                  (proc.has_limits && !proc.limits.back ? +0.5 * r : -r);
                if (x1 > x0 && y1 > y0) {
                    BtlToolpath tp;
                    tp.single_member_number = part.single_member_number;
                    tp.part_name = part.designation;
                    tp.operation_name = proc.name;
                    tp.tool_kind = BtlToolKind::end_mill;
                    tp.tool_diameter = nom_diam;
                    tp.reference_plane_id = proc.reference_plane_id;

                    const int rows = std::clamp(
                        static_cast<int>(std::ceil((y1 - y0) / std::max(10.0, 1.4 * nom_diam))),
                        2,
                        5
                    );
                    const int n_z = proc.depth > 1.8 * nom_diam ? 2 : 1;
                    Point cursor_safe(x0, y0, z_safe);
                    for (int pz = 1; pz <= n_z; pz++) {
                        const double zp =
                            -proc.depth * (static_cast<double>(pz) / static_cast<double>(n_z));
                        std::vector<Point> zig;
                        for (int rw = 0; rw <= rows; rw++) {
                            const double y = y0 + (y1 - y0) * (static_cast<double>(rw) /
                                                               static_cast<double>(rows));
                            if (rw % 2 == 0) {
                                zig.emplace_back(x0, y, zp);
                                zig.emplace_back(x1, y, zp);
                            } else {
                                zig.emplace_back(x1, y, zp);
                                zig.emplace_back(x0, y, zp);
                            }
                        }
                        tp.segments.push_back(
                            BtlToolSegment{
                                BtlMotionKind::lead_in,
                                rp_polyline_to_part(rp, {cursor_safe, zig.front()})
                            }
                        );
                        tp.segments.push_back(
                            BtlToolSegment{BtlMotionKind::cut, rp_polyline_to_part(rp, zig)}
                        );
                        cursor_safe = zig.back();
                    }
                    const Point end_safe(cursor_safe[0], cursor_safe[1], z_safe);
                    tp.segments.push_back(
                        BtlToolSegment{
                            BtlMotionKind::retract, rp_polyline_to_part(rp, {cursor_safe, end_safe})
                        }
                    );
                    all_tps.push_back(std::move(tp));
                }
                break;
            }

            case BtlProcessingKind::slot:
            case BtlProcessingKind::saw_cut: {
                const BtlFrame rp = resolve_plane(part, proc.reference_plane_id);
                const bool is_slot = (proc.kind == BtlProcessingKind::slot);
                const double ang_rad = proc.angle * DEG_TO_RAD;
                const Vector dir_xy = is_slot ? Vector(std::cos(ang_rad), std::sin(ang_rad), 0.0)
                                              : Vector(std::cos(ang_rad), std::sin(ang_rad), 0.0);
                const Point base_xy(
                    proc.start_x,
                    is_slot ? (proc.start_y + 0.5 * proc.thickness) : proc.start_y,
                    0.0
                );
                const double s0 = -(is_slot && proc.has_limits && !proc.limits.start ? 10.0 : 0.0);
                const double s1 =
                    proc.length + (is_slot && proc.has_limits && !proc.limits.end ? 10.0 : 0.0);
                const Point xy0 = base_xy + dir_xy * s0;
                const Point xy1 = base_xy + dir_xy * s1;
                const double z_d = -std::max(1.0, proc.depth);
                BtlToolpath tp;
                tp.single_member_number = part.single_member_number;
                tp.part_name = part.designation;
                tp.operation_name = proc.name;
                tp.tool_kind = BtlToolKind::saw_blade;
                tp.tool_diameter = is_slot ? proc.thickness : 4.0;
                tp.reference_plane_id = proc.reference_plane_id;

                const Point p_in_safe(xy0[0], xy0[1], z_safe);
                const Point p_a1(xy0[0], xy0[1], 0.5 * z_d);
                const Point p_b1(xy1[0], xy1[1], 0.5 * z_d);
                const Point p_b2(xy1[0], xy1[1], z_d);
                const Point p_a2(xy0[0], xy0[1], z_d);
                const Point p_out_safe(xy0[0], xy0[1], z_safe);
                tp.segments.push_back(
                    BtlToolSegment{
                        BtlMotionKind::lead_in, rp_polyline_to_part(rp, {p_in_safe, p_a1})
                    }
                );
                tp.segments.push_back(
                    BtlToolSegment{
                        BtlMotionKind::cut, rp_polyline_to_part(rp, {p_a1, p_b1, p_b2, p_a2})
                    }
                );
                tp.segments.push_back(
                    BtlToolSegment{
                        BtlMotionKind::retract, rp_polyline_to_part(rp, {p_a2, p_out_safe})
                    }
                );
                all_tps.push_back(std::move(tp));
                break;
            }

            default:
                break;
            }
        }
    }

    return all_tps;
}

void WoodBtl::add_toolpaths_to_session(WoodSession& target, bool include_rapids) const {
    if (_toolpaths.empty()) {
        return;
    }
    const std::shared_ptr<TreeNode> tp_group = target.group_named("toolpaths");

    // Compute un-exploded reference AABB centers so any subsequent `element->place(translation)` or scene xform in `target` is tracked 100%!
    const WoodSession unexploded = machined_session(false, false);

    auto trimmed_bounds_center = [](const Element& el) -> Point {
        double min_x = 1e30, min_y = 1e30, min_z = 1e30;
        double max_x = -1e30, max_y = -1e30, max_z = -1e30;
        bool any = false;
        auto acc = [&](const Mesh& m) {
            for (const auto& kv : m.vertex) {
                const Point p = kv.second.position();
                min_x = std::min(min_x, p[0]);
                min_y = std::min(min_y, p[1]);
                min_z = std::min(min_z, p[2]);
                max_x = std::max(max_x, p[0]);
                max_y = std::max(max_y, p[1]);
                max_z = std::max(max_z, p[2]);
                any = true;
            }
        };
        const BRep& br = el.geometry_brep();
        if (br.face_count() > 0) {
            try {
                for (const Mesh& fm : br.face_meshes()) {
                    acc(fm);
                }
            } catch (const std::exception&) {
            }
        }
        if (!any) {
            acc(el.model_geometry_mesh());
        }
        return any ? Point(0.5 * (min_x + max_x), 0.5 * (min_y + max_y), 0.5 * (min_z + max_z))
                   : Point(0.0, 0.0, 0.0);
    };

    std::unordered_map<std::string, Xform> part_to_current_world;
    for (const BtlPart& part : _parts) {
        if (part.transformations.empty()) {
            continue;
        }
        const Xform base_p2w = from_frame_xform(part.transformations.front().position);
        Xform delta = Xform::identity();
        const auto cur_el = target.get_element_by_name<Element>(part.designation);
        const auto ref_el = unexploded.get_element_by_name<Element>(part.designation);
        if (cur_el && ref_el) {
            const Xform cur_node_xf = target.world_xform(cur_el->guid());
            const Point c_ref = trimmed_bounds_center(*ref_el);
            const Point c_cur = trimmed_bounds_center(*cur_el).transformed(cur_node_xf);
            delta =
                Xform::translation(c_cur[0] - c_ref[0], c_cur[1] - c_ref[1], c_cur[2] - c_ref[2]);
        }
        part_to_current_world[part.designation] = delta * base_p2w;
    }

    // Distinct linear-RGB toolpath palette matching wood's technical diagram style:
    // - End-mill cut: crimson (#CE1042)
    // - Saw blade cut: cobalt blue (#1A5FB4)
    // - Drill plunge & bore ring: forest green (#007C55)
    // - Lead-in / retract / 5-axis rulings: warm amber (#C87008), dashed
    const Color col_mill(0.62f, 0.015f, 0.055f);
    const Color col_saw(0.025f, 0.13f, 0.48f);
    const Color col_drill(0.0f, 0.22f, 0.10f);
    const Color col_link(0.58f, 0.22f, 0.01f);
    const Color col_axis5(0.38f, 0.12f, 0.55f);

    size_t tp_idx = 0;
    for (const BtlToolpath& tp : _toolpaths) {
        const auto xf_it = part_to_current_world.find(tp.part_name);
        if (xf_it == part_to_current_world.end()) {
            continue;
        }
        const Xform& xf = xf_it->second;
        const Color cut_col = tp.tool_kind == BtlToolKind::saw_blade
                                  ? col_saw
                                  : (tp.tool_kind == BtlToolKind::drill_bit ? col_drill : col_mill);

        for (const BtlToolSegment& seg : tp.segments) {
            if (!include_rapids && seg.motion != BtlMotionKind::cut) {
                continue;
            }
            if (seg.polyline_part.point_count() < 2) {
                continue;
            }
            auto pl = std::make_shared<Polyline>(seg.polyline_part.transformed(xf));
            pl->name = fmt::format("tp_{}_{}_{}", tp.part_name, tp.operation_name, tp_idx++);
            if (seg.motion == BtlMotionKind::cut) {
                pl->linecolor = cut_col;
                pl->width = 2.6;
                pl->arrowhead = Arrowhead::END;
            } else if (seg.motion == BtlMotionKind::tool_axis) {
                pl->linecolor = col_axis5;
                pl->width = 1.6;
                pl->dash = {3.0, 2.5};
            } else {
                pl->linecolor = col_link;
                pl->width = 1.6;
                pl->dash = {4.0, 3.0};
            }
            target.add_polyline(pl, tp_group);
        }
    }
}

// ═══════════════════════════════════════════════════════════════════════════
// Exact-BRep CSG Evaluator (WoodBtl::machined_session & checks)
// ═══════════════════════════════════════════════════════════════════════════

namespace {

/// Verifies a BRep is a closed solid of the expected volume whose EVERY face tessellates to >= 1 triangle (zero gaps or missing faces!).
bool is_renderable_solid_brep(const BRep& brep, double expected_vol, double rel_tol = 3.5e-2) {
    if (brep.face_count() == 0 || !brep.is_solid()) {
        return false;
    }
    const double vol = std::abs(brep.volume());
    if (!std::isfinite(vol) ||
        std::abs(vol - expected_vol) > std::max(80.0, rel_tol * std::max(1.0, expected_vol))) {
        return false;
    }
    try {
        const std::vector<Mesh> fms = brep.face_meshes();
        if (static_cast<int>(fms.size()) != brep.face_count()) {
            return false;
        }
        for (const Mesh& fm : fms) {
            if (fm.number_of_faces() == 0) {
                return false;
            }
        }
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

/// Builds a 2-span positive-weight rational quadratic NURBS arc on `[0, 1]` from two consecutive co-circular `<Arc>` halves.
NurbsCurve make_two_span_arc(
    const Point& p0, const Point& m1, const Point& p_mid, const Point& m2, const Point& p1
) {
    const NurbsCurve c1 = Primitives::arc(p0, m1, p_mid);
    const NurbsCurve c2 = Primitives::arc(p_mid, m2, p1);
    if (!c1.is_rational() || !c2.is_rational() || c1.cv_count() != 3 || c2.cv_count() != 3) {
        return Primitives::create_interpolated({p0, m1, p_mid, m2, p1});
    }
    NurbsCurve out(3, true, 3, 5);
    out.m_nurbsknot = {0.0, 0.0, 0.5, 0.5, 1.0, 1.0};
    const auto cv0 = c1.get_cv_4d(0);
    const auto cv1 = c1.get_cv_4d(1);
    const auto cv2 = c1.get_cv_4d(2);
    const auto cv3 = c2.get_cv_4d(1);
    const auto cv4 = c2.get_cv_4d(2);
    out.set_cv_4d(0, std::get<0>(cv0), std::get<1>(cv0), std::get<2>(cv0), std::get<3>(cv0));
    out.set_cv_4d(1, std::get<0>(cv1), std::get<1>(cv1), std::get<2>(cv1), std::get<3>(cv1));
    out.set_cv_4d(2, std::get<0>(cv2), std::get<1>(cv2), std::get<2>(cv2), std::get<3>(cv2));
    out.set_cv_4d(3, std::get<0>(cv3), std::get<1>(cv3), std::get<2>(cv3), std::get<3>(cv3));
    out.set_cv_4d(4, std::get<0>(cv4), std::get<1>(cv4), std::get<2>(cv4), std::get<3>(cv4));
    return out;
}

struct AnalyticFlatPatch {
    int surface = -1;
    Point origin;
    Vector eu;
    Vector ev;
    std::pair<double, double> du;
    std::pair<double, double> dv;
};

NurbsCurve analytic_uv_line(double u0, double v0, double u1, double v1) {
    return NurbsCurve::create(false, 1, {Point(u0, v0, 0.0), Point(u1, v1, 0.0)});
}

/// Maps any 3D NURBS curve (line, rational quadratic arc, or circle/ellipse) onto a bilinear planar patch keeping exact 4D weights.
NurbsCurve curve_on_flat_patch(const NurbsCurve& curve, const AnalyticFlatPatch& patch) {
    NurbsCurve uv(3, curve.is_rational(), curve.order(), curve.cv_count());
    for (int i = 0; i < curve.nurbsknot_count(); i++) {
        uv.set_nurbsknot(i, curve.nurbsknot(i));
    }
    const double eu2 = patch.eu.dot(patch.eu);
    const double ev2 = patch.ev.dot(patch.ev);
    for (int i = 0; i < curve.cv_count(); i++) {
        if (curve.is_rational()) {
            const auto cv = curve.get_cv_4d(i);
            const double w = std::get<3>(cv);
            const Vector p =
                Point(std::get<0>(cv) / w, std::get<1>(cv) / w, std::get<2>(cv) / w) - patch.origin;
            const double u =
                patch.du.first + (p.dot(patch.eu) / eu2) * (patch.du.second - patch.du.first);
            const double v =
                patch.dv.first + (p.dot(patch.ev) / ev2) * (patch.dv.second - patch.dv.first);
            uv.set_cv_4d(i, u * w, v * w, 0.0, w);
        } else {
            const Vector p = curve.get_cv(i) - patch.origin;
            const double u =
                patch.du.first + (p.dot(patch.eu) / eu2) * (patch.du.second - patch.du.first);
            const double v =
                patch.dv.first + (p.dot(patch.ev) / ev2) * (patch.dv.second - patch.dv.first);
            uv.set_cv(i, Point(u, v, 0.0));
        }
    }
    return uv;
}

double signed_uv_curve_area(const NurbsCurve& uv) {
    const auto dom = uv.domain();
    constexpr int N = 48;
    double area = 0.0;
    Point prev = uv.point_at(dom.first);
    for (int i = 1; i <= N; i++) {
        const Point cur =
            uv.point_at(dom.first + (dom.second - dom.first) * (static_cast<double>(i) / N));
        area += prev[0] * cur[1] - cur[0] * prev[1];
        prev = cur;
    }
    return area;
}

NurbsCurve bore_hole_loop(
    const Point& centre,
    const Vector& e,
    const Vector& f,
    const Vector& d,
    const Vector& normal,
    double radius
) {
    const Vector a = (e - d * (e.dot(normal) / d.dot(normal))) * radius;
    const Vector b = (f - d * (f.dot(normal) / d.dot(normal))) * radius;
    Xform map;
    map.m = {
        a[0],
        a[1],
        a[2],
        0.0,
        b[0],
        b[1],
        b[2],
        0.0,
        d[0],
        d[1],
        d[2],
        0.0,
        centre[0],
        centre[1],
        centre[2],
        1.0,
    };
    return Primitives::circle(0.0, 0.0, 0.0, 1.0).transformed(map);
}

NurbsCurve bore_loop_on_cylinder(
    const NurbsCurve& unit_circle,
    const NurbsCurve& loop_3d,
    const Point& origin,
    const Vector& d,
    double height,
    const std::pair<double, double>& dv
) {
    const int spans = (unit_circle.cv_count() - 1) / 2;
    std::vector<double> heights(unit_circle.cv_count());
    std::vector<double> weights(unit_circle.cv_count());
    for (int i = 0; i < unit_circle.cv_count(); i++) {
        const auto ucv = unit_circle.get_cv_4d(i);
        const auto lcv = loop_3d.get_cv_4d(i);
        weights[i] = std::get<3>(ucv);
        const Point p(
            std::get<0>(lcv) / weights[i],
            std::get<1>(lcv) / weights[i],
            std::get<2>(lcv) / weights[i]
        );
        heights[i] = dv.first + ((p - origin).dot(d) / height) * (dv.second - dv.first);
    }
    NurbsCurve uv(3, true, 4, 3 * spans + 1);
    for (int i = 0; i < uv.nurbsknot_count(); i++) {
        uv.set_nurbsknot(i, unit_circle.nurbsknot(0) + static_cast<double>(i / 3));
    }
    for (int j = 0; j < spans; j++) {
        const double w0 = weights[2 * j];
        const double w1 = weights[2 * j + 1];
        const double w2 = weights[2 * j + 2];
        const double n0 = w0 * heights[2 * j];
        const double n1 = w1 * heights[2 * j + 1];
        const double n2 = w2 * heights[2 * j + 2];
        const double k = unit_circle.nurbsknot(0) + j;
        const std::array<double, 4> w = {w0, (w0 + 2.0 * w1) / 3.0, (2.0 * w1 + w2) / 3.0, w2};
        const std::array<double, 4> u = {
            k * w[0], k * w[1] + w0 / 3.0, k * w[2] + 2.0 * w1 / 3.0, k * w[3] + w2
        };
        const std::array<double, 4> v = {n0, (n0 + 2.0 * n1) / 3.0, (2.0 * n1 + n2) / 3.0, n2};
        for (int c = 0; c < 4; c++) {
            uv.set_cv_4d(3 * j + c, u[c], v[c], 0.0, w[c]);
        }
    }
    return uv;
}

/// Builds a closed exact NURBS BRep directly from an outer (top, bot) contour pair, inner through-hole contour pairs, and clear through-drills.
/// Zero boolean operations: every dogbone ear is a single smooth degree-(2,1) rational cylindrical NURBS face!
std::optional<BRep> build_contour_slab_brep(
    const BtlFrame& rp,
    const Xform& p2w,
    const BtlSimpleContour& outer_top,
    const BtlSimpleContour& outer_bot,
    const std::vector<std::pair<BtlSimpleContour, BtlSimpleContour>>& holes,
    const std::vector<Drill>& through_drills_part
) {
    if (outer_top.segments.size() < 3 || outer_top.segments.size() != outer_bot.segments.size()) {
        return std::nullopt;
    }
    const Xform rp2w = p2w * from_frame_xform(rp);
    const double z_top_rp = outer_top.start_point[2];
    const double z_bot_rp = outer_bot.start_point[2];
    if (z_top_rp <= z_bot_rp + 1e-4) {
        return std::nullopt;
    }

    BRep brep;
    std::vector<Point> verts;
    auto add_vert = [&](const Point& pt) -> int {
        for (size_t i = 0; i < verts.size(); i++) {
            if (verts[i].distance(pt) <= 1e-5) {
                return static_cast<int>(i);
            }
        }
        verts.push_back(pt);
        return brep.add_vertex(pt);
    };

    std::vector<Point> all_cap_pts_w;
    std::vector<BRepRef> shell_faces;

    struct BuiltContourLoop {
        std::vector<int> e_top;
        std::vector<NurbsCurve> c_top;
        std::vector<int> e_bot;
        std::vector<NurbsCurve> c_bot;
    };

    auto build_loop_walls = [&](const BtlSimpleContour& lt,
                                const BtlSimpleContour& lb,
                                bool is_hole,
                                BuiltContourLoop& out_loop) -> bool {
        const size_t m = lt.segments.size();
        if (m < 3 || lb.segments.size() != m) {
            return false;
        }
        std::vector<Point> st_pts(m);
        std::vector<Point> sb_pts(m);
        Point ct = lt.start_point;
        Point cb = lb.start_point;
        for (size_t i = 0; i < m; i++) {
            if (std::abs(ct[2] - z_top_rp) > 1e-2 || std::abs(cb[2] - z_bot_rp) > 1e-2) {
                return false;
            }
            st_pts[i] = ct;
            sb_pts[i] = cb;
            ct = lt.segments[i].end_point;
            cb = lb.segments[i].end_point;
        }

        struct SpanItem {
            Point t0, t1, b0, b1;
            NurbsCurve curve_t;
            NurbsCurve curve_b;
        };
        std::vector<SpanItem> spans;
        for (size_t i = 0; i < m; i++) {
            const BtlContourSegment& s_t = lt.segments[i];
            const BtlContourSegment& s_b = lb.segments[i];
            if (s_t.is_arc != s_b.is_arc) {
                return false;
            }
            // Merge consecutive co-circular relief arc halves into ONE smooth 2-span rational NURBS face!
            if (i + 1 < m && s_t.is_arc && lt.segments[i + 1].is_arc && s_t.is_relief_arc &&
                lt.segments[i + 1].is_relief_arc &&
                s_t.arc_center.distance(lt.segments[i + 1].arc_center) < 1e-3) {
                const Point t0 = st_pts[i].transformed(rp2w);
                const Point tm1 = s_t.point_on_arc.transformed(rp2w);
                const Point tmid = s_t.end_point.transformed(rp2w);
                const Point tm2 = lt.segments[i + 1].point_on_arc.transformed(rp2w);
                const Point t1 = lt.segments[i + 1].end_point.transformed(rp2w);

                const Point b0 = sb_pts[i].transformed(rp2w);
                const Point bm1 = s_b.point_on_arc.transformed(rp2w);
                const Point bmid = s_b.end_point.transformed(rp2w);
                const Point bm2 = lb.segments[i + 1].point_on_arc.transformed(rp2w);
                const Point b1 = lb.segments[i + 1].end_point.transformed(rp2w);

                NurbsCurve ct_arc = make_two_span_arc(t0, tm1, tmid, tm2, t1);
                NurbsCurve cb_arc = make_two_span_arc(b0, bm1, bmid, bm2, b1);
                ct_arc.set_domain(0.0, 1.0);
                cb_arc.set_domain(0.0, 1.0);
                spans.push_back(SpanItem{t0, t1, b0, b1, std::move(ct_arc), std::move(cb_arc)});
                all_cap_pts_w.insert(
                    all_cap_pts_w.end(), {t0, tm1, tmid, tm2, t1, b0, bm1, bmid, bm2, b1}
                );
                i++;
                continue;
            }
            const Point t0 = st_pts[i].transformed(rp2w);
            const Point t1 = s_t.end_point.transformed(rp2w);
            const Point b0 = sb_pts[i].transformed(rp2w);
            const Point b1 = s_b.end_point.transformed(rp2w);
            NurbsCurve c_t = s_t.is_arc
                                 ? Primitives::arc(t0, s_t.point_on_arc.transformed(rp2w), t1)
                                 : NurbsCurve::create(false, 1, {t0, t1});
            NurbsCurve c_b = s_b.is_arc
                                 ? Primitives::arc(b0, s_b.point_on_arc.transformed(rp2w), b1)
                                 : NurbsCurve::create(false, 1, {b0, b1});
            c_t.set_domain(0.0, 1.0);
            c_b.set_domain(0.0, 1.0);
            spans.push_back(SpanItem{t0, t1, b0, b1, std::move(c_t), std::move(c_b)});
            all_cap_pts_w.insert(all_cap_pts_w.end(), {t0, t1, b0, b1});
            if (s_t.is_arc) {
                all_cap_pts_w.push_back(s_t.point_on_arc.transformed(rp2w));
                all_cap_pts_w.push_back(s_b.point_on_arc.transformed(rp2w));
            }
        }

        const size_t k_cnt = spans.size();
        if (k_cnt < 2) {
            return false;
        }
        std::vector<int> vt(k_cnt);
        std::vector<int> vb(k_cnt);
        std::vector<int> ev(k_cnt);
        for (size_t k = 0; k < k_cnt; k++) {
            vt[k] = add_vert(spans[k].t0);
            vb[k] = add_vert(spans[k].b0);
            const NurbsCurve vline = NurbsCurve::create(false, 1, {verts[vb[k]], verts[vt[k]]});
            ev[k] = brep.add_edge(brep.add_curve_3d(vline), vb[k], vt[k]);
        }

        out_loop.e_top.resize(k_cnt);
        out_loop.c_top.resize(k_cnt);
        out_loop.e_bot.resize(k_cnt);
        out_loop.c_bot.resize(k_cnt);

        for (size_t k = 0; k < k_cnt; k++) {
            const size_t kn = (k + 1) % k_cnt;
            out_loop.c_top[k] = spans[k].curve_t;
            out_loop.c_bot[k] = spans[k].curve_b;
            out_loop.e_top[k] = brep.add_edge(brep.add_curve_3d(out_loop.c_top[k]), vt[k], vt[kn]);
            out_loop.e_bot[k] = brep.add_edge(brep.add_curve_3d(out_loop.c_bot[k]), vb[k], vb[kn]);

            const NurbsSurface wall_srf =
                Primitives::create_ruled(out_loop.c_bot[k], out_loop.c_top[k]);
            if (!wall_srf.is_valid()) {
                return false;
            }
            const int srf_idx = brep.add_surface(wall_srf);
            const auto du = wall_srf.domain(0);
            const auto dv = wall_srf.domain(1);

            brep.add_pcurve(
                out_loop.e_bot[k],
                srf_idx,
                brep.add_curve_2d(analytic_uv_line(du.first, dv.first, du.second, dv.first))
            );
            brep.add_pcurve(
                ev[kn],
                srf_idx,
                brep.add_curve_2d(analytic_uv_line(du.second, dv.first, du.second, dv.second))
            );
            brep.add_pcurve(
                out_loop.e_top[k],
                srf_idx,
                brep.add_curve_2d(analytic_uv_line(du.first, dv.second, du.second, dv.second))
            );
            brep.add_pcurve(
                ev[k],
                srf_idx,
                brep.add_curve_2d(analytic_uv_line(du.first, dv.first, du.first, dv.second))
            );

            const int w_idx = brep.add_wire({
                {out_loop.e_bot[k], BRepOrientation::Forward},
                {ev[kn], BRepOrientation::Forward},
                {out_loop.e_top[k], BRepOrientation::Reversed},
                {ev[k], BRepOrientation::Reversed},
            });
            const int f_idx = brep.add_face(srf_idx, {{w_idx, BRepOrientation::Forward}});
            shell_faces.push_back(
                {f_idx, is_hole ? BRepOrientation::Reversed : BRepOrientation::Forward}
            );
        }
        return true;
    };

    BuiltContourLoop built_outer;
    if (!build_loop_walls(outer_top, outer_bot, false, built_outer)) {
        return std::nullopt;
    }
    std::vector<BuiltContourLoop> built_holes(holes.size());
    for (size_t hi = 0; hi < holes.size(); hi++) {
        if (!build_loop_walls(holes[hi].first, holes[hi].second, true, built_holes[hi])) {
            return std::nullopt;
        }
    }

    // Build through-slab cylindrical bores entering/exiting the top and bottom cap planes!
    const Point top_plane_o = Point(0.0, 0.0, z_top_rp).transformed(rp2w);
    const Point bot_plane_o = Point(0.0, 0.0, z_bot_rp).transformed(rp2w);
    const Vector x_cap_w = rp.x_axis.transformed(p2w).normalized();
    const Vector y_top_w = rp.y_axis.transformed(p2w).normalized();
    const Vector n_top_w = x_cap_w.cross(y_top_w).normalized();
    const Vector y_bot_w = -y_top_w;
    const Vector n_bot_w = -n_top_w;

    struct SlabBore {
        NurbsCurve loop_bot;
        int edge_bot = -1;
        NurbsCurve loop_top;
        int edge_top = -1;
    };

    std::vector<SlabBore> slab_bores;
    const NurbsCurve unit_circle = Primitives::circle(0.0, 0.0, 0.0, 1.0);

    for (const Drill& dr_part : through_drills_part) {
        const Line ax_w = dr_part.axis.transformed(p2w);
        const Vector dw = ax_w.to_vector().normalized();
        const double cos_n = dw.dot(n_top_w);
        if (std::abs(cos_n) < 0.22) {
            return std::nullopt; // Non-through or edge-entering drill: let Layer 2 handle it.
        }
        const Vector dir = cos_n > 0.0 ? dw : -dw; // Runs from bot_cap toward top_cap.
        const double t_bot = (bot_plane_o - ax_w.start()).dot(n_top_w) / (dw.dot(n_top_w));
        const double t_top = (top_plane_o - ax_w.start()).dot(n_top_w) / (dw.dot(n_top_w));
        const double t_min = std::min(t_bot, t_top);
        const double t_max = std::max(t_bot, t_top);
        if (t_min < -1e-2 || t_max > ax_w.length() + 1e-2) {
            return std::nullopt; // Blind drill stopping mid-slab: let Layer 2 handle it.
        }
        const Point c_bot = ax_w.start() + dw * t_bot;
        const Point c_top = ax_w.start() + dw * t_top;
        const Vector e =
            dir.cross(std::abs(dir[2]) < 0.9 ? Vector(0.0, 0.0, 1.0) : Vector(1.0, 0.0, 0.0))
                .normalized();
        const Vector f = dir.cross(e).normalized();

        SlabBore sb;
        sb.loop_bot = bore_hole_loop(c_bot, e, f, dir, n_bot_w, dr_part.radius);
        sb.loop_top = bore_hole_loop(c_top, e, f, dir, n_top_w, dr_part.radius);
        const int v_bot = add_vert(sb.loop_bot.point_at(sb.loop_bot.domain().first));
        const int v_top = add_vert(sb.loop_top.point_at(sb.loop_top.domain().first));
        sb.edge_bot = brep.add_edge(brep.add_curve_3d(sb.loop_bot), v_bot, v_bot);
        sb.edge_top = brep.add_edge(brep.add_curve_3d(sb.loop_top), v_top, v_top);

        double low = 1e30, high = -1e30;
        for (const NurbsCurve* lc : {&sb.loop_bot, &sb.loop_top}) {
            const auto dom = lc->domain();
            for (int s = 0; s <= 32; s++) {
                const Point p = lc->point_at(dom.first + (dom.second - dom.first) * (s / 32.0));
                all_cap_pts_w.push_back(p);
                const double h = (p - c_bot).dot(dir);
                low = std::min(low, h);
                high = std::max(high, h);
            }
        }
        const double pad = dr_part.radius * 0.1 + 0.5;
        const Point cyl_o = c_bot + dir * (low - pad);
        const double cyl_h = (high - low) + 2.0 * pad;
        Xform cyl_xf;
        cyl_xf.m = {
            e[0],
            e[1],
            e[2],
            0.0,
            f[0],
            f[1],
            f[2],
            0.0,
            dir[0],
            dir[1],
            dir[2],
            0.0,
            cyl_o[0],
            cyl_o[1],
            cyl_o[2],
            1.0,
        };
        const NurbsSurface cyl_srf =
            Primitives::cylinder_surface(0.0, 0.0, 0.0, dr_part.radius, cyl_h).transformed(cyl_xf);
        const int cyl_si = brep.add_surface(cyl_srf);
        const auto du = cyl_srf.domain(0);
        const auto dv = cyl_srf.domain(1);

        const NurbsCurve uv_bot =
            bore_loop_on_cylinder(unit_circle, sb.loop_bot, cyl_o, dir, cyl_h, dv);
        const NurbsCurve uv_top =
            bore_loop_on_cylinder(unit_circle, sb.loop_top, cyl_o, dir, cyl_h, dv);
        const double vb_param = uv_bot.point_at(uv_bot.domain().first)[1];
        const double vt_param = uv_top.point_at(uv_top.domain().first)[1];
        brep.add_pcurve(sb.edge_bot, cyl_si, brep.add_curve_2d(uv_bot));
        brep.add_pcurve(sb.edge_top, cyl_si, brep.add_curve_2d(uv_top));

        const NurbsCurve seam_3d = NurbsCurve::create(false, 1, {verts[v_bot], verts[v_top]});
        const int seam_e = brep.add_edge(brep.add_curve_3d(seam_3d), v_bot, v_top);
        brep.add_pcurve(
            seam_e,
            cyl_si,
            brep.add_curve_2d(analytic_uv_line(du.second, vb_param, du.second, vt_param)),
            brep.add_curve_2d(analytic_uv_line(du.first, vb_param, du.first, vt_param))
        );
        const int bore_w = brep.add_wire({
            {sb.edge_bot, BRepOrientation::Forward},
            {seam_e, BRepOrientation::Forward},
            {sb.edge_top, BRepOrientation::Reversed},
            {seam_e, BRepOrientation::Reversed},
        });
        const int bore_f = brep.add_face(cyl_si, {{bore_w, BRepOrientation::Forward}});
        shell_faces.push_back({bore_f, BRepOrientation::Reversed});
        slab_bores.push_back(std::move(sb));
    }

    auto make_cap_patch = [&](const Point& origin, const Vector& ux, const Vector& uy) {
        double umin = 1e30, umax = -1e30, vmin = 1e30, vmax = -1e30;
        for (const Point& pt : all_cap_pts_w) {
            const Vector d = pt - origin;
            umin = std::min(umin, d.dot(ux));
            umax = std::max(umax, d.dot(ux));
            vmin = std::min(vmin, d.dot(uy));
            vmax = std::max(vmax, d.dot(uy));
        }
        const double pad = std::max(5.0, std::max(umax - umin, vmax - vmin) * 0.03);
        const Point p00 = origin + ux * (umin - pad) + uy * (vmin - pad);
        const NurbsCurve base_e =
            NurbsCurve::create(false, 1, {p00, origin + ux * (umax + pad) + uy * (vmin - pad)});
        const NurbsSurface srf =
            Primitives::create_extrusion(base_e, uy * (vmax - vmin + 2.0 * pad));
        AnalyticFlatPatch fp;
        fp.surface = brep.add_surface(srf);
        fp.du = srf.domain(0);
        fp.dv = srf.domain(1);
        fp.origin = srf.point_at(fp.du.first, fp.dv.first);
        fp.eu = srf.point_at(fp.du.second, fp.dv.first) - fp.origin;
        fp.ev = srf.point_at(fp.du.first, fp.dv.second) - fp.origin;
        return fp;
    };

    // Top cap face (+Z_rp outward): outer wire Forward (CCW), hole wires Reversed (CW), drill wires CW.
    {
        const AnalyticFlatPatch top_patch = make_cap_patch(top_plane_o, x_cap_w, y_top_w);
        std::vector<BRepRef> top_wires;
        std::vector<BRepRef> outer_w_edges;
        for (size_t k = 0; k < built_outer.e_top.size(); k++) {
            brep.add_pcurve(
                built_outer.e_top[k],
                top_patch.surface,
                brep.add_curve_2d(curve_on_flat_patch(built_outer.c_top[k], top_patch))
            );
            outer_w_edges.push_back({built_outer.e_top[k], BRepOrientation::Forward});
        }
        top_wires.push_back({brep.add_wire(outer_w_edges), BRepOrientation::Forward});

        for (const BuiltContourLoop& hl : built_holes) {
            std::vector<BRepRef> hw_edges;
            for (size_t k = hl.e_top.size(); k-- > 0;) {
                brep.add_pcurve(
                    hl.e_top[k],
                    top_patch.surface,
                    brep.add_curve_2d(curve_on_flat_patch(hl.c_top[k], top_patch))
                );
                hw_edges.push_back({hl.e_top[k], BRepOrientation::Reversed});
            }
            top_wires.push_back({brep.add_wire(hw_edges), BRepOrientation::Forward});
        }

        for (const SlabBore& sb : slab_bores) {
            const NurbsCurve uv = curve_on_flat_patch(sb.loop_top, top_patch);
            brep.add_pcurve(sb.edge_top, top_patch.surface, brep.add_curve_2d(uv));
            const BRepOrientation ori = signed_uv_curve_area(uv) > 0.0 ? BRepOrientation::Reversed
                                                                       : BRepOrientation::Forward;
            top_wires.push_back({brep.add_wire({{sb.edge_top, ori}}), BRepOrientation::Forward});
        }

        shell_faces.push_back(
            {brep.add_face(top_patch.surface, top_wires), BRepOrientation::Forward}
        );
    }

    // Bottom cap face (-Z_rp outward): outer wire Reversed (CCW in (x, -y)), hole wires Forward (CW in (x, -y)).
    {
        const AnalyticFlatPatch bot_patch = make_cap_patch(bot_plane_o, x_cap_w, y_bot_w);
        std::vector<BRepRef> bot_wires;
        std::vector<BRepRef> outer_w_edges;
        for (size_t k = built_outer.e_bot.size(); k-- > 0;) {
            brep.add_pcurve(
                built_outer.e_bot[k],
                bot_patch.surface,
                brep.add_curve_2d(curve_on_flat_patch(built_outer.c_bot[k], bot_patch))
            );
            outer_w_edges.push_back({built_outer.e_bot[k], BRepOrientation::Reversed});
        }
        bot_wires.push_back({brep.add_wire(outer_w_edges), BRepOrientation::Forward});

        for (const BuiltContourLoop& hl : built_holes) {
            std::vector<BRepRef> hw_edges;
            for (size_t k = 0; k < hl.e_bot.size(); k++) {
                brep.add_pcurve(
                    hl.e_bot[k],
                    bot_patch.surface,
                    brep.add_curve_2d(curve_on_flat_patch(hl.c_bot[k], bot_patch))
                );
                hw_edges.push_back({hl.e_bot[k], BRepOrientation::Forward});
            }
            bot_wires.push_back({brep.add_wire(hw_edges), BRepOrientation::Forward});
        }

        for (const SlabBore& sb : slab_bores) {
            const NurbsCurve uv = curve_on_flat_patch(sb.loop_bot, bot_patch);
            brep.add_pcurve(sb.edge_bot, bot_patch.surface, brep.add_curve_2d(uv));
            const BRepOrientation ori = signed_uv_curve_area(uv) > 0.0 ? BRepOrientation::Reversed
                                                                       : BRepOrientation::Forward;
            bot_wires.push_back({brep.add_wire({{sb.edge_bot, ori}}), BRepOrientation::Forward});
        }

        shell_faces.push_back(
            {brep.add_face(bot_patch.surface, bot_wires), BRepOrientation::Forward}
        );
    }

    brep.add_solid({{brep.add_shell(shell_faces), BRepOrientation::Forward}});
    return brep;
}

BtlSimpleContour shift_contour_z(const BtlSimpleContour& sc, double dz) {
    BtlSimpleContour out = sc;
    out.start_point[2] += dz;
    for (Point& p : out.sharp_ring) {
        p[2] += dz;
    }
    for (BtlContourSegment& s : out.segments) {
        s.end_point[2] += dz;
        s.point_on_arc[2] += dz;
        s.arc_center[2] += dz;
    }
    return out;
}

bool point_in_poly_xy_margin(const std::vector<Point>& poly, const Point& p, double min_clear) {
    const size_t n = poly.size();
    if (n < 3) {
        return false;
    }
    bool inside = false;
    for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const Point& a = poly[j];
        const Point& b = poly[i];
        if (((b[1] > p[1]) != (a[1] > p[1])) &&
            (p[0] < (a[0] - b[0]) * (p[1] - b[1]) / (a[1] - b[1]) + b[0])) {
            inside = !inside;
        }
        const double d = segment_distance(
            Point(p[0], p[1], 0.0),
            Point(p[0], p[1], 0.0),
            Point(a[0], a[1], 0.0),
            Point(b[0], b[1], 0.0)
        );
        if (d < min_clear) {
            return false;
        }
    }
    return inside;
}

/// Layer 1: Attempts zero-boolean direct analytic NURBS BRep construction for plates and profile slabs with dogboned contours and drills.
std::optional<BRep> try_build_direct_slab_brep(
    const BtlPart& part,
    const Xform& p2w,
    const std::vector<Drill>& interior_drills_part,
    double expected_vol
) {
    if (part.is_round || part.fabricability == Fabricability::manual_chisel ||
        part.outlines.size() > 1) {
        return std::nullopt;
    }
    int slab_plane_id = 3;
    BtlSimpleContour outer_top;
    BtlSimpleContour outer_bot;
    std::vector<std::pair<BtlSimpleContour, BtlSimpleContour>> holes;

    auto thickness_for_plane = [&](int pid) {
        if (pid == 3 || pid == 1) {
            return part.height;
        }
        if (pid == 5 || pid == 6) {
            return part.length;
        }
        return part.width;
    };

    if (!part.outlines.empty()) {
        const BtlOutline& outl = part.outlines[0];
        if (!outl.process || outl.reference_plane_id < 1 || outl.reference_plane_id > 6) {
            return std::nullopt;
        }
        slab_plane_id = outl.reference_plane_id;
        const double thk = thickness_for_plane(slab_plane_id);
        outer_top = outl.body.principal;
        outer_bot = outl.body.is_dual ? outl.body.associated : shift_contour_z(outer_top, -thk);
        if (std::abs(outer_top.start_point[2]) > 1e-2 ||
            std::abs(outer_bot.start_point[2] + thk) > 1e-2) {
            return std::nullopt;
        }
        for (const BtlContourBody& ap : outl.apertures) {
            const BtlSimpleContour ht = ap.principal;
            const BtlSimpleContour hb = ap.is_dual ? ap.associated : shift_contour_z(ht, -thk);
            holes.emplace_back(ht, hb);
        }
    } else {
        slab_plane_id = 3;
        const std::vector<Point> rect = {
            Point(0.0, 0.0, 0.0),
            Point(part.length, 0.0, 0.0),
            Point(part.length, part.width, 0.0),
            Point(0.0, part.width, 0.0),
        };
        outer_top = build_contour_with_relief(rect, 0.0, false, 0.0, {}, {});
        outer_bot = shift_contour_z(outer_top, -part.height);
    }

    const BtlFrame rp = WoodBtl::resolve_plane(part, slab_plane_id);
    const double thk = thickness_for_plane(slab_plane_id);
    std::vector<Point> outer_top_poly = sample_simple_contour(outer_top, 0.2).get_points();
    std::vector<Point> outer_bot_poly = sample_simple_contour(outer_bot, 0.2).get_points();
    if (!outer_top_poly.empty()) {
        outer_top_poly.pop_back();
    }
    if (!outer_bot_poly.empty()) {
        outer_bot_poly.pop_back();
    }

    for (const BtlProcessing& proc : part.processings) {
        if (!proc.process || proc.kind == BtlProcessingKind::text ||
            proc.kind == BtlProcessingKind::marking || proc.kind == BtlProcessingKind::drilling) {
            continue;
        }
        if ((proc.kind != BtlProcessingKind::mill_contour &&
             proc.kind != BtlProcessingKind::free_contour &&
             proc.kind != BtlProcessingKind::saw_contour) ||
            proc.reference_plane_id != slab_plane_id) {
            return std::nullopt;
        }
        const BtlContourBody& cb = proc.contour;
        if (cb.face_limited_top || cb.face_limited_bottom) {
            return std::nullopt;
        }
        for (const BtlContourSegment& s : cb.principal.segments) {
            if (!s.face_limited) {
                return std::nullopt; // Edge-breaking notch: let Layer 2 handle it.
            }
        }
        const BtlSimpleContour ht = cb.principal;
        const BtlSimpleContour hb = cb.is_dual ? cb.associated : shift_contour_z(ht, -cb.depth);
        if (std::abs(ht.start_point[2]) > 1e-2 || std::abs(hb.start_point[2] + thk) > 1e-2) {
            return std::nullopt;
        }
        std::vector<Point> htp = sample_simple_contour(ht, 0.2).get_points();
        std::vector<Point> hbp = sample_simple_contour(hb, 0.2).get_points();
        if (!htp.empty()) {
            htp.pop_back();
        }
        if (!hbp.empty()) {
            hbp.pop_back();
        }
        for (const Point& p : htp) {
            if (!point_in_poly_xy_margin(outer_top_poly, p, 0.25)) {
                return std::nullopt;
            }
        }
        for (const Point& p : hbp) {
            if (!point_in_poly_xy_margin(outer_bot_poly, p, 0.25)) {
                return std::nullopt;
            }
        }
        holes.emplace_back(ht, hb);
    }

    // Verify hole-to-hole clearance and drill-to-contour clearance in XY so trim loops never touch!
    std::vector<std::vector<Point>> all_loops_top = {outer_top_poly};
    std::vector<std::vector<Point>> all_loops_bot = {outer_bot_poly};
    for (const auto& [ht, hb] : holes) {
        std::vector<Point> htp = sample_simple_contour(ht, 0.2).get_points();
        std::vector<Point> hbp = sample_simple_contour(hb, 0.2).get_points();
        if (!htp.empty()) {
            htp.pop_back();
        }
        if (!hbp.empty()) {
            hbp.pop_back();
        }
        for (size_t prev = 1; prev < all_loops_top.size(); prev++) {
            for (const Point& p : htp) {
                for (size_t ei = 0; ei < all_loops_top[prev].size(); ei++) {
                    const Point& a = all_loops_top[prev][ei];
                    const Point& b = all_loops_top[prev][(ei + 1) % all_loops_top[prev].size()];
                    if (segment_distance(
                            Point(p[0], p[1], 0.0),
                            Point(p[0], p[1], 0.0),
                            Point(a[0], a[1], 0.0),
                            Point(b[0], b[1], 0.0)
                        ) < 0.25) {
                        return std::nullopt;
                    }
                }
            }
        }
        all_loops_top.push_back(std::move(htp));
        all_loops_bot.push_back(std::move(hbp));
    }

    for (size_t di = 0; di < interior_drills_part.size(); di++) {
        const Drill& d = interior_drills_part[di];
        const Point a_rp = to_local(rp, d.axis.start());
        const Point b_rp = to_local(rp, d.axis.end());
        const Vector dir_rp = (b_rp - a_rp);
        if (std::abs(dir_rp[2]) < 1e-4) {
            return std::nullopt;
        }
        const Point hit_top = a_rp + dir_rp * ((0.0 - a_rp[2]) / dir_rp[2]);
        const Point hit_bot = a_rp + dir_rp * ((-thk - a_rp[2]) / dir_rp[2]);
        const double req = d.radius / std::max(0.25, std::abs(dir_rp.normalized()[2])) + 0.2;
        if (!point_in_poly_xy_margin(outer_top_poly, hit_top, req) ||
            !point_in_poly_xy_margin(outer_bot_poly, hit_bot, req)) {
            return std::nullopt;
        }
        for (size_t hi = 1; hi < all_loops_top.size(); hi++) {
            if (point_in_poly_xy_margin(all_loops_top[hi], hit_top, 0.0) ||
                point_in_poly_xy_margin(all_loops_bot[hi], hit_bot, 0.0)) {
                return std::nullopt;
            }
            for (size_t ei = 0; ei < all_loops_top[hi].size(); ei++) {
                const Point& qa = all_loops_top[hi][ei];
                const Point& qb = all_loops_top[hi][(ei + 1) % all_loops_top[hi].size()];
                if (segment_distance(
                        Point(hit_top[0], hit_top[1], 0.0),
                        Point(hit_top[0], hit_top[1], 0.0),
                        Point(qa[0], qa[1], 0.0),
                        Point(qb[0], qb[1], 0.0)
                    ) < req) {
                    return std::nullopt;
                }
            }
        }
        for (size_t dj = di + 1; dj < interior_drills_part.size(); dj++) {
            const Drill& d2 = interior_drills_part[dj];
            if (segment_distance(d.axis.start(), d.axis.end(), d2.axis.start(), d2.axis.end()) <
                d.radius + d2.radius + 0.2) {
                return std::nullopt;
            }
        }
    }

    const std::optional<BRep> built =
        build_contour_slab_brep(rp, p2w, outer_top, outer_bot, holes, interior_drills_part);
    if (built && is_renderable_solid_brep(*built, expected_vol)) {
        return built;
    }
    return std::nullopt;
}

bool contour_has_relief_arcs(const BtlContourBody& body) {
    for (const BtlContourSegment& s : body.principal.segments) {
        if (s.is_relief_arc && s.arc_radius > 0.0) {
            return true;
        }
    }
    return false;
}

/// Layer 2: Builds a single unified exact NURBS cutter prism BRep for a blind or edge-breaking `<MillContour>` with relief arcs
/// (extending open entry/exit caps and `FaceLimited="no"` mouth edges into free air while keeping one flat blind pocket floor!).
std::optional<BRep>
build_contour_cutter_brep(const BtlContourBody& body, const BtlFrame& rp, const Xform& p2w) {
    const size_t m = body.principal.segments.size();
    if (m < 3) {
        return std::nullopt;
    }
    BtlSimpleContour top_c = body.principal;
    BtlSimpleContour bot_c =
        body.is_dual ? body.associated : shift_contour_z(body.principal, -body.depth);
    if (bot_c.segments.size() != m) {
        return std::nullopt;
    }

    // Extend open `FaceLimited="no"` mouth segments outward along adjacent straight flank lines so no coplanar skin remains on the member face!
    auto outset_open_mouths = [](BtlSimpleContour& sc) {
        const size_t cnt = sc.segments.size();
        std::vector<Point> starts(cnt);
        Point cur = sc.start_point;
        for (size_t i = 0; i < cnt; i++) {
            starts[i] = cur;
            cur = sc.segments[i].end_point;
        }
        for (size_t i = 0; i < cnt; i++) {
            if (sc.segments[i].is_arc || sc.segments[i].face_limited) {
                continue;
            }
            const size_t ip = (i + cnt - 1) % cnt;
            const size_t in = (i + 1) % cnt;
            const Vector ed(
                sc.segments[i].end_point[0] - starts[i][0],
                sc.segments[i].end_point[1] - starts[i][1],
                0.0
            );
            if (ed.magnitude() <= 1e-3) {
                continue;
            }
            const Vector n_out = Vector(ed[1], -ed[0], 0.0).normalized();
            constexpr double PUSH = 1.5;
            if (!sc.segments[ip].is_arc) {
                Vector dp(starts[i][0] - starts[ip][0], starts[i][1] - starts[ip][1], 0.0);
                if (dp.magnitude() > 1e-3) {
                    dp = dp.normalized();
                    const double proj = dp.dot(n_out);
                    const Vector shift = proj > 0.25 ? dp * (PUSH / proj) : n_out * PUSH;
                    starts[i] = starts[i] + shift;
                    sc.segments[ip].end_point = starts[i];
                }
            }
            if (!sc.segments[in].is_arc) {
                Vector dn(
                    sc.segments[i].end_point[0] - sc.segments[in].end_point[0],
                    sc.segments[i].end_point[1] - sc.segments[in].end_point[1],
                    0.0
                );
                if (dn.magnitude() > 1e-3) {
                    dn = dn.normalized();
                    const double proj = dn.dot(n_out);
                    const Vector shift = proj > 0.25 ? dn * (PUSH / proj) : n_out * PUSH;
                    sc.segments[i].end_point = sc.segments[i].end_point + shift;
                    starts[in] = sc.segments[i].end_point;
                }
            }
        }
        sc.start_point = sc.segments.back().end_point;
    };

    outset_open_mouths(top_c);
    outset_open_mouths(bot_c);

    // Extend open top / open bottom caps along the ruling vector by 1.5 mm while keeping blind bottom on ONE flat floor plane!
    const double dz_span = top_c.start_point[2] - bot_c.start_point[2];
    if (dz_span <= 1e-3) {
        return std::nullopt;
    }
    const double s_top = body.face_limited_top ? 0.0 : (1.5 / dz_span);
    const double s_bot = body.face_limited_bottom ? 0.0 : (1.5 / dz_span);

    auto extrap_pt = [](const Point& pt_t, const Point& pt_b, double st, double sb) {
        const Vector r = pt_b - pt_t;
        return std::make_pair(pt_t - r * st, pt_b + r * sb);
    };
    {
        const auto [nt, nb] = extrap_pt(top_c.start_point, bot_c.start_point, s_top, s_bot);
        top_c.start_point = nt;
        bot_c.start_point = nb;
    }
    for (size_t i = 0; i < m; i++) {
        {
            const auto [nt, nb] =
                extrap_pt(top_c.segments[i].end_point, bot_c.segments[i].end_point, s_top, s_bot);
            top_c.segments[i].end_point = nt;
            bot_c.segments[i].end_point = nb;
        }
        if (top_c.segments[i].is_arc) {
            const auto [mt, mb] = extrap_pt(
                top_c.segments[i].point_on_arc, bot_c.segments[i].point_on_arc, s_top, s_bot
            );
            top_c.segments[i].point_on_arc = mt;
            bot_c.segments[i].point_on_arc = mb;
        }
    }

    return build_contour_slab_brep(rp, p2w, top_c, bot_c, {}, {});
}

} // namespace

WoodSession WoodBtl::machined_session(bool build_exact_breps, bool include_toolpaths) const {
    WoodSession out(_project_name + "_btl_machined");

    std::unordered_map<std::string, const BtlRawPart*> raw_by_part_guid;
    for (const BtlRawPart& rp : _raw_parts) {
        for (const BtlPlacement& pref : rp.part_refs) {
            raw_by_part_guid[pref.guid] = &rp;
        }
    }

    for (const BtlPart& part : _parts) {
        if (part.transformations.empty()) {
            continue;
        }

        bool has_free_surface = false;
        for (const BtlProcessing& proc : part.processings) {
            if (proc.kind == BtlProcessingKind::free_surface) {
                has_free_surface = true;
            }
        }

        struct RelievedPocketItem {
            const BtlContourBody* body = nullptr;
            int plane_id = 3;
        };

        std::vector<Plane> plane_cuts_part;
        std::vector<Mesh> solid_subtracts_part;
        std::vector<Mesh> base_subtracts_no_relieved_part;
        std::vector<Mesh> solid_intersects_part;
        std::vector<Drill> interior_drills_part;
        std::vector<Drill> relief_drills_part;
        std::vector<RelievedPocketItem> relieved_pockets;

        auto collect_contour_csg = [&](const BtlContourBody& body,
                                       int plane_id,
                                       bool is_intersect_outline) {
            const BtlFrame rp = resolve_plane(part, plane_id);
            const Polyline base_top = straight_base_contour(body.principal);
            const double z_bot = body.is_dual ? body.associated.start_point[2]
                                              : (body.principal.start_point[2] - body.depth);
            const Polyline base_bot =
                body.is_dual ? straight_base_contour(body.associated)
                             : base_top.transformed(Xform::translation(0.0, 0.0, -body.depth));
            const bool is_relieved_sub = !is_intersect_outline && contour_has_relief_arcs(body);
            if (is_relieved_sub) {
                relieved_pockets.push_back(RelievedPocketItem{&body, plane_id});
            }

            if (base_top.point_count() >= 4 && base_top.point_count() == base_bot.point_count()) {
                std::vector<Point> p_top;
                std::vector<Point> p_bot;
                for (size_t ki = 0; ki < base_top.point_count(); ki++) {
                    const Point pt_t = base_top.get_point(ki);
                    const Point pt_b = base_bot.get_point(ki);
                    const Vector ruled = pt_b - pt_t;
                    const double dz = std::abs(ruled[2]);
                    const double s_top =
                        (is_intersect_outline || body.face_limited_top || dz <= 1e-6) ? 0.0
                                                                                      : (1.0 / dz);
                    const double s_bot =
                        (is_intersect_outline || body.face_limited_bottom || dz <= 1e-6)
                            ? 0.0
                            : (1.0 / dz);
                    p_top.push_back(from_local(rp, pt_t - ruled * s_top));
                    p_bot.push_back(from_local(rp, pt_b + ruled * s_bot));
                }
                const Mesh prism = loft_stations({Polyline(p_bot), Polyline(p_top)});
                if (prism.number_of_faces() > 0) {
                    if (is_intersect_outline) {
                        solid_intersects_part.push_back(prism);
                    } else {
                        solid_subtracts_part.push_back(prism);
                        if (!is_relieved_sub) {
                            base_subtracts_no_relieved_part.push_back(prism);
                        }
                    }
                }
            }

            if (!is_intersect_outline) {
                Point curr_t = body.principal.start_point;
                Point curr_b =
                    body.is_dual ? body.associated.start_point : Point(curr_t[0], curr_t[1], z_bot);
                for (size_t si = 0; si < body.principal.segments.size(); si++) {
                    const BtlContourSegment& seg = body.principal.segments[si];
                    const Point next_t = seg.end_point;
                    const Point next_b = (body.is_dual && si < body.associated.segments.size())
                                             ? body.associated.segments[si].end_point
                                             : Point(next_t[0], next_t[1], z_bot);
                    if (!seg.is_arc && !seg.face_limited) {
                        const Vector ed(next_t[0] - curr_t[0], next_t[1] - curr_t[1], 0.0);
                        if (ed.magnitude() > 1e-3) {
                            const Vector n_out = Vector(ed[1], -ed[0], 0.0).normalized();
                            const std::array<Point, 5> qt = {
                                curr_t - n_out * 0.02,
                                next_t - n_out * 0.02,
                                next_t + n_out * 0.02,
                                curr_t + n_out * 0.02,
                                curr_t - n_out * 0.02,
                            };
                            const std::array<Point, 5> qb = {
                                curr_b - n_out * 0.02,
                                next_b - n_out * 0.02,
                                next_b + n_out * 0.02,
                                curr_b + n_out * 0.02,
                                curr_b - n_out * 0.02,
                            };
                            std::vector<Point> st;
                            std::vector<Point> sb;
                            for (size_t k = 0; k < 5; k++) {
                                const Vector ruled = qb[k] - qt[k];
                                const double dz = std::abs(ruled[2]);
                                const double s_top =
                                    (body.face_limited_top || dz <= 1e-6) ? 0.0 : (1.0 / dz);
                                const double s_bot =
                                    (body.face_limited_bottom || dz <= 1e-6) ? 0.0 : (1.0 / dz);
                                st.push_back(from_local(rp, qt[k] - ruled * s_top));
                                sb.push_back(from_local(rp, qb[k] + ruled * s_bot));
                            }
                            const Mesh tab = loft_stations({Polyline(sb), Polyline(st)});
                            if (tab.number_of_faces() > 0) {
                                solid_subtracts_part.push_back(tab);
                                if (!is_relieved_sub) {
                                    base_subtracts_no_relieved_part.push_back(tab);
                                }
                            }
                        }
                    }
                    curr_t = next_t;
                    curr_b = next_b;
                }
            }

            for (size_t si = 0; si < body.principal.segments.size(); si++) {
                const BtlContourSegment& seg = body.principal.segments[si];
                if (!seg.is_relief_arc || seg.arc_radius <= 0.0) {
                    continue;
                }
                if (si > 0 && body.principal.segments[si - 1].is_relief_arc &&
                    body.principal.segments[si - 1].arc_center.distance(seg.arc_center) < 1e-3) {
                    continue;
                }
                const Point c_top_exact = seg.arc_center;
                Point c_bot_exact = Point(seg.arc_center[0], seg.arc_center[1], z_bot);
                if (body.is_dual && si < body.associated.segments.size() &&
                    body.associated.segments[si].is_relief_arc) {
                    c_bot_exact = body.associated.segments[si].arc_center;
                }
                const Vector axis_vec = c_bot_exact - c_top_exact;
                if (axis_vec.magnitude() > 1e-3) {
                    const Vector u_dir = axis_vec.normalized();
                    const double uz = std::max(0.15, std::abs(u_dir[2]));
                    const double cap_pad = (seg.arc_radius / uz) + 5.0;
                    const Point c_top =
                        c_top_exact - u_dir * (body.face_limited_top ? 0.0 : cap_pad);
                    const Point c_bot =
                        c_bot_exact + u_dir * (body.face_limited_bottom ? 0.0 : cap_pad);
                    const Line axis_part =
                        Line::from_points(from_local(rp, c_top), from_local(rp, c_bot));
                    relief_drills_part.push_back(Drill{axis_part, seg.arc_radius});
                }
            }
        };

        for (const BtlOutline& outl : part.outlines) {
            if (outl.process) {
                collect_contour_csg(outl.body, outl.reference_plane_id, true);
            }
            for (const BtlContourBody& ap : outl.apertures) {
                collect_contour_csg(ap, outl.reference_plane_id, false);
            }
        }

        for (const BtlProcessing& proc : part.processings) {
            if (!proc.process) {
                continue;
            }
            switch (proc.kind) {
            case BtlProcessingKind::jack_rafter_cut:
                plane_cuts_part.push_back(jack_rafter_cut_plane(part, proc));
                break;

            case BtlProcessingKind::drilling:
                interior_drills_part.push_back(btl_to_drill(part, proc));
                break;

            case BtlProcessingKind::lap: {
                const BtlFrame rp = resolve_plane(part, proc.reference_plane_id);
                const double x0 =
                    proc.start_x - (proc.has_limits && !proc.limits.start ? 2.0 : 0.0);
                const double x1 =
                    proc.start_x + proc.length + (proc.has_limits && !proc.limits.end ? 2.0 : 0.0);
                const double y0 =
                    proc.start_y - (proc.has_limits && !proc.limits.front ? 2.0 : 0.0);
                const double y1 =
                    proc.start_y + proc.width + (proc.has_limits && !proc.limits.back ? 2.0 : 0.0);
                const double z0 = 2.0;
                const double z1 = -proc.depth;
                const Polyline top({
                    from_local(rp, Point(x0, y0, z0)),
                    from_local(rp, Point(x1, y0, z0)),
                    from_local(rp, Point(x1, y1, z0)),
                    from_local(rp, Point(x0, y1, z0)),
                    from_local(rp, Point(x0, y0, z0)),
                });
                const Polyline bot({
                    from_local(rp, Point(x0, y0, z1)),
                    from_local(rp, Point(x1, y0, z1)),
                    from_local(rp, Point(x1, y1, z1)),
                    from_local(rp, Point(x0, y1, z1)),
                    from_local(rp, Point(x0, y0, z1)),
                });
                const Mesh lap_m = loft_stations({bot, top});
                solid_subtracts_part.push_back(lap_m);
                base_subtracts_no_relieved_part.push_back(lap_m);
                break;
            }

            case BtlProcessingKind::slot: {
                const BtlFrame rp = resolve_plane(part, proc.reference_plane_id);
                const double x0 =
                    proc.start_x - (proc.has_limits && !proc.limits.start ? 2.0 : 0.0);
                const double x1 =
                    proc.start_x + proc.length + (proc.has_limits && !proc.limits.end ? 2.0 : 0.0);
                const double y0 = proc.start_y;
                const double y1 = proc.start_y + proc.thickness;
                const double z0 = 2.0;
                const double z1 =
                    -proc.depth - (proc.has_limits && !proc.limits.bottom ? 2.0 : 0.0);
                const Polyline top({
                    from_local(rp, Point(x0, y0, z0)),
                    from_local(rp, Point(x1, y0, z0)),
                    from_local(rp, Point(x1, y1, z0)),
                    from_local(rp, Point(x0, y1, z0)),
                    from_local(rp, Point(x0, y0, z0)),
                });
                const Polyline bot({
                    from_local(rp, Point(x0, y0, z1)),
                    from_local(rp, Point(x1, y0, z1)),
                    from_local(rp, Point(x1, y1, z1)),
                    from_local(rp, Point(x0, y1, z1)),
                    from_local(rp, Point(x0, y0, z1)),
                });
                const Mesh slot_m = loft_stations({bot, top});
                solid_subtracts_part.push_back(slot_m);
                base_subtracts_no_relieved_part.push_back(slot_m);
                break;
            }

            case BtlProcessingKind::free_contour:
            case BtlProcessingKind::mill_contour:
            case BtlProcessingKind::saw_contour:
                if (proc.recess != "manual" || part.shape_mesh.number_of_faces() == 0) {
                    collect_contour_csg(proc.contour, proc.reference_plane_id, false);
                }
                break;

            default:
                break;
            }
        }

        for (size_t ti = 0; ti < part.transformations.size(); ti++) {
            const BtlPlacement& tr = part.transformations[ti];
            const Xform p2w = from_frame_xform(tr.position);
            const std::string mname = part.transformations.size() == 1
                                          ? part.designation
                                          : fmt::format("{}_{}", part.designation, ti);

            std::vector<Drill> all_drills_part = interior_drills_part;
            all_drills_part.insert(
                all_drills_part.end(), relief_drills_part.begin(), relief_drills_part.end()
            );

            if (part.is_round && part.round_radius > 0.0) {
                const Line world_axis = Line::from_points(
                    from_local(tr.position, Point(0.0, part.round_radius, part.round_radius)),
                    from_local(
                        tr.position, Point(part.length, part.round_radius, part.round_radius)
                    )
                );
                auto round_src =
                    EdgeStraightElement::round(world_axis, part.round_radius, 0.01, mname);
                Mesh round_mesh = round_src->element_geometry_mesh();
                std::vector<Plane> world_planes;
                for (const Plane& pl : plane_cuts_part) {
                    world_planes.push_back(pl.transformed(p2w));
                }
                if (!world_planes.empty()) {
                    round_mesh = cut_mesh(round_mesh, world_planes);
                }
                std::vector<Mesh> world_subs;
                for (const Mesh& sm : solid_subtracts_part) {
                    world_subs.push_back(sm.transformed(p2w));
                }
                for (const Drill& d : all_drills_part) {
                    world_subs.push_back(drill_mesh(d.axis.transformed(p2w), d.radius, 0.01));
                }
                if (!world_subs.empty()) {
                    round_mesh = solid_difference(round_mesh, world_subs);
                }
                auto block_el = std::make_shared<NodeBlockElement>(round_mesh, mname);
                block_el->set_geometry(round_mesh);
                if (build_exact_breps) {
                    const double exp_vol = compute_volume(round_mesh);
                    try {
                        BRep r_brep = cut_brep(round_src->element_geometry_brep(), world_planes);
                        for (const Mesh& sm : solid_subtracts_part) {
                            for (const Mesh& pc : solid_pieces(sm.transformed(p2w))) {
                                r_brep = r_brep.boolean_difference(mesh_brep(pc));
                            }
                        }
                        for (const Drill& d : all_drills_part) {
                            r_brep = r_brep.boolean_difference(
                                drill_brep(d.axis.transformed(p2w), d.radius)
                            );
                        }
                        if (is_renderable_solid_brep(r_brep, exp_vol)) {
                            block_el->compute_geometry_brep();
                            block_el->set_geometry(r_brep);
                        } else {
                            block_el->compute_geometry_brep();
                            block_el->set_geometry(mesh_brep(round_mesh));
                        }
                    } catch (const std::exception&) {
                        block_el->compute_geometry_brep();
                        block_el->set_geometry(mesh_brep(round_mesh));
                    }
                }
                out.add(block_el);
                continue;
            }

            // Build stock mesh in PartRef.
            Mesh stock_only_part;
            const auto raw_it = raw_by_part_guid.find(tr.guid);
            const bool use_raw_mesh = raw_it != raw_by_part_guid.end() &&
                                      raw_it->second->raw_mesh_local.number_of_faces() > 0;
            const bool use_shape_mesh =
                !use_raw_mesh &&
                (has_free_surface || part.fabricability == Fabricability::manual_chisel) &&
                part.shape_mesh.number_of_faces() > 0;
            if (use_raw_mesh) {
                stock_only_part = raw_it->second->raw_mesh_local;
            } else if (use_shape_mesh) {
                stock_only_part = part.shape_mesh;
                plane_cuts_part.clear();
                solid_intersects_part.clear();
                solid_subtracts_part.clear();
                base_subtracts_no_relieved_part.clear();
                relieved_pockets.clear();
            } else {
                const Polyline bot({
                    Point(0.0, 0.0, 0.0),
                    Point(part.length, 0.0, 0.0),
                    Point(part.length, 0.0, part.width),
                    Point(0.0, 0.0, part.width),
                    Point(0.0, 0.0, 0.0),
                });
                const Polyline top({
                    Point(0.0, part.height, 0.0),
                    Point(part.length, part.height, 0.0),
                    Point(part.length, part.height, part.width),
                    Point(0.0, part.height, part.width),
                    Point(0.0, part.height, 0.0),
                });
                stock_only_part = loft_stations({bot, top});
            }

            Mesh cut_stock_part = stock_only_part;
            if (!plane_cuts_part.empty()) {
                cut_stock_part = cut_mesh(cut_stock_part, plane_cuts_part);
            }
            for (size_t ii = 0; ii < solid_intersects_part.size(); ii++) {
                if (ii == 0 && plane_cuts_part.empty()) {
                    cut_stock_part = solid_intersects_part[0];
                } else {
                    cut_stock_part = solid_boolean(
                        cut_stock_part, solid_intersects_part[ii], SolidOperation::intersect
                    );
                }
            }

            Mesh base_part = cut_stock_part;
            if (!solid_subtracts_part.empty()) {
                base_part = solid_difference(base_part, solid_subtracts_part);
            }

            Mesh final_part = base_part;
            if (!all_drills_part.empty()) {
                std::vector<Mesh> d_meshes;
                d_meshes.reserve(all_drills_part.size());
                for (const Drill& d : all_drills_part) {
                    d_meshes.push_back(drill_mesh(d.axis, d.radius, 0.008));
                }
                final_part = solid_difference(final_part, d_meshes);
            }

            const Mesh final_world = final_part.transformed(p2w);
            const double expected_vol = compute_volume(final_world);
            auto block_el = std::make_shared<NodeBlockElement>(final_world, mname);
            block_el->set_geometry(final_world);

            if (build_exact_breps) {
                std::optional<BRep> chosen_brep;

                // Layer 1: Zero-boolean direct analytic NURBS BRep for plates & profile slabs (including 3-axis and 5-axis dogbones & bores)!
                if (!use_raw_mesh && !use_shape_mesh && plane_cuts_part.empty()) {
                    chosen_brep =
                        try_build_direct_slab_brep(part, p2w, interior_drills_part, expected_vol);
                }

                // Layer 2: `split_clear_drills` + `drilled_brep` + unified outset-mouth analytic NURBS cutter prisms for blind/edge-open pockets!
                if (!chosen_brep) {
                    Mesh base_no_rel = cut_stock_part;
                    if (!base_subtracts_no_relieved_part.empty()) {
                        base_no_rel =
                            solid_difference(base_no_rel, base_subtracts_no_relieved_part);
                    }
                    std::vector<Drill> int_world;
                    for (const Drill& d : interior_drills_part) {
                        int_world.push_back(Drill{d.axis.transformed(p2w), d.radius});
                    }

                    // Build clean drilled BRep on `base_no_rel` (handling intersecting counterbores or slot-crossing bolts via split_clear_drills!).
                    const Mesh base_no_rel_w =
                        (manifold_solid(base_no_rel) ? solid_merged(base_no_rel) : base_no_rel)
                            .transformed(p2w);
                    std::optional<BRep> stage_brep = drilled_brep(base_no_rel_w, int_world);
                    if (!stage_brep && !int_world.empty()) {
                        const std::array<std::vector<Drill>, 2> split =
                            split_clear_drills(base_no_rel_w, int_world);
                        if (!split[1].empty()) {
                            std::vector<Mesh> grazing;
                            for (const Drill& gd : split[1]) {
                                grazing.push_back(drill_mesh(gd.axis, gd.radius, 0.006));
                            }
                            const Mesh milled_g = solid_difference(base_no_rel_w, grazing);
                            const Mesh merged_g =
                                manifold_solid(milled_g) ? solid_merged(milled_g) : milled_g;
                            stage_brep = drilled_brep(merged_g, split[0]);
                        }
                    }
                    if (!stage_brep) {
                        Mesh with_int_drills = base_no_rel_w;
                        if (!int_world.empty()) {
                            std::vector<Mesh> dm;
                            for (const Drill& d : int_world) {
                                dm.push_back(drill_mesh(d.axis, d.radius, 0.006));
                            }
                            with_int_drills = solid_difference(with_int_drills, dm);
                        }
                        const Mesh m_w = manifold_solid(with_int_drills)
                                             ? solid_merged(with_int_drills)
                                             : with_int_drills;
                        stage_brep = drilled_brep(m_w, {});
                        if (!stage_brep) {
                            stage_brep = mesh_brep(m_w);
                        }
                    }

                    // Subtract each relieved pocket as ONE unified flat-floor analytic NURBS prism cutter!
                    if (stage_brep && !relieved_pockets.empty() &&
                        (!part.outlines.empty() ? !contour_has_relief_arcs(part.outlines[0].body)
                                                : true)) {
                        bool ok = true;
                        BRep working = std::move(*stage_brep);
                        for (const RelievedPocketItem& item : relieved_pockets) {
                            const BtlFrame rp = resolve_plane(part, item.plane_id);
                            const std::optional<BRep> cutter =
                                build_contour_cutter_brep(*item.body, rp, p2w);
                            if (!cutter) {
                                ok = false;
                                break;
                            }
                            try {
                                working = working.boolean_difference(*cutter);
                            } catch (const std::exception&) {
                                ok = false;
                                break;
                            }
                        }
                        if (ok && is_renderable_solid_brep(working, expected_vol)) {
                            chosen_brep = std::move(working);
                        }
                    } else if (
                        stage_brep && relieved_pockets.empty() && relief_drills_part.empty() &&
                        is_renderable_solid_brep(*stage_brep, expected_vol)
                    ) {
                        chosen_brep = std::move(*stage_brep);
                    }
                }

                // Layer 3: Guaranteed zero-gap fallback via `drilled_brep(final_world, {})` or complete watertight Manifold faces.
                if (!chosen_brep) {
                    if (const std::optional<BRep> clean_planar = drilled_brep(final_world, {});
                        clean_planar && is_renderable_solid_brep(*clean_planar, expected_vol)) {
                        chosen_brep = *clean_planar;
                    } else {
                        const Mesh merged_final =
                            manifold_solid(final_world) ? solid_merged(final_world) : final_world;
                        if (const std::optional<BRep> merged_planar =
                                drilled_brep(merged_final, {});
                            merged_planar &&
                            is_renderable_solid_brep(*merged_planar, expected_vol)) {
                            chosen_brep = *merged_planar;
                        } else {
                            const BRep cand = mesh_brep(merged_final);
                            if (is_renderable_solid_brep(cand, expected_vol)) {
                                chosen_brep = cand;
                            } else {
                                std::vector<Polyline> all_rings;
                                all_rings.reserve(final_world.face.size());
                                for (const auto& fkv : final_world.face) {
                                    if (fkv.second.size() < 3) {
                                        continue;
                                    }
                                    std::vector<Point> pts;
                                    pts.reserve(fkv.second.size() + 1);
                                    for (const size_t vk : fkv.second) {
                                        pts.push_back(final_world.vertex.at(vk).position());
                                    }
                                    pts.push_back(pts.front());
                                    all_rings.emplace_back(std::move(pts));
                                }
                                chosen_brep = BRep::from_polylines(all_rings);
                            }
                        }
                    }
                }

                block_el->compute_geometry_brep();
                block_el->set_geometry(*chosen_brep);
            }

            const std::shared_ptr<TreeNode> node = out.add(block_el);
            if (part.designation.starts_with("connector_") ||
                part.element_type == "JointConnectorPartElement" ||
                part.element_type == "JointPlateKey") {
                out.set_node_color(node, JointBeamElement::CONNECTOR_COLOR, false);
            }
        }
    }

    if (include_toolpaths) {
        add_toolpaths_to_session(out, true);
    }

    return out;
}

std::vector<BtlCheck> WoodBtl::checks(const WoodSession& scene) const {
    std::vector<BtlCheck> results;
    std::unordered_set<std::string> seen_guids;

    // 1. Structural & XSD parameter range checks on every exported part and processing.
    for (const BtlPart& part : _parts) {
        if (!std::isfinite(part.length) || !std::isfinite(part.height) ||
            !std::isfinite(part.width) || part.length <= 0.0 || part.height <= 0.0 ||
            part.width <= 0.0) {
            results.push_back(
                BtlCheck{part.designation, false, "Non-positive or non-finite stock dimensions"}
            );
            continue;
        }
        if (part.transformations.empty()) {
            results.push_back(
                BtlCheck{part.designation, false, "Missing Transformation placement"}
            );
            continue;
        }
        for (const BtlPlacement& tr : part.transformations) {
            if (!seen_guids.insert(tr.guid).second) {
                results.push_back(
                    BtlCheck{part.designation, false, "Duplicate Transformation GUID " + tr.guid}
                );
            }
        }
        for (const BtlOutline& outl : part.outlines) {
            if (outl.body.is_dual &&
                outl.body.principal.segments.size() != outl.body.associated.segments.size()) {
                results.push_back(
                    BtlCheck{
                        part.designation,
                        false,
                        "Outline DualContour Principal/Associated segment mismatch"
                    }
                );
            }
        }
        for (const BtlProcessing& proc : part.processings) {
            if (proc.contour.is_dual &&
                proc.contour.principal.segments.size() != proc.contour.associated.segments.size()) {
                results.push_back(
                    BtlCheck{
                        part.designation,
                        false,
                        "Processing DualContour Principal/Associated segment mismatch"
                    }
                );
            }
        }
    }

    // 2. Geometric CSG parity checks between source scene's model_geometry_mesh() and machined_session(false).
    const WoodSession machined = machined_session(false);
    for (const BtlPart& part : _parts) {
        const std::shared_ptr<Element> src_el = scene.get_element<Element>(part.element_guid);
        const std::shared_ptr<Element> m_el =
            machined.get_element_by_name<Element>(part.designation);
        if (!src_el || !m_el || part.element_type == "JointPlateKey") {
            continue;
        }
        const double v_expected = compute_volume(src_el->model_geometry_mesh());
        const double v_machined = compute_volume(m_el->model_geometry_mesh());

        // Count baked dogbone relief arcs on this part to bound maximum extra corner-relief volume.
        size_t relief_corners = 0;
        for (const BtlOutline& outl : part.outlines) {
            for (const BtlContourSegment& s : outl.body.principal.segments) {
                if (s.is_relief_arc) {
                    relief_corners++;
                }
            }
            for (const BtlContourBody& ap : outl.apertures) {
                for (const BtlContourSegment& s : ap.principal.segments) {
                    if (s.is_relief_arc) {
                        relief_corners++;
                    }
                }
            }
        }
        for (const BtlProcessing& proc : part.processings) {
            for (const BtlContourSegment& s : proc.contour.principal.segments) {
                if (s.is_relief_arc) {
                    relief_corners++;
                }
            }
        }
        // Two 90-deg arcs per relieved corner; each dogbone removes at most a half-cylinder 0.5 * pi * R^2 * max_dim.
        const size_t num_dogbones = relief_corners / 2;
        const double tool_r =
            0.5 * (part.is_plate ? options.plate_tool_diameter : options.beam_tool_diameter) +
            options.relief_margin;
        const double max_thick = std::max({part.length, part.height, part.width});
        const double max_relief_vol =
            static_cast<double>(num_dogbones) * (0.55 * PI * tool_r * tool_r * max_thick);
        const double tol = std::max(50.0, 5e-3 * v_expected);

        BtlCheck chk;
        chk.part_name = part.designation;
        chk.expected_volume = v_expected;
        chk.machined_volume = v_machined;
        chk.max_relief_volume = max_relief_vol;
        // Machined part may lose up to `max_relief_vol` more wood at female dogbone corners,
        // and must not retain excess uncut wood beyond tolerance!
        if (v_machined > v_expected + tol) {
            chk.ok = false;
            chk.message = fmt::format(
                "{}: machined volume {:.1f} exceeds solved {:.1f} by {:.1f} mm3 (uncut wood left)",
                part.designation,
                v_machined,
                v_expected,
                v_machined - v_expected
            );
        } else if (v_expected - v_machined > max_relief_vol + tol) {
            chk.ok = false;
            chk.message = fmt::format(
                "{}: machined volume {:.1f} is {:.1f} mm3 below solved {:.1f} (exceeds dogbone budget {:.1f})",
                part.designation,
                v_machined,
                v_expected - v_machined,
                v_expected,
                max_relief_vol
            );
        } else {
            chk.ok = true;
        }
        results.push_back(std::move(chk));
    }

    return results;
}

} // namespace wood_session
