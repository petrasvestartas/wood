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

Mesh convex_prism(
    const Point& origin,
    const Vector& e1,
    const Vector& e2,
    const Vector& e_ext,
    const std::vector<std::pair<double, double>>& uv,
    double h_ext
) {
    std::vector<Point> corners;
    corners.reserve(uv.size() * 2);
    for (const auto& [u, v] : uv) {
        corners.push_back(origin + e1 * u + e2 * v - e_ext * h_ext);
        corners.push_back(origin + e1 * u + e2 * v + e_ext * h_ext);
    }
    return solid_hull(corners);
}

/// Closed multi-shell cutter for one side of a round-wood tenon: rectangular tenon cheek + flat bearing shoulder + 45-degree chamfered cut (Thesis Fig. 5.41 D & Fig. 5.44).
Mesh chamfered_tenon_side_cutter(
    const Point& p_seat,
    const Vector& u_in,
    const Vector& e_rad,
    const Vector& e_ext,
    double tenon_len,
    double th,
    double sh,
    double cham,
    double h_ext
) {
    const double u_hi = tenon_len + 28.0;
    const double u_lo = -0.4;
    const double v_max = 98.0;

    const Mesh box_tenon = frame_box(
        p_seat + u_in * (0.5 * (u_lo + u_hi)) + e_rad * (0.5 * (th + v_max)),
        u_in,
        e_rad,
        e_ext,
        0.5 * (u_hi - u_lo),
        0.5 * (v_max - th),
        h_ext
    );

    const Mesh hull_chamfer = convex_prism(
        p_seat,
        u_in,
        e_rad,
        e_ext,
        {
            {u_lo, sh},
            {14.0, sh},
            {14.0, v_max},
            {-cham, v_max},
            {-cham, sh + cham},
        },
        h_ext
    );

    return shells_side_by_side({box_tenon, hull_chamfer});
}

/// Compact 45-degree flared saddle cutter on a roundwood trunk (single convex hull, zero long trough).
Mesh chamfered_saddle_cutter(
    const Point& origin,
    const Vector& e_along,
    const Vector& e_out,
    const Vector& e_cross,
    double h_flat,
    double depth_out,
    double h_cross
) {
    return convex_prism(
        origin,
        e_along,
        e_out,
        e_cross,
        {
            {-h_flat, 0.0},
            {h_flat, 0.0},
            {h_flat + depth_out, depth_out},
            {-h_flat - depth_out, depth_out},
        },
        h_cross
    );
}

void subtract_solid(
    WoodSession& scene,
    const std::shared_ptr<Element>& target,
    const Mesh& cutter,
    const Vector& way_in,
    const std::string& name,
    const std::shared_ptr<TreeNode>& group
) {
    const std::shared_ptr<JointElement> cut =
        std::make_shared<JointElement>(cutter, SolidOperation::subtract);
    cut->name = name;
    cut->is_visible = false;
    cut->target_insertions = {{way_in}};
    scene.add(cut, group);
    scene.add_interaction(cut, target, cut->interaction(0));
}

} // namespace

/// The four Joinery Solver connection configurations on 3D-scanned spruce trunks (Thesis Fig. 5.3 A-D, Fig. 5.41 D, Fig. 5.42 & Fig. 5.44): Side-Side, Top-Side chamfered tenon-mortise, Cross conical lap, and Top-Top.
int main() {

    WoodSession scene("element_edge_raw_joints");

    // A. Side-Side (Thesis Fig. 5.3 A): staggered parallel raw logs surfaced along their shared overlap and interlocked by a vertical-drop cog
    {
        const std::shared_ptr<TreeNode> ss_group = scene.group_named("a_side_side");
        const Vector s(-840.0, -840.0, 0.0);
        const std::shared_ptr<EdgeRawElement> ss_left = EdgeRawElement::from_stock(
            Line::from_points(Point(-360.0, -44.0, 68.0) + s, Point(165.0, -44.0, 68.0) + s),
            54.0,
            "raw_log_2",
            20.0,
            true,
            "ss_left"
        );
        ss_left->cuts = {
            Plane::from_point_normal(Point(-340.0, -44.0, 68.0) + s, {1.0, 0.0, 0.0}),
            Plane::from_point_normal(Point(145.0, -44.0, 68.0) + s, {-1.0, 0.0, 0.0}),
        };

        const std::shared_ptr<EdgeRawElement> ss_right = EdgeRawElement::from_stock(
            Line::from_points(Point(-165.0, 44.0, 68.0) + s, Point(360.0, 44.0, 68.0) + s),
            54.0,
            "raw_log_3",
            110.0,
            true,
            "ss_right"
        );
        ss_right->cuts = {
            Plane::from_point_normal(Point(-145.0, 44.0, 68.0) + s, {1.0, 0.0, 0.0}),
            Plane::from_point_normal(Point(340.0, 44.0, 68.0) + s, {-1.0, 0.0, 0.0}),
        };
        scene.add(ss_left, ss_group);
        scene.add(ss_right, ss_group);

        const Mesh left_cheek_a = frame_box(
            Point(-98.0, 22.0 - 0.3, 68.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 56.0, 22.0, 84.0
        );
        const Mesh left_cheek_b = frame_box(
            Point(98.0, 22.0 - 0.3, 68.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 56.0, 22.0, 84.0
        );
        const Mesh left_cog_tip = frame_box(
            Point(0.0, 35.5, 68.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 44.0, 22.0, 86.0
        );
        subtract_solid(
            scene,
            ss_left,
            shells_side_by_side({left_cheek_a, left_cheek_b, left_cog_tip}),
            Vector(0.0, 0.0, 1.0),
            "ss_left_profile",
            ss_group
        );

        const Mesh right_cheek = frame_box(
            Point(0.0, -22.0 + 0.3, 68.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 154.0, 22.0, 85.0
        );
        const Mesh right_pocket = frame_box(
            Point(0.0, 0.0, 50.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 43.2, 14.5, 62.0
        );

        const std::shared_ptr<JointBeamElement> ss_joint = std::make_shared<JointBeamElement>();
        ss_joint->name = "ss_side_joint";
        ss_joint->is_visible = false;
        ss_joint->targets = {ss_left->guid(), ss_right->guid()};
        ss_joint->target_insertions = {{{0.0, 0.0, 1.0}}, {{0.0, 0.0, -1.0}}};

        JointCutStep sa;
        sa.label = "A2";
        sa.target = 0;
        sa.removal = frame_box(
            Point(0.0, 7.0, 126.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 45.0, 16.0, 16.0
        );

        JointCutStep sb;
        sb.label = "B2";
        sb.target = 1;
        sb.removal = shells_side_by_side({right_cheek, right_pocket});

        ss_joint->steps = {sa, sb};
        scene.add(ss_joint, ss_group);
        scene.add_interaction(ss_joint, ss_left, ss_joint->interaction(0));
        scene.add_interaction(ss_joint, ss_right, ss_joint->interaction(1));
    }

    // B. Top-Side (Thesis Fig. 5.3 B, Fig. 5.41 D, Fig. 5.42 & Fig. 5.44): round-wood tenon-mortise T-joint with four chamfered cuts
    {
        const std::shared_ptr<TreeNode> tm_group = scene.group_named("b_top_side_chamfered");
        const Vector s(-280.0, -280.0, 0.0);
        const std::shared_ptr<EdgeRawElement> tm_carrier = EdgeRawElement::from_stock(
            Line::from_points(Point(-330.0, 0.0, 64.0) + s, Point(330.0, 0.0, 64.0) + s),
            54.0,
            "raw_log_0",
            165.0,
            true,
            "tm_carrier"
        );
        tm_carrier->cuts = {
            Plane::from_point_normal(Point(-310.0, 0.0, 64.0) + s, {1.0, 0.0, 0.0}),
            Plane::from_point_normal(Point(310.0, 0.0, 64.0) + s, {-1.0, 0.0, 0.0}),
        };

        const Point p_top = Point(-130.0, 0.0, 445.0) + s;
        const Point p_seat = Point(22.0, 0.0, 106.0) + s;
        const Vector u_in = (p_seat - p_top).normalized();
        const Vector ey = Vector::y_axis();
        const Vector ew = ey.cross(u_in).normalized();

        const double tenon_len = 46.0;
        const double thy = 15.5;
        const double thw = 19.5;
        const double shy = 25.0;
        const double shw = 29.0;
        const double cham = 52.0;

        const std::shared_ptr<EdgeRawElement> tm_strut = EdgeRawElement::from_stock(
            Line::from_points(p_top - u_in * 25.0, p_seat + u_in * (tenon_len + 25.0)),
            52.0,
            "raw_log_2",
            35.0,
            true,
            "tm_strut"
        );
        tm_strut->cuts = {
            Plane::from_point_normal(p_top, u_in),
            Plane::from_point_normal(p_seat + u_in * tenon_len, u_in * -1.0),
        };
        scene.add(tm_carrier, tm_group);
        scene.add(tm_strut, tm_group);

        for (int sign : {-1, 1}) {
            const Mesh cut_y = chamfered_tenon_side_cutter(
                p_seat, u_in, ey * static_cast<double>(sign), ew, tenon_len, thy, shy, cham, 88.0
            );
            subtract_solid(
                scene,
                tm_strut,
                cut_y,
                u_in,
                fmt::format("tm_chamfer_y_{}", sign < 0 ? "n" : "p"),
                tm_group
            );
        }

        const Mesh cut_pw =
            chamfered_tenon_side_cutter(p_seat, u_in, ew, ey, tenon_len, thw, shw, cham, 88.0);
        subtract_solid(scene, tm_strut, cut_pw, u_in, "tm_chamfer_pw", tm_group);

        const Mesh cut_nw =
            chamfered_tenon_side_cutter(p_seat, u_in, ew * -1.0, ey, tenon_len, thw, shw, cham, 88.0);

        const Mesh carrier_seat =
            chamfered_saddle_cutter(p_seat, ew, u_in * -1.0, ey, shw + 2.0, 36.0, shy + 16.0);
        const Mesh carrier_mortise = frame_box(
            p_seat + u_in * (0.5 * tenon_len - 2.0),
            u_in,
            ey,
            ew,
            0.5 * tenon_len + 4.0,
            thy + 1.0,
            thw + 1.0
        );

        const std::shared_ptr<JointBeamElement> tm_joint = std::make_shared<JointBeamElement>();
        tm_joint->name = "tm_chamfered_joint";
        tm_joint->is_visible = false;
        tm_joint->targets = {tm_carrier->guid(), tm_strut->guid()};
        tm_joint->target_insertions = {{u_in * -1.0}, {u_in}};

        JointCutStep tm_a;
        tm_a.label = "A2";
        tm_a.target = 0;
        tm_a.removal = shells_side_by_side({carrier_seat, carrier_mortise});

        JointCutStep tm_b;
        tm_b.label = "B2";
        tm_b.target = 1;
        tm_b.removal = cut_nw;

        tm_joint->steps = {tm_a, tm_b};
        scene.add(tm_joint, tm_group);
        scene.add_interaction(tm_joint, tm_carrier, tm_joint->interaction(0));
        scene.add_interaction(tm_joint, tm_strut, tm_joint->interaction(1));

        const Point pin_c = p_seat + u_in * 24.0;
        const Line tm_pin_axis = Line::from_points(pin_c - ey * 48.0, pin_c + ey * 48.0);
        const std::shared_ptr<JointPinElement> tm_pin =
            std::make_shared<JointPinElement>(tm_pin_axis, 7.5, 0.03);
        tm_pin->name = "tm_pin";
        scene.add(tm_pin, tm_group);

        Line tm_bore_axis = tm_pin_axis;
        tm_bore_axis.extend_equally(30.0);
        for (size_t m = 0; m < 2; m++) {
            const std::shared_ptr<EdgeRawElement>& member = m == 0 ? tm_carrier : tm_strut;
            const std::shared_ptr<JointElement> bore = JointElement::drill(tm_bore_axis, 7.5);
            bore->name = fmt::format("tm_bore_{}", m);
            bore->is_visible = false;
            scene.add(bore, tm_group);
            scene.add_interaction(bore, member, bore->interaction(0));
        }
    }

    // C. Cross (Thesis Fig. 5.3 C & Fig. 5.55 B): eccentric 6-cut extended conical cross-lap at 60 degrees
    {
        const std::shared_ptr<TreeNode> cr_group = scene.group_named("c_cross_conical");
        const Vector s(280.0, 280.0, 0.0);
        const std::shared_ptr<EdgeRawElement> cr_lower = EdgeRawElement::from_stock(
            Line::from_points(Point(-310.0, 178.0, 62.0) + s, Point(310.0, -178.0, 62.0) + s),
            64.0,
            "raw_log_0",
            0.0,
            true,
            "cr_lower"
        );
        cr_lower->cuts = {
            Plane::from_point_normal(Point(-295.0, 170.0, 62.0) + s, Vector(310.0, -178.0, 0.0).normalized()),
            Plane::from_point_normal(Point(295.0, -170.0, 62.0) + s, Vector(-310.0, 178.0, 0.0).normalized()),
        };
        const std::shared_ptr<EdgeRawElement> cr_upper = EdgeRawElement::from_stock(
            Line::from_points(Point(-310.0, -178.0, 118.0) + s, Point(310.0, 178.0, 118.0) + s),
            64.0,
            "raw_log_2",
            25.0,
            true,
            "cr_upper"
        );
        cr_upper->cuts = {
            Plane::from_point_normal(Point(-295.0, -170.0, 118.0) + s, Vector(310.0, 178.0, 0.0).normalized()),
            Plane::from_point_normal(Point(295.0, 170.0, 118.0) + s, Vector(-310.0, -178.0, 0.0).normalized()),
        };
        scene.add(cr_lower, cr_group);
        scene.add(cr_upper, cr_group);

        Settings cr_settings = scene.settings;
        cr_settings.joint_parameters[10] = 0.68;
        cr_settings.joint_parameters[11] = JointPlateElement::cross_half_lap_id(CrossDrills::one);
        const InteractionContactAxis cr_contact(
            Line::from_points(Point(0.0, 0.0, 62.0) + s, Point(0.0, 0.0, 118.0) + s), 0.5, 0.5, 0, 0, 0, 0
        );
        const std::shared_ptr<JointBeamElement> cr_joint = JointBeamElement::from_contact(
            *cr_lower, *cr_upper, cr_contact, 285.0, 0.91, 1, cr_settings
        );
        cr_joint->name = "cr_conical_joint";
        cr_joint->line_radius = 8.5;
        cr_joint->target_insertions = {{{0.0, 0.0, 1.0}}, {{0.0, 0.0, -1.0}}};
        scene.add(cr_joint, cr_group);
        scene.add_interaction(cr_joint, cr_lower, cr_joint->interaction(0));
        scene.add_interaction(cr_joint, cr_upper, cr_joint->interaction(1));

        const std::shared_ptr<JointPinElement> cr_pin = std::make_shared<JointPinElement>(
            Line::from_points(Point(0.0, 0.0, 18.0) + s, Point(0.0, 0.0, 162.0) + s), 8.5, 0.03
        );
        cr_pin->name = "cr_pin";
        scene.add(cr_pin, cr_group);
    }

    // D. Top-Top (Thesis Fig. 5.3 D): two obliquely crossed overlapping raw logs on a chamfered saddle with four vertical dowels
    {
        const std::shared_ptr<TreeNode> tt_group = scene.group_named("d_top_top_dowels");
        const Vector s(840.0, 840.0, 0.0);
        const Vector dir_lo = Vector(350.0, -125.0, 0.0).normalized();
        const Vector dir_hi = Vector(310.0, 195.0, 0.0).normalized();
        const std::shared_ptr<EdgeRawElement> lap_lower = EdgeRawElement::from_stock(
            Line::from_points(Point(0.0, 0.0, 62.0) + s - dir_lo * 340.0, Point(0.0, 0.0, 62.0) + s + dir_lo * 340.0),
            56.0,
            "raw_log_3",
            20.0,
            true,
            "lap_lower"
        );
        lap_lower->cuts = {
            Plane::from_point_normal(Point(0.0, 0.0, 62.0) + s - dir_lo * 320.0, dir_lo),
            Plane::from_point_normal(Point(0.0, 0.0, 62.0) + s + dir_lo * 320.0, dir_lo * -1.0),
        };
        const std::shared_ptr<EdgeRawElement> lap_upper = EdgeRawElement::from_stock(
            Line::from_points(Point(0.0, 0.0, 148.0) + s - dir_hi * 340.0, Point(0.0, 0.0, 148.0) + s + dir_hi * 340.0),
            56.0,
            "raw_log_2",
            105.0,
            true,
            "lap_upper"
        );
        lap_upper->cuts = {
            Plane::from_point_normal(Point(0.0, 0.0, 148.0) + s - dir_hi * 320.0, dir_hi),
            Plane::from_point_normal(Point(0.0, 0.0, 148.0) + s + dir_hi * 320.0, dir_hi * -1.0),
        };
        scene.add(lap_lower, tt_group);
        scene.add(lap_upper, tt_group);

        const Vector perp_lo(-dir_lo[1], dir_lo[0], 0.0);
        const Vector perp_hi(-dir_hi[1], dir_hi[0], 0.0);
        const Mesh cut_lower_top = chamfered_saddle_cutter(
            Point(0.0, 0.0, 104.2) + s, dir_lo, Vector::z_axis(), perp_lo, 112.0, 34.0, 82.0
        );
        const Mesh cut_upper_bot = chamfered_saddle_cutter(
            Point(0.0, 0.0, 105.8) + s, dir_hi, Vector(0.0, 0.0, -1.0), perp_hi, 112.0, 34.0, 82.0
        );

        const std::shared_ptr<JointBeamElement> lap_seat = std::make_shared<JointBeamElement>();
        lap_seat->name = "lap_seat";
        lap_seat->is_visible = false;
        lap_seat->targets = {lap_lower->guid(), lap_upper->guid()};
        lap_seat->target_insertions = {{{0.0, 0.0, 1.0}}, {{0.0, 0.0, -1.0}}};
        JointCutStep lap_a;
        lap_a.label = "A2";
        lap_a.target = 0;
        lap_a.removal = cut_lower_top;
        JointCutStep lap_b;
        lap_b.label = "B2";
        lap_b.target = 1;
        lap_b.removal = cut_upper_bot;
        lap_seat->steps = {lap_a, lap_b};
        scene.add(lap_seat, tt_group);
        scene.add_interaction(lap_seat, lap_lower, lap_seat->interaction(0));
        scene.add_interaction(lap_seat, lap_upper, lap_seat->interaction(1));

        const Vector b1 = (dir_lo + dir_hi).normalized();
        const Vector b2 = Vector(-b1[1], b1[0], 0.0);
        const std::array<Point, 4> dowel_pts = {{
            Point(0.0, 0.0, 0.0) + s + b1 * 32.0,
            Point(0.0, 0.0, 0.0) + s - b1 * 32.0,
            Point(0.0, 0.0, 0.0) + s + b2 * 22.0,
            Point(0.0, 0.0, 0.0) + s - b2 * 22.0,
        }};
        for (size_t d = 0; d < dowel_pts.size(); d++) {
            const Line d_axis = Line::from_points(
                Point(dowel_pts[d][0], dowel_pts[d][1], 18.0),
                Point(dowel_pts[d][0], dowel_pts[d][1], 192.0)
            );
            const std::shared_ptr<JointPinElement> dowel =
                std::make_shared<JointPinElement>(d_axis, 7.0, 0.03);
            dowel->name = fmt::format("top_top_dowel_{}", d);
            scene.add(dowel, tt_group);

            Line bore_axis = d_axis;
            bore_axis.extend_equally(35.0);
            for (size_t m = 0; m < 2; m++) {
                const std::shared_ptr<EdgeRawElement>& member = m == 0 ? lap_lower : lap_upper;
                const std::shared_ptr<JointElement> bore = JointElement::drill(bore_axis, 7.0);
                bore->name = fmt::format("top_top_bore_{}_{}", d, m);
                bore->is_visible = false;
                scene.add(bore, tt_group);
                scene.add_interaction(bore, member, bore->interaction(0));
            }
        }
    }

    std::cout << scene << std::endl;
    scene.pb_dump(pb_path("live"));
    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
The four Joinery Solver connection configurations side-by-side on 3D-scanned spruce trunks (Thesis Fig. 5.3 A-D, Fig. 5.41 D, Fig. 5.42 and Fig. 5.44): Side-Side staggered parallel logs with a vertical-drop side cog (A), Top-Side angled round-wood tenon-and-mortise with four 45-degree chamfered shoulder/bisector cuts and transverse wooden pin (B), Cross eccentric 6-cut extended conical cross-lap (C), and Top-Top obliquely crossed logs on a chamfered contact saddle with four vertical dowels (D).

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_edge_raw_joints --parallel 6 && ./build/element_edge_raw_joints && ../bash/publish-scene.sh --target element_edge_raw_joints

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
