#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace {

Mesh frame_box(
    const Point& origin,
    const Vector& ex,
    const Vector& ey,
    const Vector& ez,
    double hx,
    double hy,
    double hz
) {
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

/// All five Joinery Solver connection configurations on 3D-scanned spruce trunks (Thesis Fig. 5.3 A-E & Fig. 5.42): Side-Side, Top-Side, Cross, Top-Top, and End-End Scarf.
int main() {

    WoodSession scene("element_edge_raw_joints");

    // A. Side-Side (Thesis Fig. 5.3 A): two parallel abutting raw logs interlocked along surfaced inner cheeks by a vertical-drop stepped key
    {
        const std::shared_ptr<TreeNode> ss_group = scene.group_named("a_side_side");
        const Vector s(-1280.0, -1280.0, 0.0);
        const std::shared_ptr<EdgeRawElement> ss_left = EdgeRawElement::from_stock(
            Line::from_points(Point(-330.0, -45.0, 68.0) + s, Point(330.0, -45.0, 68.0) + s),
            56.0,
            "raw_log_2",
            20.0,
            true,
            "ss_left"
        );
        ss_left->cuts = {
            Plane::from_point_normal(Point(-310.0, -45.0, 68.0) + s, {1.0, 0.0, 0.0}),
            Plane::from_point_normal(Point(310.0, -45.0, 68.0) + s, {-1.0, 0.0, 0.0}),
            Plane::from_point_normal(Point(0.0, 10.0, 68.0) + s, {0.0, -1.0, 0.0}),
        };
        const std::shared_ptr<EdgeRawElement> ss_right = EdgeRawElement::from_stock(
            Line::from_points(Point(-330.0, 45.0, 68.0) + s, Point(330.0, 45.0, 68.0) + s),
            56.0,
            "raw_log_3",
            110.0,
            true,
            "ss_right"
        );
        ss_right->cuts = {
            Plane::from_point_normal(Point(-310.0, 45.0, 68.0) + s, {1.0, 0.0, 0.0}),
            Plane::from_point_normal(Point(310.0, 45.0, 68.0) + s, {-1.0, 0.0, 0.0}),
            Plane::from_point_normal(Point(0.0, -10.0, 68.0) + s, {0.0, 1.0, 0.0}),
        };
        scene.add(ss_left, ss_group);
        scene.add(ss_right, ss_group);

        // Stepped longitudinal half-lap + central finger cog sliding vertically along Z (Fig. 5.3 A)
        subtract_solid(
            scene,
            ss_left,
            frame_box(Point(-185.0, 0.0, 68.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 145.0, 11.0, 85.0),
            Vector(0.0, 0.0, 1.0),
            "ss_left_end_a",
            ss_group
        );
        subtract_solid(
            scene,
            ss_left,
            frame_box(Point(185.0, 0.0, 68.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 145.0, 11.0, 85.0),
            Vector(0.0, 0.0, 1.0),
            "ss_left_end_b",
            ss_group
        );

        const std::shared_ptr<JointBeamElement> ss_joint = std::make_shared<JointBeamElement>();
        ss_joint->name = "ss_groove_joint";
        ss_joint->is_visible = false;
        ss_joint->targets = {ss_left->guid(), ss_right->guid()};
        ss_joint->target_insertions = {{{0.0, 0.0, 1.0}}, {{0.0, 0.0, -1.0}}};
        JointCutStep sa;
        sa.label = "A2";
        sa.target = 0;
        sa.removal = frame_box(
            Point(0.0, 0.0, 111.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 44.0, 11.0, 43.0
        );
        JointCutStep sb;
        sb.label = "B2";
        sb.target = 1;
        sb.removal = solid_boolean(
            frame_box(
                Point(0.0, 0.0, 25.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 45.2, 11.2, 43.5
            ),
            solid_boolean(
                frame_box(
                    Point(-185.0, -5.5, 68.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 140.0, 5.5, 85.0
                ),
                frame_box(
                    Point(185.0, -5.5, 68.0) + s, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), 140.0, 5.5, 85.0
                ),
                SolidOperation::add
            ),
            SolidOperation::add
        );
        ss_joint->steps = {sa, sb};
        scene.add(ss_joint, ss_group);
        scene.add_interaction(ss_joint, ss_left, ss_joint->interaction(0));
        scene.add_interaction(ss_joint, ss_right, ss_joint->interaction(1));
    }

    // B. Top-Side (Thesis Fig. 5.3 B & Fig. 5.42 A-F): minimally milled angled tenon-and-mortise sliding along the inclined branch axis
    {
        const std::shared_ptr<TreeNode> tm_group = scene.group_named("b_top_side");
        const Vector s(-640.0, -640.0, 0.0);
        const std::shared_ptr<EdgeRawElement> tm_carrier = EdgeRawElement::from_stock(
            Line::from_points(Point(-360.0, 0.0, 68.0) + s, Point(360.0, 0.0, 68.0) + s),
            52.0,
            "raw_log_0",
            165.0,
            true,
            "tm_carrier"
        );
        tm_carrier->cuts = {
            Plane::from_point_normal(Point(-340.0, 0.0, 68.0) + s, {1.0, 0.0, 0.0}),
            Plane::from_point_normal(Point(340.0, 0.0, 68.0) + s, {-1.0, 0.0, 0.0}),
        };

        const Point p_top = Point(-210.0, 0.0, 510.0) + s;
        const Point p_meet = Point(85.0, 0.0, 88.0) + s;
        const Vector u_in = (p_meet - p_top).normalized();
        const Vector ey = Vector::y_axis();
        const Vector w_perp = ey.cross(u_in).normalized();

        const std::shared_ptr<EdgeRawElement> tm_strut = EdgeRawElement::from_stock(
            Line::from_points(p_top - u_in * 25.0, p_meet + u_in * 65.0),
            56.0,
            "raw_log_2",
            35.0,
            true,
            "tm_strut"
        );
        tm_strut->cuts = {
            Plane::from_point_normal(p_top, u_in),
            Plane::from_point_normal(p_meet + u_in * 42.0, u_in * -1.0),
        };
        scene.add(tm_carrier, tm_group);
        scene.add(tm_strut, tm_group);

        const double tenon_hy = 17.0;
        const double tenon_hw = 22.0;
        const Point tenon_mid = p_meet - u_in * 14.0;
        subtract_solid(
            scene,
            tm_strut,
            frame_box(tenon_mid - ey * (tenon_hy + 55.0), u_in, ey, w_perp, 72.0, 55.0, 95.0),
            u_in,
            "tm_cheek_ny",
            tm_group
        );
        subtract_solid(
            scene,
            tm_strut,
            frame_box(tenon_mid + ey * (tenon_hy + 55.0), u_in, ey, w_perp, 72.0, 55.0, 95.0),
            u_in,
            "tm_cheek_py",
            tm_group
        );
        subtract_solid(
            scene,
            tm_strut,
            frame_box(tenon_mid + w_perp * (tenon_hw + 55.0), u_in, ey, w_perp, 72.0, 95.0, 55.0),
            u_in,
            "tm_cheek_pw",
            tm_group
        );
        subtract_solid(
            scene,
            tm_carrier,
            frame_box(
                Point(55.0, 0.0, 144.0) + s,
                Vector::x_axis(),
                Vector::y_axis(),
                Vector::z_axis(),
                125.0,
                46.0,
                38.0
            ),
            u_in * -1.0,
            "tm_carrier_spotface",
            tm_group
        );

        const std::shared_ptr<JointBeamElement> tm_joint = std::make_shared<JointBeamElement>();
        tm_joint->name = "tm_pocket_joint";
        tm_joint->is_visible = false;
        tm_joint->targets = {tm_carrier->guid(), tm_strut->guid()};
        tm_joint->target_insertions = {{u_in * -1.0}, {u_in}};

        JointCutStep tm_a;
        tm_a.label = "A2";
        tm_a.target = 0;
        tm_a.removal = frame_box(p_meet - u_in * 16.0, u_in, ey, w_perp, 68.0, tenon_hy + 1.5, tenon_hw + 1.5);

        JointCutStep tm_b;
        tm_b.label = "B2";
        tm_b.target = 1;
        tm_b.removal = frame_box(tenon_mid - w_perp * (tenon_hw + 55.0), u_in, ey, w_perp, 72.0, 95.0, 55.0);

        tm_joint->steps = {tm_a, tm_b};
        scene.add(tm_joint, tm_group);
        scene.add_interaction(tm_joint, tm_carrier, tm_joint->interaction(0));
        scene.add_interaction(tm_joint, tm_strut, tm_joint->interaction(1));

        const Point pin_c = p_meet + u_in * 14.0;
        const Line tm_pin_axis = Line::from_points(pin_c - ey * 48.0, pin_c + ey * 48.0);
        const std::shared_ptr<JointPinElement> tm_pin =
            std::make_shared<JointPinElement>(tm_pin_axis, 8.0, 0.03);
        tm_pin->name = "tm_pin";
        scene.add(tm_pin, tm_group);

        Line tm_bore_axis = tm_pin_axis;
        tm_bore_axis.extend_equally(30.0);
        for (size_t m = 0; m < 2; m++) {
            const std::shared_ptr<EdgeRawElement>& member = m == 0 ? tm_carrier : tm_strut;
            const std::shared_ptr<JointElement> bore = JointElement::drill(tm_bore_axis, 8.0);
            bore->name = fmt::format("tm_bore_{}", m);
            bore->is_visible = false;
            scene.add(bore, tm_group);
            scene.add_interaction(bore, member, bore->interaction(0));
        }
    }

    // C. Cross (Thesis Fig. 5.3 C & Fig. 5.55 B): eccentric 6-cut extended conical cross-lap at 60 degrees
    {
        const std::shared_ptr<TreeNode> cr_group = scene.group_named("c_cross_conical");
        const std::shared_ptr<EdgeRawElement> cr_lower = EdgeRawElement::from_stock(
            Line::from_points({-310.0, 178.0, 62.0}, {310.0, -178.0, 62.0}),
            66.0,
            "raw_log_0",
            0.0,
            true,
            "cr_lower"
        );
        cr_lower->cuts = {
            Plane::from_point_normal({-295.0, 170.0, 62.0}, Vector(310.0, -178.0, 0.0).normalized()),
            Plane::from_point_normal({295.0, -170.0, 62.0}, Vector(-310.0, 178.0, 0.0).normalized()),
        };
        const std::shared_ptr<EdgeRawElement> cr_upper = EdgeRawElement::from_stock(
            Line::from_points({-310.0, -178.0, 118.0}, {310.0, 178.0, 118.0}),
            66.0,
            "raw_log_2",
            25.0,
            true,
            "cr_upper"
        );
        cr_upper->cuts = {
            Plane::from_point_normal({-295.0, -170.0, 118.0}, Vector(310.0, 178.0, 0.0).normalized()),
            Plane::from_point_normal({295.0, 170.0, 118.0}, Vector(-310.0, -178.0, 0.0).normalized()),
        };
        scene.add(cr_lower, cr_group);
        scene.add(cr_upper, cr_group);

        Settings cr_settings = scene.settings;
        cr_settings.joint_parameters[10] = 0.68;
        cr_settings.joint_parameters[11] = JointPlateElement::cross_half_lap_id(CrossDrills::one);
        const InteractionContactAxis cr_contact(
            Line::from_points({0.0, 0.0, 62.0}, {0.0, 0.0, 118.0}), 0.5, 0.5, 0, 0, 0, 0
        );
        const std::shared_ptr<JointBeamElement> cr_joint = JointBeamElement::from_contact(
            *cr_lower, *cr_upper, cr_contact, 290.0, 0.91, 1, cr_settings
        );
        cr_joint->name = "cr_conical_joint";
        cr_joint->line_radius = 8.5;
        cr_joint->target_insertions = {{{0.0, 0.0, 1.0}}, {{0.0, 0.0, -1.0}}};
        scene.add(cr_joint, cr_group);
        scene.add_interaction(cr_joint, cr_lower, cr_joint->interaction(0));
        scene.add_interaction(cr_joint, cr_upper, cr_joint->interaction(1));

        const std::shared_ptr<JointPinElement> cr_pin = std::make_shared<JointPinElement>(
            Line::from_points({0.0, 0.0, 18.0}, {0.0, 0.0, 162.0}), 8.5, 0.03
        );
        cr_pin->name = "cr_pin";
        scene.add(cr_pin, cr_group);
    }

    // D. Top-Top (Thesis Fig. 5.3 D): two obliquely crossed overlapping raw logs with surfaced contact saddle and four vertical dowels
    {
        const std::shared_ptr<TreeNode> tt_group = scene.group_named("d_top_top_dowels");
        const Vector s(660.0, 660.0, 0.0);
        const Vector dir_lo = Vector(350.0, -125.0, 0.0).normalized();
        const Vector dir_hi = Vector(310.0, 195.0, 0.0).normalized();
        const std::shared_ptr<EdgeRawElement> lap_lower = EdgeRawElement::from_stock(
            Line::from_points(Point(0.0, 0.0, 62.0) + s - dir_lo * 350.0, Point(0.0, 0.0, 62.0) + s + dir_lo * 350.0),
            56.0,
            "raw_log_3",
            20.0,
            true,
            "lap_lower"
        );
        lap_lower->cuts = {
            Plane::from_point_normal(Point(0.0, 0.0, 62.0) + s - dir_lo * 330.0, dir_lo),
            Plane::from_point_normal(Point(0.0, 0.0, 62.0) + s + dir_lo * 330.0, dir_lo * -1.0),
        };
        const std::shared_ptr<EdgeRawElement> lap_upper = EdgeRawElement::from_stock(
            Line::from_points(Point(0.0, 0.0, 148.0) + s - dir_hi * 350.0, Point(0.0, 0.0, 148.0) + s + dir_hi * 350.0),
            56.0,
            "raw_log_2",
            105.0,
            true,
            "lap_upper"
        );
        lap_upper->cuts = {
            Plane::from_point_normal(Point(0.0, 0.0, 148.0) + s - dir_hi * 330.0, dir_hi),
            Plane::from_point_normal(Point(0.0, 0.0, 148.0) + s + dir_hi * 330.0, dir_hi * -1.0),
        };
        scene.add(lap_lower, tt_group);
        scene.add(lap_upper, tt_group);

        const Vector perp_lo(-dir_lo[1], dir_lo[0], 0.0);
        const Vector perp_hi(-dir_hi[1], dir_hi[0], 0.0);
        const Mesh cut_lower_top =
            frame_box(Point(0.0, 0.0, 145.5) + s, dir_lo, perp_lo, Vector::z_axis(), 130.0, 80.0, 40.0);
        const Mesh cut_upper_bot =
            frame_box(Point(0.0, 0.0, 64.5) + s, dir_hi, perp_hi, Vector::z_axis(), 130.0, 80.0, 40.0);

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
            Point(0.0, 0.0, 0.0) + s + b1 * 34.0,
            Point(0.0, 0.0, 0.0) + s - b1 * 34.0,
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

    // E. End-End / Custom (Thesis Fig. 5.3 E): colinear Trait de Jupiter hooked cogged scarf with opposing folding wedges
    {
        const std::shared_ptr<TreeNode> splice_group = scene.group_named("e_jupiter_splice");
        const Vector s(1340.0, 1340.0, 0.0);
        const std::shared_ptr<EdgeRawElement> splice_left = EdgeRawElement::from_stock(
            Line::from_points(Point(-480.0, 0.0, 68.0) + s, Point(130.0, 0.0, 68.0) + s),
            54.0,
            "raw_log_0",
            15.0,
            true,
            "splice_left"
        );
        splice_left->cuts = {
            Plane::from_point_normal(Point(-460.0, 0.0, 68.0) + s, {1.0, 0.0, 0.0}),
            Plane::from_point_normal(Point(130.0, 0.0, 68.0) + s, {-1.0, 0.0, 0.0}),
        };

        const std::shared_ptr<EdgeRawElement> splice_right = EdgeRawElement::from_stock(
            Line::from_points(Point(-130.0, 0.0, 68.0) + s, Point(480.0, 0.0, 68.0) + s),
            54.0,
            "raw_log_1",
            85.0,
            true,
            "splice_right"
        );
        splice_right->cuts = {
            Plane::from_point_normal(Point(-130.0, 0.0, 68.0) + s, {1.0, 0.0, 0.0}),
            Plane::from_point_normal(Point(460.0, 0.0, 68.0) + s, {-1.0, 0.0, 0.0}),
        };

        scene.add(splice_left, splice_group);
        scene.add(splice_right, splice_group);

        const std::shared_ptr<JointBeamElement> jupiter = JointBeamElement::from_library(
            "cogged_lap_folding_wedges_splice",
            *splice_right,
            *splice_left,
            {{"hook", 0.28}, {"gap", 0.16}, {"over", 24.0}}
        );
        jupiter->name = "jupiter_scarf";
        scene.add(jupiter, splice_group);
        scene.add_interaction(jupiter, splice_right, jupiter->interaction(0));
        scene.add_interaction(jupiter, splice_left, jupiter->interaction(1));

        for (size_t p = 0; p < 2; p++) {
            const double x = p == 0 ? -82.0 : 82.0;
            const Line pin_axis =
                Line::from_points(Point(x, 0.0, 18.0) + s, Point(x, 0.0, 118.0) + s);
            const std::shared_ptr<JointPinElement> pin =
                std::make_shared<JointPinElement>(pin_axis, 8.0, 0.03);
            pin->name = fmt::format("splice_pin_{}", p);
            scene.add(pin, splice_group);

            Line bore_axis = pin_axis;
            bore_axis.extend_equally(35.0);
            for (size_t m = 0; m < 2; m++) {
                const std::shared_ptr<EdgeRawElement>& member = m == 0 ? splice_left : splice_right;
                const std::shared_ptr<JointElement> bore = JointElement::drill(bore_axis, 8.0);
                bore->name = fmt::format("splice_bore_{}_{}", p, m);
                bore->is_visible = false;
                scene.add(bore, splice_group);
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
All five Joinery Solver connection configurations side-by-side on 3D-scanned spruce trunks (Thesis Fig. 5.3 A-E and Fig. 5.42): Side-Side parallel logs with a vertical-drop longitudinal cog key (A), Top-Side angled tenon-and-mortise sliding along the inclined branch axis (B), Cross eccentric 6-cut extended conical cross-lap (C), Top-Top obliquely crossed logs on a surfaced saddle with four vertical dowels (D), and End-End colinear Trait de Jupiter hooked scarf with folding wedges (E).

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_edge_raw_joints --parallel 6 && ./build/element_edge_raw_joints && ../bash/publish-scene.sh --target element_edge_raw_joints

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
