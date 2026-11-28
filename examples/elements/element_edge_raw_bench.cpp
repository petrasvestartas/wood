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

Mesh axis_box(const Point& c, double hx, double hy, double hz) {
    return frame_box(c, Vector::x_axis(), Vector::y_axis(), Vector::z_axis(), hx, hy, hz);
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

/// Minimally milled round-wood tenon cutter with direct 45-degree chamfered shoulder bevels (Thesis Fig. 5.44 & Fig. 5.23).
Mesh chamfered_tenon_side_cutter(
    const Point& p_sh,
    const Vector& u_up,
    const Vector& e_rad,
    const Vector& e_ext,
    double tenon_len,
    double th,
    double sh,
    double cham,
    double h_ext
) {
    const double u_hi = tenon_len + 30.0;
    const double v_max = 92.0;
    const Mesh box_tenon = frame_box(
        p_sh + u_up * (0.5 * u_hi) + e_rad * (0.5 * (th + v_max)),
        u_up,
        e_rad,
        e_ext,
        0.5 * u_hi,
        0.5 * (v_max - th),
        h_ext
    );
    const Mesh hull_chamfer = convex_prism(
        p_sh,
        u_up,
        e_rad,
        e_ext,
        {
            {0.0, sh},
            {16.0, sh},
            {16.0, v_max},
            {-cham, v_max},
            {-cham, sh + cham},
        },
        h_ext
    );
    return shells_side_by_side({box_tenon, hull_chamfer});
}

Mesh chamfered_soffit_seat(const Point& p_sh, double shx, double shy) {
    return convex_prism(
        Point(p_sh[0], p_sh[1], p_sh[2] + 0.8),
        Vector::x_axis(),
        Vector(0.0, 0.0, -1.0),
        Vector::y_axis(),
        {
            {-shx - 2.0, 0.0},
            {shx + 2.0, 0.0},
            {shx + 36.0, 34.0},
            {-shx - 36.0, 34.0},
        },
        shy + 26.0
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

/// Cantilevered raw-wood stave bench prototype (Thesis Fig. 5.22 B, 5.23, 5.44): eight vertical round-wood legs with four-sided chamfered tenon-mortise cuts supporting four grooved and dowelled cantilevered staves.
int main() {

    WoodSession scene("element_edge_raw_bench");

    const std::array<std::string, 2> long_stocks = {"raw_log_0", "raw_log_1"};
    const std::array<std::string, 4> leg_stocks = {"raw_log_0", "raw_log_1", "raw_log_2", "raw_log_3"};
    const std::array<double, 4> y_centers = {144.0, 48.0, -48.0, -144.0};

    // Oriented as in Thesis Fig. 5.23 exploded diagram: legs on +X (right), 4 grooved staves cantilevering toward -X (left)
    const std::array<double, 2> x_rows = {132.0, 236.0};
    const double x_cantilever_end = -560.0;
    const double x_leg_end = 298.0;
    const double y_outer = 192.0;
    const double z_shoulder = 504.0;
    const double z_top = 586.0;

    // Minimally milled round-wood tenon with narrow 3.5 mm bearing shoulder and tall 74 mm 45-degree chamfers (Thesis Fig. 5.44)
    const double thx = 20.0;
    const double thy = 13.5;
    const double shx = 23.5;
    const double shy = 17.0;
    const double cham = 74.0;

    const std::shared_ptr<TreeNode> wall_group = scene.group_named("wall_legs");
    const std::shared_ptr<TreeNode> deck_group = scene.group_named("cantilever_deck");
    const std::shared_ptr<TreeNode> dowel_group = scene.group_named("dowels");

    std::array<std::vector<std::shared_ptr<EdgeRawElement>>, 2> legs;
    std::vector<std::shared_ptr<EdgeRawElement>> staves;

    // 1. Two rows of four vertical round-wood legs preserving round bark cylinders and 4-sided 45-degree chamfered top tenons (Fig. 5.23 & Fig. 5.44)
    for (size_t r = 0; r < 2; r++) {
        const double xw = x_rows[r];
        for (size_t i = 0; i < 4; i++) {
            const double yc = y_centers[i];
            const std::shared_ptr<EdgeRawElement> leg = EdgeRawElement::from_stock(
                Line::from_points({xw, yc, -25.0}, {xw, yc, z_top + 25.0}),
                52.0,
                leg_stocks[(i + 2 * r) % 4],
                35.0 + 55.0 * static_cast<double>(i + 2 * r),
                true,
                fmt::format("wall_leg_{}_{}", r, i)
            );
            leg->cuts = {
                Plane::from_point_normal({xw, yc, 0.0}, {0.0, 0.0, 1.0}),
                Plane::from_point_normal({xw, yc, z_top}, {0.0, 0.0, -1.0}),
            };
            // Light inner side-to-side contact strips ONLY between adjacent legs (outer bark preserved so chamfered cuts read clearly!)
            if (i > 0)
                leg->cuts.push_back(Plane::from_point_normal({xw, yc + 47.6, 260.0}, {0.0, -1.0, 0.0}));
            if (i + 1 < 4)
                leg->cuts.push_back(Plane::from_point_normal({xw, yc - 47.6, 260.0}, {0.0, 1.0, 0.0}));
            leg->cuts.push_back(Plane::from_point_normal(
                {r == 0 ? 183.6 : 184.4, yc, 260.0},
                {r == 0 ? -1.0 : 1.0, 0.0, 0.0}
            ));

            scene.add(leg, wall_group);
            legs[r].push_back(leg);

            const Point p_sh(xw, yc, z_shoulder);
            const Vector leg_way(0.0, 0.0, 1.0);
            const double tenon_h = z_top - z_shoulder;

            const Mesh cham_px = chamfered_tenon_side_cutter(
                p_sh, Vector::z_axis(), Vector::x_axis(), Vector::y_axis(), tenon_h, thx, shx, cham, 72.0
            );
            subtract_solid(
                scene, leg, cham_px, leg_way, fmt::format("leg_chamfer_px_{}_{}", r, i), wall_group
            );

            for (int sy : {-1, 1}) {
                const Mesh cham_y = chamfered_tenon_side_cutter(
                    p_sh,
                    Vector::z_axis(),
                    Vector(0.0, static_cast<double>(sy), 0.0),
                    Vector::x_axis(),
                    tenon_h,
                    thy,
                    shy,
                    cham,
                    72.0
                );
                subtract_solid(
                    scene,
                    leg,
                    cham_y,
                    leg_way,
                    fmt::format("leg_chamfer_{}_{}_{}", sy < 0 ? "ny" : "py", r, i),
                    wall_group
                );
            }
        }
    }

    // 2. Four cantilevered raw-wood deck staves surfaced flat on top and outer flanks, round bark soffits below, longitudinal side grooves
    for (size_t i = 0; i < 4; i++) {
        const double yc = y_centers[i];
        const std::shared_ptr<EdgeRawElement> stave = EdgeRawElement::from_stock(
            Line::from_points({x_cantilever_end - 25.0, yc, 548.0}, {x_leg_end + 25.0, yc, 548.0}),
            55.0,
            long_stocks[i % 2],
            i == 1 ? 285.0 : (20.0 + 85.0 * static_cast<double>(i)),
            true,
            fmt::format("deck_stave_{}", i)
        );
        stave->cuts = {
            Plane::from_point_normal({x_cantilever_end, yc, 548.0}, {1.0, 0.0, 0.0}),
            Plane::from_point_normal({x_leg_end, yc, 548.0}, {-1.0, 0.0, 0.0}),
            Plane::from_point_normal({-130.0, yc, z_top}, {0.0, 0.0, -1.0}),
            Plane::from_point_normal(
                {-130.0, i == 0 ? y_outer : (yc + 57.4), 548.0}, {0.0, -1.0, 0.0}
            ),
            Plane::from_point_normal(
                {-130.0, i == 3 ? -y_outer : (yc - 47.4), 548.0}, {0.0, 1.0, 0.0}
            ),
        };
        scene.add(stave, deck_group);
        staves.push_back(stave);

        if (i > 0) {
            subtract_solid(
                scene,
                stave,
                axis_box({-130.0, yc + 58.0, 504.0}, 460.0, 10.8, 48.0),
                Vector(0.0, 0.0, -1.0),
                fmt::format("stave_rabbet_py_{}", i),
                deck_group
            );
        }
        if (i + 1 < 4) {
            subtract_solid(
                scene,
                stave,
                axis_box({-130.0, yc - 48.0, 576.5}, 460.0, 10.8, 24.5),
                Vector(0.0, 0.0, -1.0),
                fmt::format("stave_rabbet_ny_{}", i),
                deck_group
            );
        }

        const double tenon_h = z_top - z_shoulder;
        for (size_t r = 0; r < 2; r++) {
            const double xw = x_rows[r];
            const Point p_sh(xw, yc, z_shoulder);

            const Mesh cham_nx = chamfered_tenon_side_cutter(
                p_sh, Vector::z_axis(), Vector(-1.0, 0.0, 0.0), Vector::y_axis(), tenon_h, thx, shx, cham, 72.0
            );
            const Mesh local_seat = chamfered_soffit_seat(p_sh, shx, shy);
            const Mesh mortise = axis_box({xw, yc, 558.0}, thx + 0.9, thy + 0.9, 65.0);

            const std::shared_ptr<JointBeamElement> corner = std::make_shared<JointBeamElement>();
            corner->name = fmt::format("bench_chamfered_tm_{}_{}", r, i);
            corner->is_visible = false;
            corner->targets = {legs[r][i]->guid(), stave->guid()};
            corner->target_insertions = {{{0.0, 0.0, 1.0}}, {{0.0, 0.0, -1.0}}};

            JointCutStep step_leg;
            step_leg.label = "A2";
            step_leg.target = 0;
            step_leg.removal = cham_nx;

            JointCutStep step_stave;
            step_stave.label = "B2";
            step_stave.target = 1;
            step_stave.removal = shells_side_by_side({local_seat, mortise});

            corner->steps = {step_leg, step_stave};
            scene.add(corner, deck_group);
            scene.add_interaction(corner, legs[r][i], corner->interaction(0));
            scene.add_interaction(corner, stave, corner->interaction(1));
        }
    }

    // 3. Transverse 10 mm radius wooden dowels (Fig. 5.23)
    const std::array<double, 2> z_wall_dowels = {85.0, 365.0};
    for (size_t r = 0; r < 2; r++) {
        const double xw = x_rows[r];
        for (size_t k = 0; k < z_wall_dowels.size(); k++) {
            const Line pin_line = Line::from_points(
                {xw, -y_outer + 3.0, z_wall_dowels[k]}, {xw, y_outer - 3.0, z_wall_dowels[k]}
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

    const std::array<double, 4> x_deck_dowels = {184.0, -35.0, -250.0, -465.0};
    for (size_t k = 0; k < x_deck_dowels.size(); k++) {
        const Line pin_line = Line::from_points(
            {x_deck_dowels[k], -y_outer + 1.0, 550.0}, {x_deck_dowels[k], y_outer - 1.0, 550.0}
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
Cantilevered raw-wood stave bench prototype (Thesis Fig. 5.22 B, 5.23 and 5.44): eight vertical scanned spruce round-wood legs arranged in two rows carry minimally milled rectangular through-tenons with four-sided 45-degree chamfered shoulder cuts, supporting four cantilevered seat staves surfaced flat on top and outer flanks while preserving natural round bark soffits underneath, interlocked by stepped longitudinal grooves and 10 mm radius wooden dowels.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target element_edge_raw_bench --parallel 6 && ./build/element_edge_raw_bench && ../bash/publish-scene.sh --target element_edge_raw_bench

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
