#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace {

double sphere_z(double r_sphere, double x, double y, double z_center) {
    const double r2 = x * x + y * y;
    const double inside = std::max(0.0, r_sphere * r_sphere - r2);
    return std::sqrt(inside) + z_center;
}

Point sphere_pt(double r_sphere, double r_xy, double angle, double z_center) {
    const double x = r_xy * std::cos(angle);
    const double y = r_xy * std::sin(angle);
    return Point(x, y, sphere_z(r_sphere, x, y, z_center));
}

} // namespace

/// Spatial reciprocal raw-wood shells: spherical tri-hexagonal geodesic dome on three arched foundation curbs (Thesis Fig. 5.62 A1-A2) and wide flared hyperboloid reciprocal funnel (Fig. 9.21 bottom-left).
int main() {

    WoodSession scene("element_edge_raw_dome");

    Settings conical_settings = scene.settings;
    conical_settings.joint_parameters[10] = 0.50;
    conical_settings.joint_parameters[11] = JointPlateElement::cross_half_lap_id(CrossDrills::one);

    // 1. Left: Spherical tri-hexagonal reciprocal geodesic dome springing from three curved foundation curbs (Thesis Fig. 5.62 A1-A2)
    const std::shared_ptr<TreeNode> dome_group = scene.group_named("trihexagonal_reciprocal_dome");
    const double z_center = -680.0;
    const Point sphere_c(0.0, 0.0, z_center);

    for (int k = 0; k < 3; k++) {
        const double ak = Tolerance::TWO_PI * static_cast<double>(k) / 3.0 - 0.52;
        std::vector<Point> arc_outer;
        std::vector<Point> arc_inner;
        const int n_arc = 10;
        for (int s = 0; s <= n_arc; s++) {
            const double a = ak - 0.36 + 0.72 * static_cast<double>(s) / n_arc;
            arc_outer.emplace_back(1240.0 * std::cos(a), 1240.0 * std::sin(a), 0.0);
            arc_inner.emplace_back(1000.0 * std::cos(a), 1000.0 * std::sin(a), 0.0);
        }
        std::vector<Point> ring = arc_outer;
        for (int s = n_arc; s >= 0; s--)
            ring.push_back(arc_inner[static_cast<size_t>(s)]);
        ring.push_back(ring.front());
        const Polyline loop(ring);
        const std::shared_ptr<FacePlanarElement> curb = std::make_shared<FacePlanarElement>(
            loop, loop.translated(Vector(0.0, 0.0, 72.0)), fmt::format("dome_curb_{}", k)
        );
        scene.add(curb, dome_group);
    }

    auto make_dome_log = [&](const Point& p0,
                             const Point& p1,
                             double radius,
                             double roll,
                             bool flat_both_feet,
                             const std::string& name) {
        const Vector dir = (p1 - p0).normalized();
        const std::shared_ptr<EdgeRawElement> log = EdgeRawElement::from_stock(
            Line::from_points(p0 - dir * 24.0, p1 + dir * 24.0),
            radius,
            "raw_log_0",
            roll,
            true,
            name
        );
        if (flat_both_feet) {
            log->cuts = {
                Plane::from_point_normal(p0, (dir + Vector(0.0, 0.0, 0.9)).normalized()),
                Plane::from_point_normal(p1, (dir * -1.0 + Vector(0.0, 0.0, 0.9)).normalized()),
            };
        } else {
            log->cuts = {
                Plane::from_point_normal(p0, dir),
                Plane::from_point_normal(p1, dir * -1.0),
            };
        }
        scene.add(log, dome_group);
        return log;
    };

    std::vector<std::shared_ptr<EdgeRawElement>> shell_arch;
    std::vector<std::shared_ptr<EdgeRawElement>> shell_brace;
    std::vector<std::shared_ptr<EdgeRawElement>> shell_rib_lo;
    std::vector<std::shared_ptr<EdgeRawElement>> shell_rib_hi;
    std::vector<std::shared_ptr<EdgeRawElement>> shell_crown;

    const double R_arch = 1360.0;
    const double R_brace = 1434.0;
    const double R_rib_lo = 1508.0;
    const double R_rib_hi = 1578.0;

    // Shell 1a: Three continuous curb-to-curb arch logs spanning each open doorway between adjacent foundation curbs
    for (int k = 0; k < 3; k++) {
        const double ak = Tolerance::TWO_PI * static_cast<double>(k) / 3.0 - 0.52;
        const double ak_next = Tolerance::TWO_PI * static_cast<double>(k + 1) / 3.0 - 0.52;
        const Point p0 = sphere_pt(R_arch, 1125.0, ak + 0.24, z_center);
        const Point p1 = sphere_pt(R_arch, 1125.0, ak_next - 0.24, z_center);
        shell_arch.push_back(
            make_dome_log(p0, p1, 64.0, 20.0 + 65.0 * k, true, fmt::format("dome_arch_{}", k))
        );
    }

    // Shell 1b: Three tangential corner braces bridging across each curb's two springing arch ribs to complete a closed 6-node base ring
    for (int k = 0; k < 3; k++) {
        const double ak = Tolerance::TWO_PI * static_cast<double>(k) / 3.0 - 0.52;
        const Point p0 = sphere_pt(R_brace, 1020.0, ak - 0.56, z_center);
        const Point p1 = sphere_pt(R_brace, 1020.0, ak + 0.56, z_center);
        shell_brace.push_back(
            make_dome_log(p0, p1, 64.0, 48.0 + 65.0 * k, false, fmt::format("dome_brace_{}", k))
        );
    }

    // Shell 2: Six geodesic ribs rising from the base ring up to the crown pinwheel (alternating lo/hi shells so neighbors cross cleanly)
    const std::array<double, 6> rib_rolls = {30.0, 72.0, 114.0, 156.0, 198.0, 240.0};
    for (int j = 0; j < 6; j++) {
        const double bj = Tolerance::TWO_PI * static_cast<double>(j) / 6.0 - 0.52;
        const bool hi = (j % 2) == 1;
        const double R_j = hi ? R_rib_hi : R_rib_lo;
        const double dir_sign = hi ? -1.0 : 1.0;
        const double r_foot = hi ? 915.0 : 1025.0;
        const Point p0 = sphere_pt(R_j, r_foot, bj, z_center);
        const Point p1 = sphere_pt(R_j, 235.0, bj + 0.78 * dir_sign, z_center);
        const auto rib = make_dome_log(
            p0, p1, 62.0, rib_rolls[static_cast<size_t>(j)], false, fmt::format("dome_rib_{}", j)
        );
        if (hi)
            shell_rib_hi.push_back(rib);
        else
            shell_rib_lo.push_back(rib);
    }

    // Shell 3: Three reciprocal crown pinwheel bars at the spherical apex (Thesis Fig. 5.62 A1), DAG heights 2 > 1 > 0
    const double r_tri = 215.0;
    std::array<Point, 3> v_xy;
    for (int c = 0; c < 3; c++) {
        const double av = Tolerance::TWO_PI * static_cast<double>(c) / 3.0 + 0.36;
        v_xy[static_cast<size_t>(c)] = Point(r_tri * std::cos(av), r_tri * std::sin(av), 0.0);
    }
    const double z_crown_base = sphere_z(R_rib_hi + 72.0, r_tri, 0.0, z_center);
    struct CrownBar {
        Point va;
        Point vb;
        double za;
        double zb;
        double roll;
    };
    const std::array<CrownBar, 3> crown_specs = {{
        {v_xy[0], v_xy[2], z_crown_base, z_crown_base, 38.0},
        {v_xy[0], v_xy[1], z_crown_base + 66.0, z_crown_base + 8.0, 132.0},
        {v_xy[2], v_xy[1], z_crown_base + 66.0, z_crown_base + 74.0, 224.0},
    }};
    for (size_t c = 0; c < 3; c++) {
        const Point pa(crown_specs[c].va[0], crown_specs[c].va[1], crown_specs[c].za);
        const Point pb(crown_specs[c].vb[0], crown_specs[c].vb[1], crown_specs[c].zb);
        const Vector dir = (pb - pa).normalized();
        shell_crown.push_back(make_dome_log(
            pa - dir * 255.0,
            pb + dir * 255.0,
            62.0,
            crown_specs[c].roll,
            false,
            fmt::format("dome_crown_{}", c)
        ));
    }

    auto dome_radial_dir = [&](const std::shared_ptr<EdgeRawElement>& elem) {
        return (elem->chord().point_at(0.5) - sphere_c).normalized();
    };

    auto connect_dome_conical = [&](const std::shared_ptr<EdgeRawElement>& upper,
                                    const std::shared_ptr<EdgeRawElement>& lower,
                                    const std::string& tag) {
        double tu = 0.0;
        double tl = 0.0;
        if (!Intersection::line_line_parameters(
                upper->chord(), lower->chord(), tu, tl, 0.0, false, false
            ))
            return;
        if (tu < 0.04 || tu > 0.96 || tl < 0.04 || tl > 0.96)
            return;
        const Point pu = upper->chord().point_at(tu);
        const Point pl = lower->chord().point_at(tl);
        if (Point::distance(pu, pl) > 128.0)
            return;
        if ((pu - sphere_c).magnitude() <= (pl - sphere_c).magnitude())
            return;

        const Vector c_dir = (pu - pl).normalized();
        const Vector u_rad = dome_radial_dir(upper);
        const Vector l_rad = dome_radial_dir(lower);
        const InteractionContactAxis contact(
            Line::from_points(pu, pl),
            tu,
            tl,
            0,
            0,
            0,
            0
        );
        const std::shared_ptr<JointBeamElement> conical = JointBeamElement::from_contact(
            *upper, *lower, contact, 255.0, 0.91, 1, conical_settings
        );
        conical->name = "conical_" + tag;
        conical->line_radius = 7.0;
        conical->target_insertions = {{u_rad * -1.0, {0.0, 0.0, -1.0}}, {l_rad * -1.0, u_rad, {0.0, 0.0, 1.0}}};
        scene.add(conical, dome_group);
        scene.add_interaction(conical, upper, conical->interaction(0));
        scene.add_interaction(conical, lower, conical->interaction(1));

        const Line pin_axis = Line::from_points(pl - c_dir * 22.0, pu + c_dir * 22.0);
        const std::shared_ptr<JointPinElement> pin =
            std::make_shared<JointPinElement>(pin_axis, 7.0, 0.03);
        pin->name = "pin_" + tag;
        scene.add(pin, dome_group);
    };

    for (size_t b = 0; b < shell_brace.size(); b++) {
        for (size_t a = 0; a < shell_arch.size(); a++)
            connect_dome_conical(shell_brace[b], shell_arch[a], fmt::format("br{}_ar{}", b, a));
    }
    for (size_t l = 0; l < shell_rib_lo.size(); l++) {
        for (size_t a = 0; a < shell_arch.size(); a++)
            connect_dome_conical(shell_rib_lo[l], shell_arch[a], fmt::format("rl{}_ar{}", l, a));
        for (size_t b = 0; b < shell_brace.size(); b++)
            connect_dome_conical(shell_rib_lo[l], shell_brace[b], fmt::format("rl{}_br{}", l, b));
    }
    for (size_t h = 0; h < shell_rib_hi.size(); h++) {
        for (size_t a = 0; a < shell_arch.size(); a++)
            connect_dome_conical(shell_rib_hi[h], shell_arch[a], fmt::format("rh{}_ar{}", h, a));
        for (size_t b = 0; b < shell_brace.size(); b++)
            connect_dome_conical(shell_rib_hi[h], shell_brace[b], fmt::format("rh{}_br{}", h, b));
        for (size_t l = 0; l < shell_rib_lo.size(); l++)
            connect_dome_conical(shell_rib_hi[h], shell_rib_lo[l], fmt::format("rh{}_rl{}", h, l));
    }
    for (size_t c = 0; c < shell_crown.size(); c++) {
        for (size_t l = 0; l < shell_rib_lo.size(); l++)
            connect_dome_conical(shell_crown[c], shell_rib_lo[l], fmt::format("cr{}_rl{}", c, l));
        for (size_t h = 0; h < shell_rib_hi.size(); h++)
            connect_dome_conical(shell_crown[c], shell_rib_hi[h], fmt::format("cr{}_rh{}", c, h));
    }
    connect_dome_conical(shell_crown[1], shell_crown[0], "c1_c0");
    connect_dome_conical(shell_crown[2], shell_crown[0], "c2_c0");
    connect_dome_conical(shell_crown[2], shell_crown[1], "c2_c1");

    // 2. Right: Wide flared 16-log hyperboloid reciprocal funnel (Thesis Fig. 9.21 bottom-left)
    const std::shared_ptr<TreeNode> tower_group = scene.group_named("hyperboloid_funnel_tower");
    const Vector shift(2020.0, 2020.0, 0.0);
    const int n_gen = 8;
    const double twist = 0.72;
    Settings tower_conical_settings = conical_settings;
    tower_conical_settings.joint_parameters[10] = 0.48;
    std::vector<std::shared_ptr<EdgeRawElement>> inner_gen;
    std::vector<std::shared_ptr<EdgeRawElement>> outer_gen;

    const std::array<double, 8> inner_rolls = {20.0, 52.0, 88.0, 124.0, 158.0, 196.0, 232.0, 268.0};
    const std::array<double, 8> outer_rolls = {15.0, 48.0, 82.0, 142.0, 176.0, 210.0, 244.0, 280.0};

    for (int i = 0; i < n_gen; i++) {
        const double a0 = Tolerance::TWO_PI * static_cast<double>(i) / n_gen;
        const Point b_in = Point(400.0 * std::cos(a0), 400.0 * std::sin(a0), 35.0) + shift;
        const Point t_in =
            Point(720.0 * std::cos(a0 + twist), 720.0 * std::sin(a0 + twist), 960.0) + shift;
        const Vector d_in = (t_in - b_in).normalized();
        const std::shared_ptr<EdgeRawElement> in_log = EdgeRawElement::from_stock(
            Line::from_points(b_in - d_in * 25.0, t_in + d_in * 25.0),
            72.0,
            "raw_log_0",
            inner_rolls[static_cast<size_t>(i)],
            true,
            fmt::format("tower_inner_{}", i)
        );
        in_log->cuts = {
            Plane::from_point_normal(b_in, {0.0, 0.0, 1.0}),
            Plane::from_point_normal(t_in, d_in * -1.0),
        };
        scene.add(in_log, tower_group);
        inner_gen.push_back(in_log);
    }

    for (int j = 0; j < n_gen; j++) {
        const double b0 = Tolerance::TWO_PI * static_cast<double>(j) / n_gen + 0.28;
        const Point b_out = Point(520.0 * std::cos(b0), 520.0 * std::sin(b0), 35.0) + shift;
        const Point t_out =
            Point(840.0 * std::cos(b0 - twist), 840.0 * std::sin(b0 - twist), 960.0) + shift;
        const Vector d_out = (t_out - b_out).normalized();
        const std::shared_ptr<EdgeRawElement> out_log = EdgeRawElement::from_stock(
            Line::from_points(b_out - d_out * 25.0, t_out + d_out * 25.0),
            72.0,
            "raw_log_0",
            outer_rolls[static_cast<size_t>(j)],
            true,
            fmt::format("tower_outer_{}", j)
        );
        out_log->cuts = {
            Plane::from_point_normal(b_out, {0.0, 0.0, 1.0}),
            Plane::from_point_normal(t_out, d_out * -1.0),
        };
        scene.add(out_log, tower_group);
        outer_gen.push_back(out_log);
    }

    // Compute exact bisector of the contact normals on each outer and inner generator
    std::vector<Vector> inner_bis(static_cast<size_t>(n_gen), Vector(0.0, 0.0, 0.0));
    std::vector<Vector> outer_bis(static_cast<size_t>(n_gen), Vector(0.0, 0.0, 0.0));
    for (int j = 0; j < n_gen; j++) {
        for (int i = 0; i < n_gen; i++) {
            double ti = 0.0;
            double tj = 0.0;
            if (!Intersection::line_line_parameters(
                    inner_gen[static_cast<size_t>(i)]->chord(),
                    outer_gen[static_cast<size_t>(j)]->chord(),
                    ti,
                    tj,
                    0.0,
                    false,
                    false
                ))
                continue;
            if (ti < 0.08 || ti > 0.92 || tj < 0.08 || tj > 0.92)
                continue;
            const Point pi = inner_gen[static_cast<size_t>(i)]->chord().point_at(ti);
            const Point pj = outer_gen[static_cast<size_t>(j)]->chord().point_at(tj);
            if (Point::distance(pi, pj) > 136.0)
                continue;
            const Vector cd = (pj - pi).normalized();
            outer_bis[static_cast<size_t>(j)] = outer_bis[static_cast<size_t>(j)] + cd;
            inner_bis[static_cast<size_t>(i)] = inner_bis[static_cast<size_t>(i)] + cd;
        }
    }
    for (int k = 0; k < n_gen; k++) {
        outer_bis[static_cast<size_t>(k)] = outer_bis[static_cast<size_t>(k)].normalized();
        inner_bis[static_cast<size_t>(k)] = inner_bis[static_cast<size_t>(k)].normalized();
    }

    for (int j = 0; j < n_gen; j++) {
        const Vector out_dir = outer_bis[static_cast<size_t>(j)];
        for (int i = 0; i < n_gen; i++) {
            double ti = 0.0;
            double tj = 0.0;
            if (!Intersection::line_line_parameters(
                    inner_gen[static_cast<size_t>(i)]->chord(),
                    outer_gen[static_cast<size_t>(j)]->chord(),
                    ti,
                    tj,
                    0.0,
                    false,
                    false
                ))
                continue;
            if (ti < 0.08 || ti > 0.92 || tj < 0.08 || tj > 0.92)
                continue;
            const Point pi = inner_gen[static_cast<size_t>(i)]->chord().point_at(ti);
            const Point pj = outer_gen[static_cast<size_t>(j)]->chord().point_at(tj);
            const double sep = Point::distance(pi, pj);
            if (sep > 136.0)
                continue;

            const Vector c_dir = (pj - pi).normalized();
            const InteractionContactAxis contact(
                Line::from_points(pj, pi),
                tj,
                ti,
                0,
                0,
                0,
                0
            );
            const std::shared_ptr<JointBeamElement> conical = JointBeamElement::from_contact(
                *outer_gen[static_cast<size_t>(j)],
                *inner_gen[static_cast<size_t>(i)],
                contact,
                275.0,
                0.91,
                1,
                tower_conical_settings
            );
            conical->name = fmt::format("tower_conical_{}_{}", i, j);
            conical->line_radius = 7.5;
            conical->target_insertions = {
                {out_dir * -1.0}, {inner_bis[static_cast<size_t>(i)] * -1.0, out_dir}
            };
            scene.add(conical, tower_group);
            scene.add_interaction(conical, outer_gen[static_cast<size_t>(j)], conical->interaction(0));
            scene.add_interaction(conical, inner_gen[static_cast<size_t>(i)], conical->interaction(1));

            const Line pin_axis = Line::from_points(pi - c_dir * 22.0, pj + c_dir * 22.0);
            const std::shared_ptr<JointPinElement> pin =
                std::make_shared<JointPinElement>(pin_axis, 7.5, 0.03);
            pin->name = fmt::format("tower_pin_{}_{}", i, j);
            scene.add(pin, tower_group);
        }
    }

    std::cout << scene << std::endl;
    scene.pb_dump(pb_path("live"));
    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
Spatial reciprocal raw-wood shells (Thesis Fig. 5.62 A1-A2 and Fig. 9.21 bottom-left): a spherical tri-hexagonal reciprocal geodesic dome springing from three arched foundation curbs around a three-bar crown pinwheel (left) beside a wide flared fourteen-log hyperboloid reciprocal funnel (right), joined at every eccentric crossing by 6-cut conical cross-laps and flush radial wooden pins.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_edge_raw_dome --parallel 6 && ./build/element_edge_raw_dome && ../bash/publish-scene.sh --target element_edge_raw_dome

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
