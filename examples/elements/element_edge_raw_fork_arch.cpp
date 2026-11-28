#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace {

Mesh box_z(const Point& c, double hx, double hy, double hz) {
    const Polyline loop({
        Point(c[0] - hx, c[1] - hy, c[2] - hz),
        Point(c[0] + hx, c[1] - hy, c[2] - hz),
        Point(c[0] + hx, c[1] + hy, c[2] - hz),
        Point(c[0] - hx, c[1] + hy, c[2] - hz),
        Point(c[0] - hx, c[1] - hy, c[2] - hz),
    });
    return Mesh::loft({loop}, {loop.translated(Vector(0.0, 0.0, 2.0 * hz))}, true);
}

} // namespace

/// Two-bay pointed Gothic tree-fork portal nave (Thesis Appendix A Fig. A.3 B-C): roundwood lower piers, bifurcated Y-fork capitals, pointed arch rafters and purlins.
int main() {

    WoodSession scene("element_edge_raw_fork_arch");

    const std::shared_ptr<TreeNode> pier_group = scene.group_named("lower_piers");
    const std::shared_ptr<TreeNode> fork_group = scene.group_named("fork_capitals");
    const std::shared_ptr<TreeNode> rafter_group = scene.group_named("pointed_arch_rafters");
    const std::shared_ptr<TreeNode> purlin_group = scene.group_named("purlins");
    const std::shared_ptr<TreeNode> joint_group = scene.group_named("nave_joints");

    const std::array<double, 2> bay_y = {-420.0, 420.0};
    const double tilt_rad = 18.0 * Tolerance::TO_RADIANS;
    const double cs = std::cos(tilt_rad);
    const double sn = std::sin(tilt_rad);

    std::vector<std::shared_ptr<EdgeRawElement>> rafters_left;
    std::vector<std::shared_ptr<EdgeRawElement>> rafters_right;

    for (size_t b = 0; b < bay_y.size(); b++) {
        const double yb = bay_y[b];

        for (int side : {-1, 1}) {
            const double s = static_cast<double>(side);
            const double x_pier = s * 680.0;

            // Vertical lower roundwood column pier rising from z = 0 to z = 698 mm (Fig. A.3 C bottom-right)
            const std::shared_ptr<EdgeRawElement> pier = EdgeRawElement::from_stock(
                Line::from_points({x_pier, yb, -25.0}, {x_pier, yb, 720.0}),
                58.0,
                side < 0 ? "raw_log_2" : "raw_log_3",
                45.0 * static_cast<double>(b) + (side < 0 ? 15.0 : 110.0),
                true,
                fmt::format("nave_pier_{}_{}", b, side < 0 ? "left" : "right")
            );
            pier->cuts = {
                Plane::from_point_normal({x_pier, yb, 0.0}, {0.0, 0.0, 1.0}),
                Plane::from_point_normal({x_pier, yb, 698.0}, {0.0, 0.0, -1.0}),
            };
            scene.add(pier, pier_group);

            // Bifurcated spruce Y-fork capital seated onto the pier at z = 700 mm, branching inward into the pointed Gothic arch
            const Point fork_origin(x_pier, yb, 665.0);
            const Vector x_col(-s * cs, 0.0, sn);
            const Vector y_col(0.0, -s, 0.0);
            const Vector z_col(s * sn, 0.0, cs);
            const Xform xf = Xform::frame_to_world(fork_origin, x_col, y_col, z_col);

            const Point stem_p0 = Point(0.0, 0.0, 40.0).transformed(xf);
            const Point stem_p1 = Point(0.0, 0.0, 710.0).transformed(xf);
            const std::shared_ptr<EdgeRawElement> fork_col = EdgeRawElement::from_registered_stock(
                "raw_fork_1",
                xf,
                56.0,
                Line::from_points(stem_p0, stem_p1),
                fmt::format("fork_capital_{}_{}", b, side < 0 ? "left" : "right")
            );
            fork_col->cuts = {
                Plane::from_point_normal({x_pier, yb, 700.0}, {0.0, 0.0, 1.0}),
            };
            scene.add(fork_col, fork_group);

            // Clean single-direction seating socket + axial hardwood dowel between pier and fork capital
            const std::shared_ptr<JointBeamElement> cap_seat = std::make_shared<JointBeamElement>();
            cap_seat->name = fmt::format("pier_fork_seat_{}_{}", b, side < 0 ? "L" : "R");
            cap_seat->is_visible = false;
            cap_seat->targets = {pier->guid(), fork_col->guid()};
            cap_seat->target_insertions = {{{0.0, -s, 0.0}, {0.0, 0.0, 1.0}}, {{0.0, s, 0.0}, {0.0, 0.0, -1.0}}};
            JointCutStep sp;
            sp.label = "A2";
            sp.target = 0;
            sp.removal = box_z({x_pier, yb, 692.0}, 18.0, 18.0, 10.0);
            JointCutStep sf;
            sf.label = "B2";
            sf.target = 1;
            sf.removal = box_z({x_pier, yb, 706.0}, 18.0, 18.0, 10.0);
            cap_seat->steps = {sp, sf};
            scene.add(cap_seat, joint_group);
            scene.add_interaction(cap_seat, pier, cap_seat->interaction(0));
            scene.add_interaction(cap_seat, fork_col, cap_seat->interaction(1));

            const Line cap_pin_axis = Line::from_points({x_pier, yb, 650.0}, {x_pier, yb, 750.0});
            const std::shared_ptr<JointPinElement> cap_pin =
                std::make_shared<JointPinElement>(cap_pin_axis, 9.0, 0.03);
            cap_pin->name = fmt::format("pier_fork_pin_{}_{}", b, side < 0 ? "L" : "R");
            scene.add(cap_pin, joint_group);
            Line cap_bore = cap_pin_axis;
            cap_bore.extend_equally(20.0);
            for (size_t m = 0; m < 2; m++) {
                const std::shared_ptr<EdgeRawElement>& t = m == 0 ? pier : fork_col;
                const std::shared_ptr<JointElement> bore = JointElement::drill(cap_bore, 9.0);
                bore->name = fmt::format("pier_fork_bore_{}_{}_{}", b, side < 0 ? "L" : "R", m);
                bore->is_visible = false;
                scene.add(bore, joint_group);
                scene.add_interaction(bore, t, bore->interaction(0));
            }

            // Tall pointed Gothic arch rafter engaged by BOTH limbs of the Y-fork capital
            const Point eave(s * 965.0, yb, 1255.0);
            const Point crown(0.0, yb, 2110.0);
            const Vector r_dir = (crown - eave).normalized();
            const std::shared_ptr<EdgeRawElement> rafter = EdgeRawElement::from_stock(
                Line::from_points(eave - r_dir * 30.0, crown + r_dir * 65.0),
                68.0,
                side < 0 ? "raw_log_0" : "raw_log_1",
                40.0 * static_cast<double>(b) + (side < 0 ? 0.0 : 95.0),
                true,
                fmt::format("arch_rafter_{}_{}", b, side < 0 ? "left" : "right")
            );
            rafter->cuts = {
                Plane::from_point_normal(eave, r_dir),
                Plane::from_point_normal(crown + r_dir * 52.0, r_dir * -1.0),
            };
            scene.add(rafter, rafter_group);

            const std::shared_ptr<JointBeamElement> stem_joint = JointBeamElement::from_library(
                "pegged_angled_stopped_dovetail_half_lap",
                *fork_col,
                *rafter,
                {{"flare", 0.24}, {"stop", 0.72}}
            );
            stem_joint->name = fmt::format("fork_stem_dovetail_{}_{}", b, side < 0 ? "L" : "R");
            scene.add(stem_joint, joint_group);
            scene.add_interaction(stem_joint, fork_col, stem_joint->interaction(0));
            scene.add_interaction(stem_joint, rafter, stem_joint->interaction(1));

            const Point br0 = Point(110.0, 0.0, 460.0).transformed(xf);
            const Point br1 = Point(384.5, 0.0, 794.9).transformed(xf);
            const std::shared_ptr<EdgeRawElement> branch =
                fork_col->branch_proxy(44.0, Line::from_points(br0, br1));
            const std::shared_ptr<JointBeamElement> branch_joint = JointBeamElement::from_library(
                "pegged_angled_stopped_dovetail_half_lap",
                *branch,
                *rafter,
                {{"flare", 0.24}, {"stop", 0.72}}
            );
            branch_joint->name = fmt::format("fork_branch_dovetail_{}_{}", b, side < 0 ? "L" : "R");
            scene.add(branch_joint, joint_group);
            scene.add_interaction(branch_joint, fork_col, branch_joint->interaction(0));
            scene.add_interaction(branch_joint, rafter, branch_joint->interaction(1));

            if (side < 0)
                rafters_left.push_back(rafter);
            else
                rafters_right.push_back(rafter);
        }

        const std::shared_ptr<JointBeamElement> apex = JointBeamElement::from_library(
            "pegged_angled_stopped_dovetail_half_lap",
            *rafters_right[b],
            *rafters_left[b],
            {{"flare", 0.22}, {"stop", 0.78}}
        );
        apex->name = fmt::format("pointed_crown_apex_{}", b);
        scene.add(apex, joint_group);
        scene.add_interaction(apex, rafters_right[b], apex->interaction(0));
        scene.add_interaction(apex, rafters_left[b], apex->interaction(1));
    }

    Settings conical_settings = scene.settings;
    conical_settings.joint_parameters[10] = 0.55;
    conical_settings.joint_parameters[11] = JointPlateElement::cross_half_lap_id(CrossDrills::one);

    struct PurlinSpec {
        double x;
        bool on_left;
        std::string name;
    };
    const std::array<PurlinSpec, 2> purlin_specs = {{
        {-360.0, true, "nave_purlin_left"},
        {360.0, false, "nave_purlin_right"},
    }};

    for (size_t p = 0; p < purlin_specs.size(); p++) {
        const PurlinSpec& ps = purlin_specs[p];
        const double sp = ps.on_left ? -1.0 : 1.0;
        const Vector r_tan = Vector(-sp * 965.0, 0.0, 2110.0 - 1255.0).normalized();
        const Vector roof_n(sp * r_tan[2], 0.0, std::abs(r_tan[0]));
        const double z_rafter = 2110.0 - std::abs(ps.x) * (2110.0 - 1255.0) / 965.0;
        const Point p_ref = Point(ps.x, 0.0, z_rafter) + roof_n * 72.0;

        const std::shared_ptr<EdgeRawElement> purlin = EdgeRawElement::from_stock(
            Line::from_points({p_ref[0], -660.0, p_ref[2]}, {p_ref[0], 660.0, p_ref[2]}),
            76.0,
            p == 0 ? "raw_log_0" : "raw_log_1",
            35.0 + 160.0 * static_cast<double>(p),
            true,
            ps.name
        );
        purlin->cuts = {
            Plane::from_point_normal({p_ref[0], -640.0, p_ref[2]}, {0.0, 1.0, 0.0}),
            Plane::from_point_normal({p_ref[0], 640.0, p_ref[2]}, {0.0, -1.0, 0.0}),
        };
        scene.add(purlin, purlin_group);

        for (size_t b = 0; b < bay_y.size(); b++) {
            const std::shared_ptr<EdgeRawElement>& rafter =
                ps.on_left ? rafters_left[b] : rafters_right[b];
            double tr = 0.5;
            double tp = 0.5;
            Intersection::line_line_parameters(rafter->chord(), purlin->chord(), tr, tp, 0.0, false, false);
            const Point pr = rafter->chord().point_at(tr);
            const Point pp = purlin->chord().point_at(tp);

            const InteractionContactAxis contact(
                Line::from_points(pp, pr),
                tp,
                tr,
                0,
                0,
                0,
                0
            );
            const std::shared_ptr<JointBeamElement> conical = JointBeamElement::from_contact(
                *purlin, *rafter, contact, 275.0, 0.91, 1, conical_settings
            );
            conical->name = fmt::format("purlin_conical_{}_{}", p, b);
            conical->line_radius = 8.0;
            conical->target_insertions = {{roof_n * -1.0}, {roof_n}};
            scene.add(conical, joint_group);
            scene.add_interaction(conical, purlin, conical->interaction(0));
            scene.add_interaction(conical, rafter, conical->interaction(1));

            const Line pin_axis = Line::from_points(pr - roof_n * 28.0, pp + roof_n * 28.0);
            const std::shared_ptr<JointPinElement> pin =
                std::make_shared<JointPinElement>(pin_axis, 8.0, 0.03);
            pin->name = fmt::format("purlin_pin_{}_{}", p, b);
            scene.add(pin, joint_group);
        }
    }

    std::cout << scene << std::endl;
    scene.pb_dump(pb_path("live"));
    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
Two-bay pointed Gothic tree-fork portal nave (Thesis Appendix A Fig. A.3 B-C): four vertical roundwood piers dowelled into bifurcated spruce Y-fork capitals branch inward so both limbs of each natural fork triangulate the pointed Gothic arch rafters, tied longitudinally by raw-wood purlins in eccentric conical cross-laps.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_edge_raw_fork_arch --parallel 6 && ./build/element_edge_raw_fork_arch && ../bash/publish-scene.sh --target element_edge_raw_fork_arch

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
