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

std::shared_ptr<JointBeamElement> make_saddle_joint(
    const Element& carrier,
    const Element& butt,
    const Mesh& cut_carrier,
    const Mesh& cut_butt,
    const std::vector<Vector>& in_carrier,
    const std::vector<Vector>& in_butt,
    const std::string& name
) {
    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = name;
    joint->is_visible = false;
    joint->targets = {carrier.guid(), butt.guid()};
    joint->target_insertions = {in_carrier, in_butt};

    JointCutStep sa;
    sa.label = "A2";
    sa.target = 0;
    sa.removal = cut_carrier;

    JointCutStep sb;
    sb.label = "B2";
    sb.target = 1;
    sb.removal = cut_butt;

    joint->steps = {sa, sb};
    return joint;
}

} // namespace

/// Doubly curved Side-to-Top raw-wood nexorade shell generated from a synclastic 6x4 quad-mesh vault surface (Thesis Fig. 9.5, 9.6, 9.7, 9.8 & 9.21 middle-right).
int main() {

    WoodSession scene("element_edge_raw_side_top_nexorade");

    // Full-length 1.8 m scanned spruce logs (raw_log_0 & raw_log_1) so every 2-bay bar spans cleanly into both Side-to-Top pockets
    const std::array<std::string, 2> long_stocks = {"raw_log_0", "raw_log_1"};

    // 1. Doubly curved synclastic vault surface S(x, y) discretized into a 6x4 checkerboard quad mesh (Thesis Fig. 9.6 & Fig. 9.21 middle-right)
    constexpr int NU = 4;
    constexpr int NV = 6;
    const double cell_x = 430.0;
    const double cell_y = 430.0;
    const double half_span_x = 0.5 * NU * cell_x; // 860 mm (arch transverse span)
    const double half_span_y = 0.5 * NV * cell_y; // 1290 mm (vault longitudinal span along Y, matching Fig. 9.21 middle-right!)
    const double rise_x = 420.0;
    const double rise_y = 220.0;
    const double z_crown = 660.0;

    const auto surf_z = [&](double x, double y) -> double {
        const double ux = x / half_span_x;
        const double uy = y / half_span_y;
        return z_crown - rise_x * ux * ux - rise_y * uy * uy;
    };
    const auto surf_pt = [&](double x, double y) -> Point { return Point(x, y, surf_z(x, y)); };
    const auto surf_normal = [&](double x, double y) -> Vector {
        const double dzdx = -2.0 * rise_x * x / (half_span_x * half_span_x);
        const double dzdy = -2.0 * rise_y * y / (half_span_y * half_span_y);
        return Vector(-dzdx, -dzdy, 1.0).normalized();
    };
    const auto surf_tu = [&](double x) -> Vector {
        const double dzdx = -2.0 * rise_x * x / (half_span_x * half_span_x);
        return Vector(1.0, 0.0, dzdx).normalized();
    };
    const auto surf_tv = [&](double y) -> Vector {
        const double dzdy = -2.0 * rise_y * y / (half_span_y * half_span_y);
        return Vector(0.0, 1.0, dzdy).normalized();
    };
    const auto grid_x = [&](int i) -> double { return -half_span_x + i * cell_x; };
    const auto grid_y = [&](int j) -> double { return -half_span_y + j * cell_y; };

    const double sag_x = rise_x * (cell_x / half_span_x) * (cell_x / half_span_x);
    const double sag_y = rise_y * (cell_y / half_span_y) * (cell_y / half_span_y);
    const double lift_u = 0.5 * sag_x;
    const double lift_v = 0.5 * sag_y;

    const double ecc = 42.0;      // tangential pinwheel engagement offset around each node (Fig. 9.8 C)
    const double radius = 38.0;   // slender D = 76 mm spruce roundwood logs matching Fig. 9.21 middle-right
    const double boundary_ext = 82.0;

    const std::shared_ptr<TreeNode> u_group = scene.group_named("vault_u_nexors");
    const std::shared_ptr<TreeNode> v_group = scene.group_named("vault_v_nexors");
    const std::shared_ptr<TreeNode> joint_group = scene.group_named("side_to_top_joints");

    std::array<std::array<std::shared_ptr<EdgeRawElement>, NV + 1>, NU + 1> node_carrier{};
    std::array<std::array<Vector, NV + 1>, NU + 1> node_carrier_dir{};

    auto make_vault_nexor = [&](const Point& p0,
                                const Point& p1,
                                const Vector& n_mid,
                                bool extend_start,
                                bool extend_end,
                                size_t idx,
                                const std::string& name,
                                const std::shared_ptr<TreeNode>& group) {
        const Vector dir = (p1 - p0).normalized();
        const Vector e_side = n_mid.cross(dir).normalized();
        const Vector e_up = dir.cross(e_side).normalized();

        const Point a_cut = extend_start ? (p0 - dir * boundary_ext) : (p0 - dir * 10.0);
        const Point b_cut = extend_end ? (p1 + dir * boundary_ext) : (p1 + dir * 10.0);

        const std::shared_ptr<EdgeRawElement> bar = EdgeRawElement::from_stock(
            Line::from_points(a_cut - dir * 24.0, b_cut + dir * 24.0),
            radius,
            long_stocks[idx % 2],
            idx == 1 ? 105.0 : (20.0 + 43.0 * static_cast<double>(idx)),
            true,
            name
        );

        const Point chord_mid = Point::mid_point(p0, p1);
        // Top surfacing tangent to the curved shell + chamfered top ends hiding curvature shift (Thesis Fig. 9.5 B & Fig. 9.7 A)
        const double top_offset = 30.0;
        const Plane top_surf = Plane::from_point_normal(chord_mid + e_up * top_offset, e_up * -1.0);
        const Vector cham_a = (dir - e_up * 1.15).normalized();
        const Vector cham_b = (dir * -1.0 - e_up * 1.15).normalized();

        bar->cuts = {
            Plane::from_point_normal(a_cut, dir),
            Plane::from_point_normal(b_cut, dir * -1.0),
            top_surf,
            Plane::from_point_normal(a_cut + dir * 38.0 + e_up * top_offset, cham_a),
            Plane::from_point_normal(b_cut - dir * 38.0 + e_up * top_offset, cham_b),
        };
        scene.add(bar, group);
        return bar;
    };

    size_t bar_counter = 0;

    struct PendingJoint {
        int ci;
        int cj;
        std::shared_ptr<EdgeRawElement> butt_bar;
        Point meet_pt;
        Vector u_into_carrier;
        std::string tag;
    };
    std::vector<PendingJoint> pending_joints;

    // 2. U-Nexors at checkerboard nodes (i + j) % 2 == 1
    for (int j = 0; j <= NV; j++) {
        for (int i = 0; i <= NU; i++) {
            if ((i + j) % 2 != 1)
                continue;

            const int i0 = std::max(0, i - 1);
            const int i1 = std::min(NU, i + 1);
            const double x0 = grid_x(i0);
            const double x1 = grid_x(i1);
            const double y = grid_y(j);

            const Point base0 = surf_pt(x0, y) + Vector(0.0, 0.0, lift_u) +
                                (i0 < i ? surf_tv(y) * (-ecc) : Vector(0.0, 0.0, 0.0));
            const Point base1 = surf_pt(x1, y) + Vector(0.0, 0.0, lift_u) +
                                (i1 > i ? surf_tv(y) * (+ecc) : Vector(0.0, 0.0, 0.0));

            const double xm = grid_x(i);
            const std::shared_ptr<EdgeRawElement> u_bar = make_vault_nexor(
                base0,
                base1,
                surf_normal(xm, y),
                i0 == i,
                i1 == i,
                bar_counter++,
                fmt::format("nex_u_{}_{}", i, j),
                u_group
            );

            node_carrier[i][j] = u_bar;
            node_carrier_dir[i][j] = (base1 - base0).normalized();

            const Vector dir_u = (base1 - base0).normalized();
            if (i0 < i)
                pending_joints.push_back({i0, j, u_bar, base0, dir_u * -1.0, fmt::format("u_{}_{}_lo", i, j)});
            if (i1 > i)
                pending_joints.push_back({i1, j, u_bar, base1, dir_u, fmt::format("u_{}_{}_hi", i, j)});
        }
    }

    // 3. V-Nexors at checkerboard nodes (i + j) % 2 == 0
    for (int i = 0; i <= NU; i++) {
        for (int j = 0; j <= NV; j++) {
            if ((i + j) % 2 != 0)
                continue;

            const int j0 = std::max(0, j - 1);
            const int j1 = std::min(NV, j + 1);
            const double x = grid_x(i);
            const double y0 = grid_y(j0);
            const double y1 = grid_y(j1);

            const Point base0 = surf_pt(x, y0) + Vector(0.0, 0.0, lift_v) +
                                (j0 < j ? surf_tu(x) * (+ecc) : Vector(0.0, 0.0, 0.0));
            const Point base1 = surf_pt(x, y1) + Vector(0.0, 0.0, lift_v) +
                                (j1 > j ? surf_tu(x) * (-ecc) : Vector(0.0, 0.0, 0.0));

            const double ym = grid_y(j);
            const std::shared_ptr<EdgeRawElement> v_bar = make_vault_nexor(
                base0,
                base1,
                surf_normal(x, ym),
                j0 == j,
                j1 == j,
                bar_counter++,
                fmt::format("nex_v_{}_{}", i, j),
                v_group
            );

            node_carrier[i][j] = v_bar;
            node_carrier_dir[i][j] = (base1 - base0).normalized();

            const Vector dir_v = (base1 - base0).normalized();
            if (j0 < j)
                pending_joints.push_back({i, j0, v_bar, base0, dir_v * -1.0, fmt::format("v_{}_{}_lo", i, j)});
            if (j1 > j)
                pending_joints.push_back({i, j1, v_bar, base1, dir_v, fmt::format("v_{}_{}_hi", i, j)});
        }
    }

    // 4. Mill Side-to-Top flat saddle pockets + wooden dowels at all 58 reciprocal T-connections on the curved vault (Thesis Fig. 9.5 B, 9.7 C-F & 9.8 A-C)
    for (const PendingJoint& pj : pending_joints) {
        const std::shared_ptr<EdgeRawElement>& carrier = node_carrier[pj.ci][pj.cj];
        const Vector c_dir = node_carrier_dir[pj.ci][pj.cj];

        Vector raw_flank = (pj.u_into_carrier * -1.0) - c_dir * (pj.u_into_carrier * -1.0).dot(c_dir);
        const Vector h_flank = Vector(raw_flank[0], raw_flank[1], 0.0).normalized();
        const Vector ez = Vector::z_axis();
        const Vector h_along = ez.cross(h_flank).normalized();

        const Line c_chord = carrier->chord();
        const Vector c_u = (c_chord.end() - c_chord.start()).normalized();
        const Point c_axis_pt =
            c_chord.start() + c_u * (pj.meet_pt - c_chord.start()).dot(c_u);

        const double seat_depth = 25.0;
        const Point seat_plane_pt = c_axis_pt + h_flank * seat_depth;

        const Mesh cut_carrier = frame_box(
            seat_plane_pt + h_flank * 38.0,
            h_along,
            h_flank,
            ez,
            45.0,
            38.0,
            220.0
        );

        const Mesh butt_end_trim = frame_box(
            seat_plane_pt - h_flank * 39.0,
            h_along,
            h_flank,
            ez,
            88.0,
            40.0,
            220.0
        );
        const Mesh butt_cheek_lo = frame_box(
            seat_plane_pt + h_flank * 22.0 - h_along * 67.5,
            h_along,
            h_flank,
            ez,
            25.0,
            23.0,
            220.0
        );
        const Mesh butt_cheek_hi = frame_box(
            seat_plane_pt + h_flank * 22.0 + h_along * 67.5,
            h_along,
            h_flank,
            ez,
            25.0,
            23.0,
            220.0
        );
        const Mesh cut_butt = shells_side_by_side({butt_end_trim, butt_cheek_lo, butt_cheek_hi});

        const std::shared_ptr<JointBeamElement> st_joint = make_saddle_joint(
            *carrier,
            *pj.butt_bar,
            cut_carrier,
            cut_butt,
            {{0.0, 0.0, -1.0}, {0.0, 0.0, 1.0}},
            {{0.0, 0.0, -1.0}, {0.0, 0.0, 1.0}},
            "st_pocket_" + pj.tag
        );
        scene.add(st_joint, joint_group);
        scene.add_interaction(st_joint, carrier, st_joint->interaction(0));
        scene.add_interaction(st_joint, pj.butt_bar, st_joint->interaction(1));

        const Point d_mid =
            Point::mid_point(c_axis_pt, pj.meet_pt) + h_flank * 5.0;
        const Line dowel_axis = Line::from_points(d_mid - h_flank * 32.0, d_mid + h_flank * 40.0);
        const std::shared_ptr<JointPinElement> dowel =
            std::make_shared<JointPinElement>(dowel_axis, 5.5, 0.03);
        dowel->name = "st_dowel_" + pj.tag;
        scene.add(dowel, joint_group);

        Line bore_axis = dowel_axis;
        bore_axis.extend_equally(22.0);
        for (size_t m = 0; m < 2; m++) {
            const std::shared_ptr<EdgeRawElement>& target = m == 0 ? carrier : pj.butt_bar;
            const std::shared_ptr<JointElement> bore = JointElement::drill(bore_axis, 5.5);
            bore->name = fmt::format("st_bore_{}_{}", pj.tag, m);
            bore->is_visible = false;
            scene.add(bore, joint_group);
            scene.add_interaction(bore, target, bore->interaction(0));
        }
    }

    std::cout << scene << std::endl;
    scene.pb_dump(pb_path("live"));
    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
Doubly curved Side-to-Top raw-wood nexorade shell generated from a synclastic 4x6 quad-mesh vault surface (Thesis Fig. 9.5, 9.6, 9.7, 9.8 and 9.21 middle-right): thirty-five 3D-scanned spruce roundwood logs follow checkerboard translational Nexor axes around reciprocal engagement windows, profiled tangent to the curved shell on top with chamfered ends and joined at fifty-eight Side-to-Top saddle pockets with axial wooden dowels.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_edge_raw_side_top_nexorade --parallel 6 && ./build/element_edge_raw_side_top_nexorade && ../bash/publish-scene.sh --target element_edge_raw_side_top_nexorade

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
