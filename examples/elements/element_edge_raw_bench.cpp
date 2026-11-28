#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace {

Mesh axis_box(const Point& c, double hx, double hy, double hz) {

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

/// Cantilevered raw-wood stave bench prototype (Thesis Fig. 5.22 B, 5.23, 5.44): eight vertical wall logs (two rows of four) with flush top tenons supporting four grooved and dowelled cantilevered staves.
int main() {

    WoodSession scene("element_edge_raw_bench");

    const std::array<std::string, 2> long_stocks = {"raw_log_0", "raw_log_1"};
    const std::array<std::string, 4> leg_stocks = {"raw_log_0", "raw_log_1", "raw_log_2", "raw_log_3"};
    const std::array<double, 4> y_centers = {144.0, 48.0, -48.0, -144.0};
    const std::array<double, 2> x_rows = {-236.0, -140.0};
    const double x_back_face = -284.0;
    const double x_front_end = 560.0;
    const double y_outer = 192.0;
    const double z_shoulder = 516.0;
    const double z_top = 600.0;
    const double tenon_hx = 26.0;
    const double tenon_hy = 15.0;

    const std::shared_ptr<TreeNode> wall_group = scene.group_named("wall_legs");
    const std::shared_ptr<TreeNode> deck_group = scene.group_named("cantilever_deck");
    const std::shared_ptr<TreeNode> dowel_group = scene.group_named("dowels");

    std::array<std::vector<std::shared_ptr<EdgeRawElement>>, 2> legs;
    std::vector<std::shared_ptr<EdgeRawElement>> staves;

    // 1. Two rows of four vertical raw-wood wall logs (8 legs total, Fig. 5.23 & Fig. 5.44) with surfaced mating cheeks and flush rectangular top tenons
    for (size_t r = 0; r < 2; r++) {
        const double xw = x_rows[r];
        for (size_t i = 0; i < 4; i++) {
            const double yc = y_centers[i];
            const std::shared_ptr<EdgeRawElement> leg = EdgeRawElement::from_stock(
                Line::from_points({xw, yc, -25.0}, {xw, yc, z_top + 25.0}),
                56.0,
                leg_stocks[(i + 2 * r) % 4],
                30.0 + 55.0 * static_cast<double>(i + 2 * r),
                true,
                fmt::format("wall_leg_{}_{}", r, i)
            );
            leg->cuts = {
                Plane::from_point_normal({xw, yc, 0.0}, {0.0, 0.0, 1.0}),
                Plane::from_point_normal({xw, yc, z_top}, {0.0, 0.0, -1.0}),
                Plane::from_point_normal(
                    {r == 0 ? x_back_face : -187.7, yc, 260.0},
                    {r == 0 ? 1.0 : 1.0, 0.0, 0.0}
                ),
            };
            if (r == 0)
                leg->cuts.push_back(Plane::from_point_normal({-188.3, yc, 260.0}, {-1.0, 0.0, 0.0}));

            // Outer benchmark side cheeks planed flat vertically at y = +-192 mm (Fig. 5.23 photos), inner cheeks surfaced at 96 mm pitch
            leg->cuts.push_back(Plane::from_point_normal(
                {xw, i == 0 ? y_outer : (yc + 47.7), 260.0}, {0.0, -1.0, 0.0}
            ));
            leg->cuts.push_back(Plane::from_point_normal(
                {xw, i == 3 ? -y_outer : (yc - 47.7), 260.0}, {0.0, 1.0, 0.0}
            ));

            scene.add(leg, wall_group);
            legs[r].push_back(leg);

            const double z_mid_t = 0.5 * (z_shoulder + z_top + 30.0);
            const double hz_t = 0.5 * (z_top + 30.0 - z_shoulder);
            const Vector leg_way(0.0, 0.0, 1.0);
            subtract_box(
                scene,
                leg,
                axis_box({xw + tenon_hx + 50.0, yc, z_mid_t}, 50.0, 80.0, hz_t),
                leg_way,
                fmt::format("leg_cheek_px_{}_{}", r, i),
                wall_group
            );
            subtract_box(
                scene,
                leg,
                axis_box({xw, yc - tenon_hy - 50.0, z_mid_t}, 80.0, 50.0, hz_t),
                leg_way,
                fmt::format("leg_cheek_ny_{}_{}", r, i),
                wall_group
            );
            subtract_box(
                scene,
                leg,
                axis_box({xw, yc + tenon_hy + 50.0, z_mid_t}, 80.0, 50.0, hz_t),
                leg_way,
                fmt::format("leg_cheek_py_{}_{}", r, i),
                wall_group
            );
        }
    }

    // 2. Four cantilevered raw-wood deck staves flush with the back wall face, surfaced flat on top and outer flanks, round bark soffits below
    for (size_t i = 0; i < 4; i++) {
        const double yc = y_centers[i];
        const std::shared_ptr<EdgeRawElement> stave = EdgeRawElement::from_stock(
            Line::from_points({x_back_face - 25.0, yc, 558.0}, {x_front_end + 25.0, yc, 558.0}),
            55.0,
            long_stocks[i % 2],
            20.0 + 85.0 * static_cast<double>(i),
            true,
            fmt::format("deck_stave_{}", i)
        );
        stave->cuts = {
            Plane::from_point_normal({x_back_face, yc, 558.0}, {1.0, 0.0, 0.0}),
            Plane::from_point_normal({x_front_end, yc, 558.0}, {-1.0, 0.0, 0.0}),
            Plane::from_point_normal({140.0, yc, z_top}, {0.0, 0.0, -1.0}),
            Plane::from_point_normal(
                {140.0, i == 0 ? y_outer : (yc + 57.4), 558.0}, {0.0, -1.0, 0.0}
            ),
            Plane::from_point_normal(
                {140.0, i == 3 ? -y_outer : (yc - 47.4), 558.0}, {0.0, 1.0, 0.0}
            ),
        };
        scene.add(stave, deck_group);
        staves.push_back(stave);

        // Flat underside bearing across both leg rows + stepped longitudinal side rabbet grooves (Fig. 5.22 B)
        subtract_box(
            scene,
            stave,
            axis_box({-188.0, yc, z_shoulder - 44.2}, 142.0, 68.0, 45.0),
            Vector(0.0, 0.0, -1.0),
            fmt::format("stave_bearing_{}", i),
            deck_group
        );
        if (i > 0) {
            subtract_box(
                scene,
                stave,
                axis_box({140.0, yc + 58.0, 514.2}, 450.0, 10.8, 48.0),
                Vector(0.0, 0.0, -1.0),
                fmt::format("stave_rabbet_py_{}", i),
                deck_group
            );
        }
        if (i + 1 < 4) {
            subtract_box(
                scene,
                stave,
                axis_box({140.0, yc - 48.0, 589.5}, 450.0, 10.8, 25.5),
                Vector(0.0, 0.0, -1.0),
                fmt::format("stave_rabbet_ny_{}", i),
                deck_group
            );
        }

        // Twin flush through-mortises engaging the back and front vertical wall legs under stave_i
        const double z_mid_t = 0.5 * (z_shoulder + z_top + 30.0);
        const double hz_t = 0.5 * (z_top + 30.0 - z_shoulder);
        for (size_t r = 0; r < 2; r++) {
            const double xw = x_rows[r];
            const std::shared_ptr<JointBeamElement> corner = std::make_shared<JointBeamElement>();
            corner->name = fmt::format("bench_tenon_mortise_{}_{}", r, i);
            corner->is_visible = false;
            corner->targets = {legs[r][i]->guid(), stave->guid()};
            corner->target_insertions = {{{0.0, 0.0, 1.0}}, {{0.0, 0.0, -1.0}}};

            JointCutStep step_leg;
            step_leg.label = "A2";
            step_leg.target = 0;
            step_leg.removal = axis_box({xw - tenon_hx - 50.0, yc, z_mid_t}, 50.0, 80.0, hz_t);

            JointCutStep step_stave;
            step_stave.label = "B2";
            step_stave.target = 1;
            step_stave.removal =
                axis_box({xw, yc, 558.0}, tenon_hx + 0.9, tenon_hy + 0.9, 65.0);

            corner->steps = {step_leg, step_stave};
            scene.add(corner, deck_group);
            scene.add_interaction(corner, legs[r][i], corner->interaction(0));
            scene.add_interaction(corner, stave, corner->interaction(1));
        }
    }

    // 3. Transverse 10 mm radius wooden dowels (Fig. 5.23): 2 heights across each row of legs + 4 stations across the cantilevered seat
    const std::array<double, 2> z_wall_dowels = {85.0, 420.0};
    for (size_t r = 0; r < 2; r++) {
        const double xw = x_rows[r];
        for (size_t k = 0; k < z_wall_dowels.size(); k++) {
            const Line pin_line = Line::from_points(
                {xw, -y_outer + 1.0, z_wall_dowels[k]}, {xw, y_outer - 1.0, z_wall_dowels[k]}
            );
            const std::shared_ptr<JointPinElement> pin =
                std::make_shared<JointPinElement>(pin_line, 10.0, 0.02);
            pin->name = fmt::format("wall_dowel_{}_{}", r, k);
            scene.add(pin, dowel_group);

            Line bore_line = pin_line;
            bore_line.extend_equally(35.0);
            for (size_t i = 0; i < 4; i++) {
                const std::shared_ptr<JointElement> bore = JointElement::drill(bore_line, 10.0);
                bore->name = fmt::format("wall_bore_{}_{}_{}", r, k, i);
                bore->is_visible = false;
                scene.add(bore, dowel_group);
                scene.add_interaction(bore, legs[r][i], bore->interaction(0));
            }
        }
    }

    const std::array<double, 4> x_deck_dowels = {-188.0, 30.0, 250.0, 465.0};
    for (size_t k = 0; k < x_deck_dowels.size(); k++) {
        const Line pin_line = Line::from_points(
            {x_deck_dowels[k], -y_outer + 1.0, 562.0}, {x_deck_dowels[k], y_outer - 1.0, 562.0}
        );
        const std::shared_ptr<JointPinElement> pin =
            std::make_shared<JointPinElement>(pin_line, 10.0, 0.02);
        pin->name = fmt::format("deck_dowel_{}", k);
        scene.add(pin, dowel_group);

        Line bore_line = pin_line;
        bore_line.extend_equally(35.0);
        for (size_t i = 0; i < 4; i++) {
            const std::shared_ptr<JointElement> bore = JointElement::drill(bore_line, 10.0);
            bore->name = fmt::format("deck_bore_{}_{}", k, i);
            bore->is_visible = false;
            scene.add(bore, dowel_group);
            scene.add_interaction(bore, staves[i], bore->interaction(0));
        }
    }

    std::cout << scene << std::endl;
    scene.pb_dump(pb_path("live"));
    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
Cantilevered raw-wood stave bench prototype (Thesis Fig. 5.22 B, 5.23 and 5.44): eight vertical scanned spruce wall logs arranged in two cheek-to-cheek rows with minimally milled flush rectangular top tenons support four cantilevered seat staves surfaced flat on top and on both outer flanks while preserving natural round bark soffits underneath, interlocked by longitudinal rabbet grooves and 10 mm radius transverse wooden dowels.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_edge_raw_bench --parallel 6 && ./build/element_edge_raw_bench && ../bash/publish-scene.sh --target element_edge_raw_bench

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
