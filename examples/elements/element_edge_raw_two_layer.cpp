#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace {

Mesh box_solid(const Point& c, double hx, double hy, double hz) {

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

} // namespace

/// Two-layer vertical reciprocal raw-wood prototype reconstructing the physical lab frame on a mortised timber base plate (Thesis Fig. 5.60, 5.61).
int main() {

    WoodSession scene("element_edge_raw_two_layer");

    const std::array<std::string, 2> long_stocks = {"raw_log_0", "raw_log_1"};
    const std::array<std::string, 2> short_stocks = {"raw_log_2", "raw_log_3"};

    const std::shared_ptr<TreeNode> base_group = scene.group_named("base_plate");
    const Polyline base_loop =
        Polyline::rectangle(Point(-720.0, -210.0, 0.0), Vector::x_axis(), Vector::y_axis(), 1440.0, 420.0);
    const std::shared_ptr<FacePlanarElement> base = std::make_shared<FacePlanarElement>(
        base_loop, base_loop.translated(Vector(0.0, 0.0, 62.0)), "base_slab"
    );
    scene.add(base, base_group);

    // Four upright columns grouped as left and right pairs flanking a wide central reciprocal window (Thesis Fig. 5.61 C)
    const std::shared_ptr<TreeNode> col_group = scene.group_named("columns");
    const std::array<std::pair<double, double>, 4> col_x = {{
        {-455.0, -430.0},
        {-205.0, -230.0},
        {205.0, 230.0},
        {455.0, 430.0},
    }};
    const double z_foot = 22.0;
    const double z_col_top = 1240.0;
    const double tenon_h = 24.0;

    std::vector<std::shared_ptr<EdgeRawElement>> columns;

    for (size_t c = 0; c < 4; c++) {
        const double x0 = col_x[c].first;
        const double x1 = col_x[c].second;
        const std::shared_ptr<EdgeRawElement> col = EdgeRawElement::from_stock(
            Line::from_points({x0, 0.0, z_foot - 20.0}, {x1, 0.0, z_col_top + 20.0}),
            74.0,
            long_stocks[c % 2],
            55.0 + 40.0 * static_cast<double>(c),
            true,
            fmt::format("upright_col_{}", c)
        );
        col->cuts = {
            Plane::from_point_normal({x0, 0.0, z_foot}, {0.0, 0.0, 1.0}),
            Plane::from_point_normal({x1, 0.0, z_col_top}, {0.0, 0.0, -1.0}),
        };
        scene.add(col, col_group);

        subtract_box(
            scene,
            col,
            box_solid({x0 + tenon_h + 65.0, 0.0, 35.0}, 65.0, 110.0, 30.0),
            Vector(0.0, 0.0, -1.0),
            fmt::format("col_cheek_px_{}", c),
            col_group
        );
        subtract_box(
            scene,
            col,
            box_solid({x0, -tenon_h - 65.0, 35.0}, 110.0, 65.0, 30.0),
            Vector(0.0, 0.0, -1.0),
            fmt::format("col_cheek_ny_{}", c),
            col_group
        );
        subtract_box(
            scene,
            col,
            box_solid({x0, tenon_h + 65.0, 35.0}, 110.0, 65.0, 30.0),
            Vector(0.0, 0.0, -1.0),
            fmt::format("col_cheek_py_{}", c),
            col_group
        );

        const std::shared_ptr<JointBeamElement> foot = std::make_shared<JointBeamElement>();
        foot->name = fmt::format("col_foot_joint_{}", c);
        foot->is_visible = false;
        foot->targets = {base->guid(), col->guid()};
        foot->target_insertions = {{{0.0, 0.0, 1.0}}, {{0.0, 0.0, -1.0}}};

        JointCutStep step_slab;
        step_slab.label = "A2";
        step_slab.target = 0;
        step_slab.removal = box_solid({x0, 0.0, 42.0}, tenon_h + 2.0, tenon_h + 2.0, 24.0);

        JointCutStep step_col;
        step_col.label = "B2";
        step_col.target = 1;
        step_col.removal = box_solid({x0 - tenon_h - 65.0, 0.0, 35.0}, 65.0, 110.0, 30.0);

        foot->steps = {step_slab, step_col};
        scene.add(foot, col_group);
        scene.add_interaction(foot, base, foot->interaction(0));
        scene.add_interaction(foot, col, foot->interaction(1));
        columns.push_back(col);
    }

    // Six reciprocal front/back rails matching Fig. 5.61 C: two short outer rails + one full-span opposite rail at bottom and top tiers
    struct RailSpec {
        double y;
        double x0;
        double x1;
        double z0;
        double z1;
        std::string stock;
        std::vector<size_t> cols;
        std::string name;
    };
    const std::array<RailSpec, 6> rail_specs = {{
        {-80.0, -610.0, -65.0, 260.0, 295.0, short_stocks[0], {0, 1}, "front_bot_left"},
        {-80.0, 65.0, 610.0, 295.0, 260.0, short_stocks[1], {2, 3}, "front_bot_right"},
        {80.0, -630.0, 630.0, 455.0, 415.0, long_stocks[0], {0, 1, 2, 3}, "back_low_span"},
        {-80.0, -630.0, 630.0, 775.0, 815.0, long_stocks[1], {0, 1, 2, 3}, "front_high_span"},
        {80.0, -610.0, -65.0, 975.0, 940.0, short_stocks[1], {0, 1}, "back_top_left"},
        {80.0, 65.0, 610.0, 940.0, 975.0, short_stocks[0], {2, 3}, "back_top_right"},
    }};

    const std::shared_ptr<TreeNode> rail_group = scene.group_named("horizontal_rails");
    const std::shared_ptr<TreeNode> joint_group = scene.group_named("double_sided_conical_joints");

    Settings conical_settings = scene.settings;
    conical_settings.joint_parameters[10] = 0.55;
    conical_settings.joint_parameters[11] = JointPlateElement::cross_half_lap_id(CrossDrills::one);

    for (size_t r = 0; r < rail_specs.size(); r++) {
        const RailSpec& spec = rail_specs[r];
        const Vector dir = Vector(spec.x1 - spec.x0, 0.0, spec.z1 - spec.z0).normalized();
        const std::shared_ptr<EdgeRawElement> rail = EdgeRawElement::from_stock(
            Line::from_points(
                Point(spec.x0, spec.y, spec.z0) - dir * 20.0,
                Point(spec.x1, spec.y, spec.z1) + dir * 20.0
            ),
            74.0,
            spec.stock,
            35.0 * static_cast<double>(r),
            true,
            spec.name
        );
        rail->cuts = {
            Plane::from_point_normal({spec.x0, spec.y, spec.z0}, {1.0, 0.0, 0.0}),
            Plane::from_point_normal({spec.x1, spec.y, spec.z1}, {-1.0, 0.0, 0.0}),
        };
        scene.add(rail, rail_group);

        const double y_sign = spec.y > 0.0 ? 1.0 : -1.0;
        for (size_t c : spec.cols) {
            const Point c0 = columns[c]->chord().start();
            const Point c1 = columns[c]->chord().end();
            const Point r0 = rail->chord().start();
            const Point r1 = rail->chord().end();
            const Line col_xz = Line::from_points({c0[0], 0.0, c0[2]}, {c1[0], 0.0, c1[2]});
            const Line rail_xz = Line::from_points({r0[0], 0.0, r0[2]}, {r1[0], 0.0, r1[2]});
            double tc = 0.5;
            double tr = 0.5;
            Intersection::line_line_parameters(col_xz, rail_xz, tc, tr, 0.0, false, false);
            const Point p_xz = col_xz.point_at(tc);

            const InteractionContactAxis contact(
                Line::from_points({p_xz[0], spec.y, p_xz[2]}, {p_xz[0], 0.0, p_xz[2]}),
                tr,
                tc,
                0,
                0,
                0,
                0
            );
            const std::shared_ptr<JointBeamElement> conical = JointBeamElement::from_contact(
                *rail, *columns[c], contact, 290.0, 0.91, 1, conical_settings
            );
            conical->name = fmt::format("conical_{}_{}", r, c);
            conical->line_radius = 8.0;
            conical->target_insertions = {
                {{0.0, -y_sign, 0.0}}, {{0.0, 0.0, -1.0}, {0.0, y_sign, 0.0}}
            };
            scene.add(conical, joint_group);
            scene.add_interaction(conical, rail, conical->interaction(0));
            scene.add_interaction(conical, columns[c], conical->interaction(1));

            const Line pin_axis = Line::from_points(
                {p_xz[0], -y_sign * 28.0, p_xz[2]}, {p_xz[0], spec.y + y_sign * 34.0, p_xz[2]}
            );
            const std::shared_ptr<JointPinElement> pin =
                std::make_shared<JointPinElement>(pin_axis, 8.0, 0.03);
            pin->name = fmt::format("pin_{}_{}", r, c);
            scene.add(pin, joint_group);
        }
    }

    std::cout << scene << std::endl;
    scene.pb_dump(pb_path("live"));
    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
Two-layer vertical reciprocal raw-wood prototype (Thesis Fig. 5.60 and Fig. 5.61): four upright scanned spruce columns mortised into a timber base plate flank a central window while six alternating front (-Y) and back (+Y) horizontal raw-wood rails clamp both faces of the columns via double-sided 6-cut conical cross-lap joints and flush transverse pins.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_edge_raw_two_layer --parallel 6 && ./build/element_edge_raw_two_layer && ../bash/publish-scene.sh --target element_edge_raw_two_layer

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
