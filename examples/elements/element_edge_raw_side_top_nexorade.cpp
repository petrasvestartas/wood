#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace {

Mesh box_mesh(const Point& c, double hx, double hy, double hz) {

    const Polyline loop({
        Point(c[0] - hx, c[1] - hy, c[2] - hz),
        Point(c[0] + hx, c[1] - hy, c[2] - hz),
        Point(c[0] + hx, c[1] + hy, c[2] - hz),
        Point(c[0] - hx, c[1] + hy, c[2] - hz),
        Point(c[0] - hx, c[1] - hy, c[2] - hz),
    });
    return Mesh::loft({loop}, {loop.translated(Vector(0.0, 0.0, 2.0 * hz))}, true);
}

void subtract_box(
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

std::shared_ptr<JointBeamElement> make_binary_box_joint(
    const Element& a,
    const Element& b,
    const Mesh& cut_a,
    const Mesh& cut_b,
    const std::vector<Vector>& in_a,
    const std::vector<Vector>& in_b,
    const std::string& name
) {
    const std::shared_ptr<JointBeamElement> joint = std::make_shared<JointBeamElement>();
    joint->name = name;
    joint->is_visible = false;
    joint->targets = {a.guid(), b.guid()};
    joint->target_insertions = {in_a, in_b};

    JointCutStep sa;
    sa.label = "A2";
    sa.target = 0;
    sa.removal = cut_a;

    JointCutStep sb;
    sb.label = "B2";
    sb.target = 1;
    sb.removal = cut_b;

    joint->steps = {sa, sb};
    return joint;
}

/// Upward-oriented stopped half-dovetail side-to-top joint (`u_tenon` points out of `tenon_bar`'s end into `carrier_bar`'s flank).
void add_upward_half_dovetail_corner(
    WoodSession& scene,
    const std::shared_ptr<EdgeRawElement>& tenon_bar,
    const std::shared_ptr<EdgeRawElement>& carrier_bar,
    const Point& corner,
    const Vector& u_tenon,
    bool tenon_drops_from_top,
    const std::string& prefix,
    const std::shared_ptr<TreeNode>& group
) {
    const Vector v_perp(-u_tenon[1], u_tenon[0], 0.0);
    const double zc = corner[2];
    const double z_split = tenon_drops_from_top ? (zc + 1.0) : (zc - 1.0);

    for (int side : {-1, 1}) {
        const double s = static_cast<double>(side);
        const Point p_neck = corner - u_tenon * 50.0 + v_perp * (s * 16.0);
        const Point p_head = corner + u_tenon * 32.0 + v_perp * (s * 25.0);
        const Point p_out1 = corner + u_tenon * 32.0 + v_perp * (s * 105.0);
        const Point p_out0 = corner - u_tenon * 50.0 + v_perp * (s * 105.0);
        std::vector<Point> ring = {p_neck, p_head, p_out1, p_out0};
        if (side > 0)
            std::reverse(ring.begin(), ring.end());
        for (Point& pt : ring)
            pt[2] = tenon_drops_from_top ? (zc - 2.0) : (zc - 104.0);
        ring.push_back(ring.front());
        subtract_box(
            scene,
            tenon_bar,
            Mesh::loft({Polyline(ring)}, {Polyline(ring).translated(Vector(0.0, 0.0, 106.0))}, true),
            Vector(0.0, 0.0, tenon_drops_from_top ? -1.0 : 1.0),
            fmt::format("{}_cheek_{}", prefix, side < 0 ? "n" : "p"),
            group
        );
    }

    const double cut_z0 = tenon_drops_from_top ? (z_split - 105.0) : z_split;
    const Polyline half_ring({
        corner - u_tenon * 52.0 - v_perp * 105.0 + Vector(0.0, 0.0, cut_z0 - zc),
        corner + u_tenon * 34.0 - v_perp * 105.0 + Vector(0.0, 0.0, cut_z0 - zc),
        corner + u_tenon * 34.0 + v_perp * 105.0 + Vector(0.0, 0.0, cut_z0 - zc),
        corner - u_tenon * 52.0 + v_perp * 105.0 + Vector(0.0, 0.0, cut_z0 - zc),
        corner - u_tenon * 52.0 - v_perp * 105.0 + Vector(0.0, 0.0, cut_z0 - zc),
    });
    const Mesh cut_tenon_half =
        Mesh::loft({half_ring}, {half_ring.translated(Vector(0.0, 0.0, 105.0))}, true);

    if (tenon_drops_from_top) {
        const std::vector<Point> sock = {
            corner - u_tenon * 68.0 - v_perp * 17.8 + Vector(0.0, 0.0, -0.5),
            corner + u_tenon * 30.5 - v_perp * 26.8 + Vector(0.0, 0.0, -0.5),
            corner + u_tenon * 30.5 + v_perp * 26.8 + Vector(0.0, 0.0, -0.5),
            corner - u_tenon * 68.0 + v_perp * 17.8 + Vector(0.0, 0.0, -0.5),
            corner - u_tenon * 68.0 - v_perp * 17.8 + Vector(0.0, 0.0, -0.5),
        };
        const Mesh cut_carrier_top =
            Mesh::loft({Polyline(sock)}, {Polyline(sock).translated(Vector(0.0, 0.0, 105.0))}, true);

        const Point flank_c = corner - u_tenon * 58.0;
        const Polyline flank_ring({
            flank_c - u_tenon * 28.0 - v_perp * 105.0 - Vector(0.0, 0.0, 105.0),
            flank_c + u_tenon * 10.0 - v_perp * 105.0 - Vector(0.0, 0.0, 105.0),
            flank_c + u_tenon * 10.0 + v_perp * 105.0 - Vector(0.0, 0.0, 105.0),
            flank_c - u_tenon * 28.0 + v_perp * 105.0 - Vector(0.0, 0.0, 105.0),
            flank_c - u_tenon * 28.0 - v_perp * 105.0 - Vector(0.0, 0.0, 105.0),
        });
        subtract_box(
            scene,
            carrier_bar,
            Mesh::loft({flank_ring}, {flank_ring.translated(Vector(0.0, 0.0, 210.0))}, true),
            Vector(0.0, 0.0, 1.0),
            fmt::format("{}_flank_relief", prefix),
            group
        );

        const std::shared_ptr<JointBeamElement> dt = make_binary_box_joint(
            *carrier_bar,
            *tenon_bar,
            cut_carrier_top,
            cut_tenon_half,
            {{0.0, 0.0, 1.0}},
            {{0.0, 0.0, -1.0}},
            prefix
        );
        scene.add(dt, group);
        scene.add_interaction(dt, carrier_bar, dt->interaction(0));
        scene.add_interaction(dt, tenon_bar, dt->interaction(1));
    } else {
        const std::vector<Point> sock = {
            corner - u_tenon * 68.0 - v_perp * 17.8 + Vector(0.0, 0.0, -105.0),
            corner + u_tenon * 30.5 - v_perp * 26.8 + Vector(0.0, 0.0, -105.0),
            corner + u_tenon * 30.5 + v_perp * 26.8 + Vector(0.0, 0.0, -105.0),
            corner - u_tenon * 68.0 + v_perp * 17.8 + Vector(0.0, 0.0, -105.0),
            corner - u_tenon * 68.0 - v_perp * 17.8 + Vector(0.0, 0.0, -105.0),
        };
        const Mesh cut_carrier_bot =
            Mesh::loft({Polyline(sock)}, {Polyline(sock).translated(Vector(0.0, 0.0, 105.5))}, true);

        const Point flank_c = corner - u_tenon * 58.0;
        const Polyline flank_ring({
            flank_c - u_tenon * 28.0 - v_perp * 105.0 - Vector(0.0, 0.0, 105.0),
            flank_c + u_tenon * 10.0 - v_perp * 105.0 - Vector(0.0, 0.0, 105.0),
            flank_c + u_tenon * 10.0 + v_perp * 105.0 - Vector(0.0, 0.0, 105.0),
            flank_c - u_tenon * 28.0 + v_perp * 105.0 - Vector(0.0, 0.0, 105.0),
            flank_c - u_tenon * 28.0 - v_perp * 105.0 - Vector(0.0, 0.0, 105.0),
        });
        subtract_box(
            scene,
            carrier_bar,
            Mesh::loft({flank_ring}, {flank_ring.translated(Vector(0.0, 0.0, 105.5))}, true),
            Vector(0.0, 0.0, -1.0),
            fmt::format("{}_flank_relief", prefix),
            group
        );

        const std::shared_ptr<JointBeamElement> dt = make_binary_box_joint(
            *tenon_bar,
            *carrier_bar,
            cut_tenon_half,
            cut_carrier_bot,
            {{0.0, 0.0, 1.0}},
            {{0.0, 0.0, -1.0}},
            prefix
        );
        scene.add(dt, group);
        scene.add_interaction(dt, tenon_bar, dt->interaction(0));
        scene.add_interaction(dt, carrier_bar, dt->interaction(1));
    }
}

/// Connects `butt_log`'s end at `meet` (`u_in` pointing out of `butt_log` into `carrier_log`) via a Dowel-Nut saddle + axial dowel + vertical cross-plug (Thesis Fig. 5.47 A).
void add_dowel_nut_tee(
    WoodSession& scene,
    const std::shared_ptr<EdgeRawElement>& carrier_log,
    const std::shared_ptr<EdgeRawElement>& butt_log,
    const Point& meet,
    const Vector& u_in,
    const std::string& tag,
    const std::shared_ptr<TreeNode>& group
) {
    const Vector v_perp(-u_in[1], u_in[0], 0.0);
    const double cheek = 40.0;
    const Point face_pt = meet - u_in * cheek;

    const Polyline c_ring({
        face_pt - u_in * 75.0 - v_perp * 92.0 - Vector(0.0, 0.0, 105.0),
        face_pt + u_in * 1.0 - v_perp * 92.0 - Vector(0.0, 0.0, 105.0),
        face_pt + u_in * 1.0 + v_perp * 92.0 - Vector(0.0, 0.0, 105.0),
        face_pt - u_in * 75.0 + v_perp * 92.0 - Vector(0.0, 0.0, 105.0),
        face_pt - u_in * 75.0 - v_perp * 92.0 - Vector(0.0, 0.0, 105.0),
    });
    const Polyline b_ring({
        face_pt - u_in * 1.5 - v_perp * 96.0 - Vector(0.0, 0.0, 105.0),
        face_pt + u_in * 95.0 - v_perp * 96.0 - Vector(0.0, 0.0, 105.0),
        face_pt + u_in * 95.0 + v_perp * 96.0 - Vector(0.0, 0.0, 105.0),
        face_pt - u_in * 1.5 + v_perp * 96.0 - Vector(0.0, 0.0, 105.0),
        face_pt - u_in * 1.5 - v_perp * 96.0 - Vector(0.0, 0.0, 105.0),
    });

    const std::shared_ptr<JointBeamElement> saddle = make_binary_box_joint(
        *carrier_log,
        *butt_log,
        Mesh::loft({c_ring}, {c_ring.translated(Vector(0.0, 0.0, 195.0))}, true),
        Mesh::loft({b_ring}, {b_ring.translated(Vector(0.0, 0.0, 195.0))}, true),
        {u_in * -1.0, {0.0, 0.0, 1.0}, {0.0, 0.0, -1.0}},
        {u_in, {0.0, 0.0, -1.0}, {0.0, 0.0, 1.0}},
        "dn_saddle_" + tag
    );
    scene.add(saddle, group);
    scene.add_interaction(saddle, carrier_log, saddle->interaction(0));
    scene.add_interaction(saddle, butt_log, saddle->interaction(1));

    const Line axial_axis = Line::from_points(meet + u_in * 34.0, meet - u_in * 82.0);
    const std::shared_ptr<JointPinElement> axial_pin =
        std::make_shared<JointPinElement>(axial_axis, 6.5, 0.03);
    axial_pin->name = "dn_pin_" + tag;
    scene.add(axial_pin, group);

    Line axial_bore = axial_axis;
    axial_bore.extend_equally(22.0);
    for (size_t m = 0; m < 2; m++) {
        const std::shared_ptr<EdgeRawElement>& target = m == 0 ? carrier_log : butt_log;
        const std::shared_ptr<JointElement> bore = JointElement::drill(axial_bore, 6.5);
        bore->name = fmt::format("dn_bore_{}_{}", tag, m);
        bore->is_visible = false;
        scene.add(bore, group);
        scene.add_interaction(bore, target, bore->interaction(0));
    }

    const Point nut_c = meet - u_in * 64.0;
    const Line nut_axis =
        Line::from_points(nut_c - Vector(0.0, 0.0, 32.0), nut_c + Vector(0.0, 0.0, 22.0));
    const std::shared_ptr<JointPinElement> nut_plug =
        std::make_shared<JointPinElement>(nut_axis, 9.5, 0.03);
    nut_plug->name = "dn_plug_" + tag;
    scene.add(nut_plug, group);

    Line nut_bore = nut_axis;
    nut_bore.extend_equally(22.0);
    const std::shared_ptr<JointElement> nb = JointElement::drill(nut_bore, 9.5);
    nb->name = "dn_nut_bore_" + tag;
    nb->is_visible = false;
    scene.add(nb, group);
    scene.add_interaction(nb, butt_log, nb->interaction(0));
}

} // namespace

/// Side-to-top reciprocal raw-wood systems: woven 8-bar upward-half-dovetail nexorade (Thesis Fig. 5.45 D3, 5.46) and 6-panel Dowel-Nut reciprocal prototype (Fig. 5.47 B-C, 9.8 D).
int main() {

    WoodSession scene("element_edge_raw_side_top_nexorade");

    const std::array<std::string, 2> long_stocks = {"raw_log_0", "raw_log_1"};
    const std::array<std::string, 4> all_stocks = {"raw_log_0", "raw_log_1", "raw_log_2", "raw_log_3"};

    // 1. Left: Multi-cell woven planar half-dovetail reciprocal grillage (Thesis Fig. 5.45 C & D3, Fig. 5.46)
    const std::shared_ptr<TreeNode> fan_group = scene.group_named("half_dovetail_nexorade");
    const double z_fan = 95.0;
    const double w = 195.0;
    const double arm = 570.0;
    const double w_out = 435.0;

    const std::shared_ptr<EdgeRawElement> fan_3 = EdgeRawElement::from_stock(
        Line::from_points({arm + 20.0, -w, z_fan}, {-w - 38.0, -w, z_fan}),
        50.0,
        long_stocks[1],
        20.0,
        true,
        "nex_fan_3"
    );
    fan_3->cuts = {
        Plane::from_point_normal({arm, -w, z_fan}, {-1.0, 0.0, 0.0}),
        Plane::from_point_normal({-w - 28.0, -w, z_fan}, {1.0, 0.0, 0.0}),
    };

    const std::shared_ptr<EdgeRawElement> fan_2 = EdgeRawElement::from_stock(
        Line::from_points({w, arm + 20.0, z_fan}, {w, -w - 38.0, z_fan}),
        50.0,
        long_stocks[0],
        75.0,
        true,
        "nex_fan_2"
    );
    fan_2->cuts = {
        Plane::from_point_normal({w, arm, z_fan}, {0.0, -1.0, 0.0}),
        Plane::from_point_normal({w, -w - 28.0, z_fan}, {0.0, 1.0, 0.0}),
    };

    const std::shared_ptr<EdgeRawElement> fan_1 = EdgeRawElement::from_stock(
        Line::from_points({-arm - 20.0, w, z_fan}, {w + 38.0, w, z_fan}),
        50.0,
        long_stocks[1],
        135.0,
        true,
        "nex_fan_1"
    );
    fan_1->cuts = {
        Plane::from_point_normal({-arm, w, z_fan}, {1.0, 0.0, 0.0}),
        Plane::from_point_normal({w + 28.0, w, z_fan}, {-1.0, 0.0, 0.0}),
    };

    const std::shared_ptr<EdgeRawElement> fan_0 = EdgeRawElement::from_stock(
        Line::from_points({-w, -arm - 20.0, z_fan}, {-w, w + 38.0, z_fan}),
        50.0,
        long_stocks[0],
        195.0,
        true,
        "nex_fan_0"
    );
    fan_0->cuts = {
        Plane::from_point_normal({-w, -arm, z_fan}, {0.0, 1.0, 0.0}),
        Plane::from_point_normal({-w, w + 28.0, z_fan}, {0.0, -1.0, 0.0}),
    };

    for (const std::shared_ptr<EdgeRawElement>& m : {fan_3, fan_2, fan_1, fan_0})
        scene.add(m, fan_group);

    add_upward_half_dovetail_corner(
        scene, fan_2, fan_3, Point(w, -w, z_fan), Vector(0.0, -1.0, 0.0), true, "nex_dt_2_3", fan_group
    );
    add_upward_half_dovetail_corner(
        scene, fan_1, fan_2, Point(w, w, z_fan), Vector(1.0, 0.0, 0.0), true, "nex_dt_1_2", fan_group
    );
    add_upward_half_dovetail_corner(
        scene, fan_0, fan_1, Point(-w, w, z_fan), Vector(0.0, 1.0, 0.0), true, "nex_dt_0_1", fan_group
    );
    add_upward_half_dovetail_corner(
        scene, fan_3, fan_0, Point(-w, -w, z_fan), Vector(-1.0, 0.0, 0.0), false, "nex_dt_3_0", fan_group
    );

    // Four outer reciprocal wing logs engaging a second upward half-dovetail pocket on each extended arm (Fig. 5.45 D3)
    struct WingSpec {
        Point p_free;
        Point p_corner;
        Vector u_in;
        std::shared_ptr<EdgeRawElement> carrier;
        std::string stock;
        std::string name;
    };
    const std::array<WingSpec, 4> wings = {{
        {Point(w_out, 360.0, z_fan), Point(w_out, -w, z_fan), Vector(0.0, -1.0, 0.0), fan_3, "raw_log_2", "nex_wing_3"},
        {Point(-360.0, w_out, z_fan), Point(w, w_out, z_fan), Vector(1.0, 0.0, 0.0), fan_2, "raw_log_3", "nex_wing_2"},
        {Point(-w_out, -360.0, z_fan), Point(-w_out, w, z_fan), Vector(0.0, 1.0, 0.0), fan_1, "raw_log_2", "nex_wing_1"},
        {Point(360.0, -w_out, z_fan), Point(-w, -w_out, z_fan), Vector(-1.0, 0.0, 0.0), fan_0, "raw_log_3", "nex_wing_0"},
    }};
    for (size_t k = 0; k < wings.size(); k++) {
        const WingSpec& ws = wings[k];
        const std::shared_ptr<EdgeRawElement> wing = EdgeRawElement::from_stock(
            Line::from_points(ws.p_free - ws.u_in * 20.0, ws.p_corner + ws.u_in * 38.0),
            50.0,
            ws.stock,
            40.0 + 60.0 * static_cast<double>(k),
            true,
            ws.name
        );
        wing->cuts = {
            Plane::from_point_normal(ws.p_free, ws.u_in),
            Plane::from_point_normal(ws.p_corner + ws.u_in * 28.0, ws.u_in * -1.0),
        };
        scene.add(wing, fan_group);
        add_upward_half_dovetail_corner(
            scene, wing, ws.carrier, ws.p_corner, ws.u_in, true, fmt::format("nex_wing_dt_{}", k), fan_group
        );
    }

    // 2. Right: Exact 6-panel staggered reciprocal raw-wood prototype with Dowel-Nut T-joints and recessed panels (Thesis Fig. 5.47 B-C & Fig. 9.8 D)
    const std::shared_ptr<TreeNode> proto_group = scene.group_named("six_panel_dowel_nut_prototype");
    const Vector shift(1480.0, 1480.0, 0.0);
    const double zp = 95.0;
    const double z_rebate = 122.0;

    auto make_proto_log = [&](const Point& a,
                              const Point& b,
                              const std::string& stock,
                              double roll,
                              const std::string& name) {
        const Vector dir = (b - a).normalized();
        const std::shared_ptr<EdgeRawElement> log = EdgeRawElement::from_stock(
            Line::from_points(a + shift - dir * 22.0, b + shift + dir * 22.0),
            48.0,
            stock,
            roll,
            true,
            name
        );
        log->cuts = {
            Plane::from_point_normal(a + shift, dir),
            Plane::from_point_normal(b + shift, dir * -1.0),
            Plane::from_point_normal(a + shift + Vector(0.0, 0.0, 49.0), {0.0, 0.0, -1.0}),
        };
        scene.add(log, proto_group);
        return log;
    };

    const auto v_tl = make_proto_log({-700.0, -100.0, zp}, {-700.0, 480.0, zp}, long_stocks[0], 15.0, "proto_v_tl");
    const auto v_tr = make_proto_log({700.0, -100.0, zp}, {700.0, 480.0, zp}, long_stocks[1], 105.0, "proto_v_tr");
    const auto v_cl = make_proto_log({-170.0, -150.0, zp}, {-170.0, 560.0, zp}, long_stocks[1], 55.0, "proto_v_cl");
    const auto v_cr = make_proto_log({170.0, -150.0, zp}, {170.0, 560.0, zp}, long_stocks[0], 145.0, "proto_v_cr");
    const auto v_ml = make_proto_log({-260.0, -540.0, zp}, {-260.0, -50.0, zp}, all_stocks[2], 35.0, "proto_v_ml");
    const auto v_mr = make_proto_log({260.0, -540.0, zp}, {260.0, -50.0, zp}, all_stocks[3], 125.0, "proto_v_mr");
    const auto v_bl = make_proto_log({-580.0, -540.0, zp}, {-580.0, -50.0, zp}, all_stocks[3], 75.0, "proto_v_bl");
    const auto v_br = make_proto_log({580.0, -540.0, zp}, {580.0, -50.0, zp}, all_stocks[2], 165.0, "proto_v_br");

    const auto h_tc = make_proto_log({-250.0, 560.0, zp}, {250.0, 560.0, zp}, all_stocks[2], 25.0, "proto_h_tc");
    const auto h_tl = make_proto_log({-700.0, 430.0, zp}, {-170.0, 430.0, zp}, all_stocks[3], 85.0, "proto_h_tl");
    const auto h_tr = make_proto_log({170.0, 430.0, zp}, {700.0, 430.0, zp}, all_stocks[2], 155.0, "proto_h_tr");
    const auto h_ml = make_proto_log({-750.0, -50.0, zp}, {-170.0, -50.0, zp}, long_stocks[0], 45.0, "proto_h_ml");
    const auto h_mr = make_proto_log({170.0, -50.0, zp}, {750.0, -50.0, zp}, long_stocks[0], 215.0, "proto_h_mr");
    const auto h_mc = make_proto_log({-260.0, -150.0, zp}, {260.0, -150.0, zp}, all_stocks[3], 65.0, "proto_h_mc");
    const auto h_bc = make_proto_log({-260.0, -430.0, zp}, {260.0, -430.0, zp}, all_stocks[2], 115.0, "proto_h_bc");
    const auto h_bl = make_proto_log({-640.0, -540.0, zp}, {-200.0, -540.0, zp}, all_stocks[3], 175.0, "proto_h_bl");
    const auto h_br = make_proto_log({200.0, -540.0, zp}, {640.0, -540.0, zp}, all_stocks[2], 215.0, "proto_h_br");

    add_dowel_nut_tee(scene, h_mc, v_cl, Point(-170.0, -150.0, zp) + shift, {0.0, -1.0, 0.0}, "vcl_hmc", proto_group);
    add_dowel_nut_tee(scene, h_mc, v_cr, Point(170.0, -150.0, zp) + shift, {0.0, -1.0, 0.0}, "vcr_hmc", proto_group);
    add_dowel_nut_tee(scene, h_tc, v_cl, Point(-170.0, 560.0, zp) + shift, {0.0, 1.0, 0.0}, "htc_vcl", proto_group);
    add_dowel_nut_tee(scene, h_tc, v_cr, Point(170.0, 560.0, zp) + shift, {0.0, 1.0, 0.0}, "htc_vcr", proto_group);

    add_dowel_nut_tee(scene, v_cl, h_ml, Point(-170.0, -50.0, zp) + shift, {1.0, 0.0, 0.0}, "hml_vcl", proto_group);
    add_dowel_nut_tee(scene, v_cr, h_mr, Point(170.0, -50.0, zp) + shift, {-1.0, 0.0, 0.0}, "hmr_vcr", proto_group);
    add_dowel_nut_tee(scene, v_cl, h_tl, Point(-170.0, 430.0, zp) + shift, {1.0, 0.0, 0.0}, "htl_vcl", proto_group);
    add_dowel_nut_tee(scene, v_cr, h_tr, Point(170.0, 430.0, zp) + shift, {-1.0, 0.0, 0.0}, "htr_vcr", proto_group);

    add_dowel_nut_tee(scene, h_ml, v_tl, Point(-700.0, -50.0, zp) + shift, {0.0, -1.0, 0.0}, "vtl_hml", proto_group);
    add_dowel_nut_tee(scene, h_mr, v_tr, Point(700.0, -50.0, zp) + shift, {0.0, -1.0, 0.0}, "vtr_hmr", proto_group);
    add_dowel_nut_tee(scene, v_tl, h_tl, Point(-700.0, 430.0, zp) + shift, {-1.0, 0.0, 0.0}, "htl_vtl", proto_group);
    add_dowel_nut_tee(scene, v_tr, h_tr, Point(700.0, 430.0, zp) + shift, {1.0, 0.0, 0.0}, "htr_vtr", proto_group);

    add_dowel_nut_tee(scene, h_ml, v_ml, Point(-260.0, -50.0, zp) + shift, {0.0, 1.0, 0.0}, "vml_hml", proto_group);
    add_dowel_nut_tee(scene, h_mr, v_mr, Point(260.0, -50.0, zp) + shift, {0.0, 1.0, 0.0}, "vmr_hmr", proto_group);
    add_dowel_nut_tee(scene, v_ml, h_mc, Point(-260.0, -150.0, zp) + shift, {-1.0, 0.0, 0.0}, "hmc_vml", proto_group);
    add_dowel_nut_tee(scene, v_mr, h_mc, Point(260.0, -150.0, zp) + shift, {1.0, 0.0, 0.0}, "hmc_vmr", proto_group);
    add_dowel_nut_tee(scene, v_ml, h_bc, Point(-260.0, -430.0, zp) + shift, {-1.0, 0.0, 0.0}, "hbc_vml", proto_group);
    add_dowel_nut_tee(scene, v_mr, h_bc, Point(260.0, -430.0, zp) + shift, {1.0, 0.0, 0.0}, "hbc_vmr", proto_group);

    add_dowel_nut_tee(scene, h_ml, v_bl, Point(-580.0, -50.0, zp) + shift, {0.0, 1.0, 0.0}, "vbl_hml", proto_group);
    add_dowel_nut_tee(scene, h_mr, v_br, Point(580.0, -50.0, zp) + shift, {0.0, 1.0, 0.0}, "vbr_hmr", proto_group);
    add_dowel_nut_tee(scene, h_bl, v_ml, Point(-260.0, -540.0, zp) + shift, {0.0, -1.0, 0.0}, "hbl_vml", proto_group);
    add_dowel_nut_tee(scene, h_bl, v_bl, Point(-580.0, -540.0, zp) + shift, {0.0, -1.0, 0.0}, "hbl_vbl", proto_group);
    add_dowel_nut_tee(scene, h_br, v_mr, Point(260.0, -540.0, zp) + shift, {0.0, -1.0, 0.0}, "hbr_vmr", proto_group);
    add_dowel_nut_tee(scene, h_br, v_br, Point(580.0, -540.0, zp) + shift, {0.0, -1.0, 0.0}, "hbr_vbr", proto_group);

    // Six recessed planar timber cladding panels seated into non-overlapping surfaced rebates (staggered z by 0.25*b avoids coplanar boolean seams!)
    struct PanelBay {
        double x0;
        double y0;
        double x1;
        double y1;
        std::shared_ptr<EdgeRawElement> host;
        std::vector<std::shared_ptr<EdgeRawElement>> border;
        std::string name;
    };
    const std::array<PanelBay, 6> bays = {{
        {-660.0, -10.0, -210.0, 390.0, h_tl, {v_tl, v_cl, h_tl, h_ml}, "recessed_panel_top_left"},
        {-130.0, -110.0, 130.0, 520.0, h_tc, {v_cl, v_cr, h_tc, h_mc}, "recessed_panel_top_center"},
        {210.0, -10.0, 660.0, 390.0, h_tr, {v_cr, v_tr, h_tr, h_mr}, "recessed_panel_top_right"},
        {-540.0, -500.0, -300.0, -90.0, h_bl, {v_bl, v_ml, h_ml, h_bl}, "recessed_panel_bot_left"},
        {-220.0, -390.0, 220.0, -190.0, h_bc, {v_ml, v_mr, h_mc, h_bc}, "recessed_panel_bot_center"},
        {300.0, -500.0, 540.0, -90.0, h_br, {v_mr, v_br, h_mr, h_br}, "recessed_panel_bot_right"},
    }};

    for (size_t b = 0; b < bays.size(); b++) {
        const PanelBay& pb = bays[b];
        const double z_rb = z_rebate + 0.35 * static_cast<double>(b);
        const double rx0 = pb.x0 - 15.0;
        const double ry0 = pb.y0 - 15.0;
        const double rx1 = pb.x1 + 15.0;
        const double ry1 = pb.y1 + 15.0;
        const Point rc = Point(0.5 * (rx0 + rx1), 0.5 * (ry0 + ry1), z_rb + 25.0) + shift;
        const Mesh rebate_cutter = box_mesh(rc, 0.5 * (rx1 - rx0), 0.5 * (ry1 - ry0), 25.0);
        for (size_t m = 0; m < pb.border.size(); m++) {
            subtract_box(
                scene,
                pb.border[m],
                rebate_cutter,
                Vector(0.0, 0.0, 1.0),
                fmt::format("bay_rebate_{}_{}", b, m),
                proto_group
            );
        }

        const Polyline ploop = Polyline::rectangle(
            Point(rx0 + 2.5, ry0 + 2.5, z_rb + 1.5) + shift,
            Vector::x_axis(),
            Vector::y_axis(),
            (rx1 - rx0) - 5.0,
            (ry1 - ry0) - 5.0
        );
        const std::shared_ptr<FacePlanarElement> panel = std::make_shared<FacePlanarElement>(
            ploop, ploop.translated(Vector(0.0, 0.0, 20.0)), pb.name
        );
        scene.add(panel, proto_group);

        const Point hc = pb.host->chord().point_at(0.5);
        const std::shared_ptr<JointBeamElement> p_seat = make_binary_box_joint(
            *pb.host,
            *panel,
            box_mesh(Point(hc[0], hc[1], z_rb + 12.0), 8.0, 8.0, 8.0),
            box_mesh(Point(hc[0], hc[1], z_rb - 12.0), 8.0, 8.0, 8.0),
            {{0.0, 0.0, 1.0}},
            {{0.0, 0.0, -1.0}},
            fmt::format("panel_drop_{}", b)
        );
        scene.add(p_seat, proto_group);
        scene.add_interaction(p_seat, pb.host, p_seat->interaction(0));
        scene.add_interaction(p_seat, panel, p_seat->interaction(1));
    }

    std::cout << scene << std::endl;
    scene.pb_dump(pb_path("live"));
    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
Side-to-top reciprocal raw-wood framing and recessed roof panelling (Thesis Fig. 5.45 D3, 5.46, 5.47 A-C and 9.8 A-D): an eight-log woven planar half-dovetail reciprocal nexorade with upward-oriented stopped dovetail sockets (left), beside the six-panel staggered reciprocal raw-wood prototype joined by Dowel-Nut T-connections (saddle + axial dowel + intersecting vertical cross-plug) and recessed planar timber cladding panels seated into surfaced log rebates (right).

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_edge_raw_side_top_nexorade --parallel 6 && ./build/element_edge_raw_side_top_nexorade && ../bash/publish-scene.sh --target element_edge_raw_side_top_nexorade

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
