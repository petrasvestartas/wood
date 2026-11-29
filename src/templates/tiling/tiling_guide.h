#pragma once
#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace wood_tiling {

// ═══════════════════════════════════════════════════════════════════════════
// TilingGuide
// ═══════════════════════════════════════════════════════════════════════════

/// Inputs of a field-guided or geodesic-course free-form brick/tile shell (Du et al. IASS 2023; Vaxman Directional; Adiels et al. IASS 2017).
struct TilingGuide {
    static constexpr int STAGGERED = 0; // Penalizes parallel adjacent brick joints in 2x2 quad cycles (Eq. 2).
    static constexpr int RUNNING_BOND = 1; // Rewards 1-quad shifted parallel courses while penalizing stack joints (Eq. 3).
    static constexpr int HERRINGBONE = 2; // Rewards 90-degree stepped perpendicular L-pairs (Section 3.4).
    static constexpr int GEODESIC_COURSES = 3; // Constant-bed-height geodesic coordinate courses with running-bond bricks (Adiels et al. 2017).

    static constexpr int STANDARD_TILES = 0; // Constant-size rectangular tiles 2h x h x t with trimmed boundary half-tiles.
    static constexpr int MERGED_BLOCKS = 1; // Merged brick polygons extruded into watertight planar-sided blocks.
    static constexpr int SURFACE_TILES = 2; // The form-found shell as a surface without thickness and every brick polygon a thin tile on it (Du et al. 2023 Section 3.5).

    Mesh shell; // Input free-form shell surface triangle/polygon mesh in mm.
    int pattern = RUNNING_BOND; // Brick bond / topology mode (STAGGERED, RUNNING_BOND, HERRINGBONE, GEODESIC_COURSES).
    int materialisation = STANDARD_TILES; // Geometric output mode (STANDARD_TILES, MERGED_BLOCKS or SURFACE_TILES).
    double tile_width = 140.0; // Target quad edge or geodesic bed-joint height h in mm (full brick length is 2 * tile_width).
    double thickness = 28.0; // Oriented brick or block thickness in mm.
    double shell_thickness = 24.0; // Closed manifold substrate shell thickness in mm when include_shell is true.
    double mortar_gap = 6.0; // Clearance mortar gap around constant-size standard bricks in mm.
    double fit_tolerance = 4.0; // SURFACE_TILES: mm a standard tile's corner may land from its quad pair's corner; beyond, the tile is cut to the pair.
    double orientation_degrees = 0.0; // Rotation offset of the 4-RoSy field in degrees (e.g. 0 or 45).
    int shapeup_iterations = 60; // ShapeUp local-global squareness regularization iterations (0 disables ShapeUp).
    double shapeup_closeness = 0.04; // Soft closeness weight retaining the quad mesh near the extended shell.
    double shapeup_smoothness = 0.02; // Laplacian fairness weight during ShapeUp regularization.
    double penalty_weight = 0.35; // BIP penalty weight w_P against parallel stack-bond pairs.
    double reward_weight = 0.30; // BIP reward weight w_R / w_H for running-bond or herringbone pairs.
    double border_weight = 0.60; // BIP matching weight (< 1) on boundary quads so cut half-tiles concentrate at borders.
    bool align_boundary = false; // Leaves 4-RoSy field free at boundaries by default (Du et al. 2023 Section 3.1).
    bool include_shell = true; // Emits the closed watertight manifold shell substrate underneath the bricks.
    bool polar_geodesics = true; // Seeds GEODESIC_COURSES from inner oculus holes (polar geodesic coordinates) when present.
    bool planar_sides = true; // Planarizes shared side-joint quads in MERGED_BLOCKS mode.
    bool trim_base = false; // Clips springing elements along z = base_z when true.
    double base_z = 0.0; // Horizontal springing datum plane z in mm.

    /// The 3.0 m oculus vault form-found with compas_tna (tools/tna): four corner supports and the oculus coming down to one, subdivided.
    static Mesh tna_vault_surface();

    /// Loads the 3.0 m x 3.0 m x 1.22 m four-corner funicular vault shell (materialisation_cm.3dm).
    static Mesh materialisation_vault_shell();

    /// Loads the 5.12 m x 6.27 m x 2.55 m cantilevered three-support free-form shell (materialisation.3dm).
    static Mesh materialisation_tripod_shell();

    /// Running-bond planar-sided brick blocks on the 3 m funicular shell.
    static TilingGuide funicular_running_blocks();

    /// Constant-size standard rectangular tiles in running bond on the 3 m funicular shell.
    static TilingGuide funicular_standard_tiles();

    /// Herringbone brick blocks on the 3 m funicular shell at 45-degree field orientation.
    static TilingGuide funicular_herringbone_blocks();

    /// Polar geodesic-coordinate constant-bed-height running-bond brick blocks around the oculus (Adiels et al. 2017).
    static TilingGuide funicular_geodesic_blocks();

    /// Staggered free-form brick blocks on the 5 m cantilevered three-support tripod shell.
    static TilingGuide tripod_staggered_blocks();

    /// Running-bond constant-size rectangular tiles on the 5 m cantilevered three-support tripod shell.
    static TilingGuide tripod_running_tiles();

    /// Herringbone constant-size tiles on the 5 m cantilevered three-support tripod shell.
    static TilingGuide tripod_herringbone_tiles();

    /// Arch-seeded geodesic-coordinate constant-bed-height running-bond brick blocks on the 5 m tripod shell (Adiels et al. 2017).
    static TilingGuide tripod_geodesic_blocks();
};

}
