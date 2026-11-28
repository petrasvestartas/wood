#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace {

Mesh frame_box(
    const Point& origin,
    const Vector& ex,
    const Vector& ey_in,
    const Vector& ez,
    double hx,
    double hy,
    double hz
) {
    const Vector ey = ex.cross(ey_in).dot(ez) >= 0.0 ? ey_in : (ey_in * -1.0);
    const Point base = origin - ez * hz;
    const Polyline loop({
        base - ex * hx - ey * hy,
        base + ex * hx - ey * hy,
        base + ex * hx + ey * hy,
        base - ex * hx + ey * hy,
        base - ex * hx - ey * hy,
    });
    return Mesh::loft({loop}, {loop.translated(ez * (2.0 * hz))}, true);
}

std::shared_ptr<JointBeamElement> make_solid_joint(
    const Element& a,
    const Element& b,
    const Mesh& cut_a,
    const Mesh& cut_b,
    const std::vector<Vector>& ways_a,
    const std::vector<Vector>& ways_b,
    const std::string& name
) {
    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = name;
    joint->is_visible = false;
    joint->targets = {a.guid(), b.guid()};
    joint->target_insertions = {ways_a, ways_b};

    if (cut_a.number_of_faces() > 0) {
        JointCutStep sa;
        sa.label = "A2";
        sa.target = 0;
        sa.removal = cut_a;
        joint->steps.push_back(sa);
    }
    if (cut_b.number_of_faces() > 0) {
        JointCutStep sb;
        sb.label = "B2";
        sb.target = 1;
        sb.removal = cut_b;
        joint->steps.push_back(sb);
    }
    return joint;
}

/// Builds the cheek milling multi-shell cutter on `seg` at `x_seam` (`ex_out = (x_out_sign, 0, 0)` pointing out of `seg` into its neighbor):
/// surfaces the cheek to `x_seam - ex_out * 0.15` EXCEPT the protruding male stripe ridges (`+5.6 mm` proud),
/// and mills the alternating recessed female stripe slots (`-6.4 mm` deep) inside every shared bisector patch (Thesis Fig. 8.9 C-E).
Mesh build_cheek_cutter(
    const Point& seg_mid,
    const Vector& seg_dir,
    double seg_half_len,
    double x_seam,
    double x_out_sign,
    const std::vector<std::tuple<Point, Vector, double>>& raw_patches,
    bool even_stripes_protrude
) {
    const Vector ex_out(x_out_sign, 0.0, 0.0);
    std::vector<std::tuple<Point, Vector, double>> patches = raw_patches;
    std::sort(
        patches.begin(),
        patches.end(),
        [&](const auto& a, const auto& b) {
            return (std::get<0>(a) - seg_mid).dot(seg_dir) < (std::get<0>(b) - seg_mid).dot(seg_dir);
        }
    );

    if (patches.empty()) {
        const Vector er = Vector::x_axis().cross(seg_dir).normalized();
        const Point slab_c = Point(x_seam, seg_mid[1], seg_mid[2]) + ex_out * 4.85;
        return frame_box(slab_c, seg_dir, ex_out, er, seg_half_len + 130.0, 5.0, 96.0);
    }

    std::vector<Mesh> shells;

    // 1. Coplanar surfacing slabs before first patch, between consecutive patches, and after last patch
    {
        const auto& [pc0, eb0, hL0] = patches.front();
        const Vector rb0 = Vector::x_axis().cross(eb0).normalized();
        const Point p0(x_seam, pc0[1], pc0[2]);
        shells.push_back(
            frame_box(p0 - eb0 * (hL0 + 260.0) + ex_out * 4.85, eb0, ex_out, rb0, 260.0, 5.0, 105.0)
        );

        const auto& [pc1, eb1, hL1] = patches.back();
        const Vector rb1 = Vector::x_axis().cross(eb1).normalized();
        const Point p1(x_seam, pc1[1], pc1[2]);
        shells.push_back(
            frame_box(p1 + eb1 * (hL1 + 260.0) + ex_out * 4.85, eb1, ex_out, rb1, 260.0, 5.0, 105.0)
        );

        for (size_t i = 0; i + 1 < patches.size(); i++) {
            const auto& [pca, eba, hLa] = patches[i];
            const auto& [pcb, ebb, hLb] = patches[i + 1];
            const Vector rba = Vector::x_axis().cross(eba).normalized();
            const Vector rbb = Vector::x_axis().cross(ebb).normalized();
            const Point pa = Point(x_seam, pca[1], pca[2]) + eba * hLa;
            const Point pb = Point(x_seam, pcb[1], pcb[2]) - ebb * hLb;
            std::vector<Point> bridge_pts;
            for (double dx : {-0.15, 9.85}) {
                for (double r : {-105.0, 105.0}) {
                    bridge_pts.push_back(pa + rba * r + ex_out * dx);
                    bridge_pts.push_back(pb + rbb * r + ex_out * dx);
                }
            }
            shells.push_back(solid_hull(bridge_pts));
        }
    }

    // 2. Inside each bisector patch: top/bottom cheek margins + recessed female stripe slots (leaving protruding male stripes untouched!)
    for (const auto& [pc, e_bis, hL] : patches) {
        const Vector r_bis = Vector::x_axis().cross(e_bis).normalized();
        const Point p_seam(x_seam, pc[1], pc[2]);

        if (even_stripes_protrude) {
            shells.push_back(
                frame_box(p_seam - r_bis * 65.0 + ex_out * 4.85, e_bis, ex_out, r_bis, hL + 1.0, 5.0, 40.6)
            );
            shells.push_back(
                frame_box(p_seam + r_bis * 65.0 + ex_out * 4.85, e_bis, ex_out, r_bis, hL + 1.0, 5.0, 40.6)
            );
            for (double rc : {-10.0, 10.0}) {
                shells.push_back(
                    frame_box(p_seam + r_bis * rc + ex_out * 1.8, e_bis, ex_out, r_bis, hL + 1.0, 8.2, 5.6)
                );
            }
        } else {
            shells.push_back(
                frame_box(p_seam - r_bis * 65.6 + ex_out * 4.85, e_bis, ex_out, r_bis, hL + 1.0, 5.0, 40.0)
            );
            shells.push_back(
                frame_box(p_seam + r_bis * 65.6 + ex_out * 4.85, e_bis, ex_out, r_bis, hL + 1.0, 5.0, 40.0)
            );
            for (double rc : {-20.0, 0.0, 20.0}) {
                shells.push_back(
                    frame_box(p_seam + r_bis * rc + ex_out * 1.8, e_bis, ex_out, r_bis, hL + 1.0, 8.2, 5.6)
                );
            }
        }
    }

    return shells_side_by_side(shells);
}

} // namespace

/// Segmented 15-element three-row staggered raw-timber arch (Thesis Fig. 8.7, 8.9, 8.14, 8.16 & 8.17): five segments per ply with radial 9-band multi-finger butt joints and alternating extruded/recessed lateral finger-groove stripes.
int main() {

    WoodSession scene("element_edge_raw_arch");

    // Uniform-calibre spruce logs (raw_log_0 & raw_log_1) so extrados/intrados bark flows continuously across joints as in Fig. 8.17
    const std::array<std::string, 2> stocks = {"raw_log_0", "raw_log_1"};

    // Arch spans in Y-Z plane (bottom-left to top-right in View::Iso, matching Thesis Fig. 8.7 B2-B3 & Fig. 8.17!)
    const double span_half = 1380.0;
    const double crown_rise = 640.0;
    const double R = (span_half * span_half + crown_rise * crown_rise) / (2.0 * crown_rise);
    const Point center(0.0, 0.0, crown_rise - R);
    const double half_angle = std::asin(span_half / R);

    const double ply_pitch = 70.0;
    const double half_nom = 35.0;
    const double ridge_allowance = 5.6;

    const auto arch_pt = [&](double u, double x) -> Point {
        const double a = -half_angle + 2.0 * half_angle * u;
        return Point(x, center[1] + R * std::sin(a), center[2] + R * std::cos(a));
    };
    const auto arch_radial = [&](double u) -> Vector {
        const double a = -half_angle + 2.0 * half_angle * u;
        return Vector(0.0, std::sin(a), std::cos(a));
    };
    const auto arch_tangent = [&](double u) -> Vector {
        const double a = -half_angle + 2.0 * half_angle * u;
        return Vector(0.0, std::cos(a), -std::sin(a));
    };

    const std::shared_ptr<TreeNode> mid_group = scene.group_named("ply_middle");
    const std::shared_ptr<TreeNode> front_group = scene.group_named("ply_front");
    const std::shared_ptr<TreeNode> back_group = scene.group_named("ply_back");
    const std::shared_ptr<TreeNode> joint_group = scene.group_named("arch_joints");

    // 5 segments per ply (15 elements total, Thesis Fig. 8.7 B2-B3 & Fig. 8.14), staggered by half a segment
    const std::vector<double> u_mid = {0.0, 0.11, 0.33, 0.55, 0.77, 1.0};
    const std::vector<double> u_outer = {0.0, 0.22, 0.44, 0.66, 0.88, 1.0};

    auto build_ply = [&](const std::vector<double>& u_breaks,
                         double x_center,
                         double x_nx_cut,
                         double x_px_cut,
                         const Vector& lateral_way,
                         const std::string& prefix,
                         const std::shared_ptr<TreeNode>& group,
                         size_t stock_offset) {
        std::vector<std::shared_ptr<EdgeRawElement>> segs;
        const double finger_ext = 15.0;
        for (size_t i = 0; i + 1 < u_breaks.size(); i++) {
            const double u0 = u_breaks[i];
            const double u1 = u_breaks[i + 1];
            const Point p0 = arch_pt(u0, x_center);
            const Point p1 = arch_pt(u1, x_center);
            const Vector dir = (p1 - p0).normalized();
            const Vector t0 = arch_tangent(u0);
            const Vector t1 = arch_tangent(u1);

            const double ext0 = i > 0 ? finger_ext : 95.0;
            const double ext1 = (i + 2 < u_breaks.size()) ? finger_ext : 95.0;

            const std::shared_ptr<EdgeRawElement> seg = EdgeRawElement::from_stock(
                Line::from_points(p0 - dir * (ext0 + 35.0), p1 + dir * (ext1 + 35.0)),
                54.0,
                stocks[(i + stock_offset) % 2],
                22.0 + 36.0 * static_cast<double>((i + stock_offset) % 3),
                true,
                fmt::format("{}_{}", prefix, i)
            );

            const Plane start_cut =
                i == 0 ? Plane::from_point_normal({x_center, p0[1], 0.0}, {0.0, 0.0, 1.0})
                       : Plane::from_point_normal(p0 - t0 * finger_ext, t0);
            const Plane end_cut = (i + 2 == u_breaks.size())
                                      ? Plane::from_point_normal({x_center, p1[1], 0.0}, {0.0, 0.0, 1.0})
                                      : Plane::from_point_normal(p1 + t1 * finger_ext, t1 * -1.0);

            seg->cuts = {
                start_cut,
                end_cut,
                Plane::from_point_normal({x_nx_cut, 0.0, 320.0}, {1.0, 0.0, 0.0}),
                Plane::from_point_normal({x_px_cut, 0.0, 320.0}, {-1.0, 0.0, 0.0}),
            };
            scene.add(seg, group);
            segs.push_back(seg);
        }

        // Radial 9-band (5-finger / 4-slot) butt joints along each ply (Thesis Fig. 8.7 A6, Fig. 8.9 B & Fig. 8.17)
        const std::array<std::pair<double, double>, 9> bands = {{
            {-72.0, -35.0},
            {-35.0, -25.0},
            {-25.0, -15.0},
            {-15.0, -5.0},
            {-5.0, 5.0},
            {5.0, 15.0},
            {15.0, 25.0},
            {25.0, 35.0},
            {35.0, 72.0},
        }};
        for (size_t i = 0; i + 1 < segs.size(); i++) {
            const double um = u_breaks[i + 1];
            const Point pm = arch_pt(um, x_center);
            const Vector er = arch_radial(um);
            const Vector et = arch_tangent(um);
            const Vector ex = Vector::x_axis();

            std::vector<Mesh> cut_left;
            std::vector<Mesh> cut_right;
            for (size_t b = 0; b < bands.size(); b++) {
                const double r_mid = 0.5 * (bands[b].first + bands[b].second);
                const double r_half = 0.5 * (bands[b].second - bands[b].first) + 0.45;
                if (b % 2 == 1) {
                    cut_left.push_back(
                        frame_box(pm + er * r_mid, et, ex, er, finger_ext + 0.6, 52.0, r_half)
                    );
                } else {
                    cut_right.push_back(
                        frame_box(pm + er * r_mid, et, ex, er, finger_ext + 0.6, 52.0, r_half)
                    );
                }
            }

            const std::vector<Vector> ways_l =
                lateral_way.magnitude() > 0.5 ? std::vector<Vector>{lateral_way, et} : std::vector<Vector>{et};
            const std::vector<Vector> ways_r = lateral_way.magnitude() > 0.5
                                                   ? std::vector<Vector>{lateral_way, et * -1.0}
                                                   : std::vector<Vector>{et * -1.0};

            const std::shared_ptr<JointBeamElement> finger = make_solid_joint(
                *segs[i],
                *segs[i + 1],
                shells_side_by_side(cut_left),
                shells_side_by_side(cut_right),
                ways_l,
                ways_r,
                fmt::format("{}_radial_fingers_{}", prefix, i)
            );
            scene.add(finger, joint_group);
            scene.add_interaction(finger, segs[i], finger->interaction(0));
            scene.add_interaction(finger, segs[i + 1], finger->interaction(1));
        }
        return segs;
    };

    const std::vector<std::shared_ptr<EdgeRawElement>> ply_mid = build_ply(
        u_mid,
        0.0,
        -(half_nom + ridge_allowance),
        +(half_nom + ridge_allowance),
        {0.0, 0.0, 0.0},
        "arch_mid",
        mid_group,
        0
    );
    // Front ply at +X (foreground right in View::Iso, sliding along -X onto Middle exactly like the yellow ply in Fig. 8.7 B2!)
    const std::vector<std::shared_ptr<EdgeRawElement>> ply_front = build_ply(
        u_outer,
        +ply_pitch,
        +ply_pitch - half_nom - ridge_allowance,
        +ply_pitch + half_nom,
        {-1.0, 0.0, 0.0},
        "arch_front",
        front_group,
        1
    );
    const std::vector<std::shared_ptr<EdgeRawElement>> ply_back = build_ply(
        u_outer,
        -ply_pitch,
        -ply_pitch - half_nom,
        -ply_pitch + half_nom + ridge_allowance,
        {1.0, 0.0, 0.0},
        "arch_back",
        back_group,
        0
    );

    auto connect_seam = [&](const std::vector<std::shared_ptr<EdgeRawElement>>& outer_ply,
                            double x_seam,
                            double x_out_sign,
                            const std::string& tag) {
        std::vector<std::vector<std::tuple<Point, Vector, double>>> mid_patches(ply_mid.size());
        std::vector<std::vector<std::tuple<Point, Vector, double>>> out_patches(outer_ply.size());

        for (size_t o = 0; o < outer_ply.size(); o++) {
            const Vector dir_out = (arch_pt(u_outer[o + 1], x_seam) - arch_pt(u_outer[o], x_seam)).normalized();
            for (size_t m = 0; m < ply_mid.size(); m++) {
                const double u_lo = std::max(u_outer[o], u_mid[m]);
                const double u_hi = std::min(u_outer[o + 1], u_mid[m + 1]);
                if (u_hi - u_lo < 0.06)
                    continue;

                const Point p_lo = arch_pt(u_lo, x_seam);
                const Point p_hi = arch_pt(u_hi, x_seam);
                const double ov_len = Point::distance(p_lo, p_hi);
                const double hL = 0.5 * ov_len - 30.0;
                if (hL < 32.0)
                    continue;

                const Vector dir_mid = (arch_pt(u_mid[m + 1], x_seam) - arch_pt(u_mid[m], x_seam)).normalized();
                const Vector e_bis = (dir_mid + dir_out).normalized();
                const Point pc = arch_pt(0.5 * (u_lo + u_hi), x_seam);

                mid_patches[m].emplace_back(pc, e_bis, hL);
                out_patches[o].emplace_back(pc, e_bis, hL);
            }
        }

        for (size_t k = 0; k < outer_ply.size(); k++) {
            const Point m0 = arch_pt(u_mid[k], 0.0);
            const Point m1 = arch_pt(u_mid[k + 1], 0.0);
            const Mesh m_cut = build_cheek_cutter(
                Point::mid_point(m0, m1),
                (m1 - m0).normalized(),
                0.5 * Point::distance(m0, m1),
                x_seam,
                x_out_sign,
                mid_patches[k],
                false
            );

            const Point o0 = arch_pt(u_outer[k], x_seam);
            const Point o1 = arch_pt(u_outer[k + 1], x_seam);
            const Mesh o_cut = build_cheek_cutter(
                Point::mid_point(o0, o1),
                (o1 - o0).normalized(),
                0.5 * Point::distance(o0, o1),
                x_seam,
                -x_out_sign,
                out_patches[k],
                true
            );

            const std::shared_ptr<JointBeamElement> seam_j = make_solid_joint(
                *ply_mid[k],
                *outer_ply[k],
                m_cut,
                o_cut,
                {{x_out_sign, 0.0, 0.0}},
                {{-x_out_sign, 0.0, 0.0}},
                fmt::format("{}_lateral_interlock_{}", tag, k)
            );
            scene.add(seam_j, joint_group);
            scene.add_interaction(seam_j, ply_mid[k], seam_j->interaction(0));
            scene.add_interaction(seam_j, outer_ply[k], seam_j->interaction(1));
        }
    };

    connect_seam(ply_front, +half_nom, +1.0, "front_seam");
    connect_seam(ply_back, -half_nom, -1.0, "back_seam");

    std::cout << scene << std::endl;
    scene.pb_dump(pb_path("live"));
    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
Segmented 15-element three-row staggered raw-timber arch (Thesis Fig. 8.7, 8.9, 8.14, 8.16 and 8.17): five scanned spruce log segments per ply sawn flat on their two vertical side cheeks while preserving natural round bark along both extrados and intrados, landing on horizontal springing cuts, joined end-to-end by 9-band radial multi-finger butt joints and side-by-side across every staggered bisector overlap by alternating extruded male ridges and recessed female finger-groove slots.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_edge_raw_arch --parallel 6 && ./build/element_edge_raw_arch && ../bash/publish-scene.sh --target element_edge_raw_arch

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
