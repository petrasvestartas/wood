#include "wood_session.h"
#include "src/templates/tiling/tiling.h"

using namespace laika_cpp;
using namespace wood_session;

/// Prototype: the form-found vault as a surface and its herringbone tiles as faces on it.
int main(int argc, char** argv) {

    wood_tiling::TilingGuide guide = wood_tiling::TilingGuide::funicular_herringbone_blocks();
    guide.shell = wood_tiling::TilingGuide::tna_vault_surface();
    guide.pattern = argc > 6 ? std::stoi(argv[6]) : wood_tiling::TilingGuide::HERRINGBONE;
    guide.tile_width = argc > 1 ? std::stod(argv[1]) : 70.0;
    guide.align_boundary = argc > 2 ? std::string(argv[2]) == "1" : true;
    guide.orientation_degrees = argc > 3 ? std::stod(argv[3]) : 45.0;

    guide.materialisation = wood_tiling::TilingGuide::SURFACE_TILES;
    guide.mortar_gap = 4.0;
    guide.fit_tolerance = argc > 7 ? std::stod(argv[7]) : 4.0;
    guide.shapeup_iterations = argc > 8 ? std::stoi(argv[8]) : guide.shapeup_iterations;
    guide.mortar_gap = argc > 9 ? std::stod(argv[9]) : guide.mortar_gap;
    guide.thickness = argc > 4 ? std::stod(argv[4]) : 15.0;
    guide.include_shell = false;
    guide.shapeup_closeness = argc > 5 ? std::stod(argv[5]) : guide.shapeup_closeness;

    wood_tiling::TilePatternMetrics metrics;
    Mesh quads;
    Mesh bricks;
    const auto t0 = std::chrono::steady_clock::now();
    const std::vector<std::shared_ptr<Element>> tiles = wood_tiling::tile_shell(guide, &metrics, &quads, &bricks);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();

    WoodSession scene("tiling_surface_tiles");
    const std::shared_ptr<TreeNode> tile_group = scene.add_group("tiles");
    const std::shared_ptr<TreeNode> shell_group = scene.add_group("shell");
    for (const std::shared_ptr<Element>& tile : tiles)
        scene.add(tile, tile->name == "shell_surface" ? shell_group : tile_group);
    scene.add_mesh(std::make_shared<Mesh>(bricks), scene.add_group("bricks"));
    std::cout << fmt::format("{:.1f} s standard {} cut {} misfit {:.1f}/{:.1f} tiles {} drift {:.1f}/{:.1f} quads {} bricks {} half {} unmatched_interior {} singular {} herringbone {} running {} parallel {} edge_err {:.3f} angle_err {:.1f}",
        seconds, metrics.standard_tiles, metrics.cut_tiles, metrics.mean_tile_misfit, metrics.max_tile_misfit, tiles.size(), metrics.mean_surface_drift, metrics.max_surface_drift, metrics.quad_faces, metrics.full_bricks, metrics.half_tiles, metrics.unmatched_interior, metrics.singularities,
        metrics.herringbone_pairs, metrics.running_pairs, metrics.parallel_pairs, metrics.mean_edge_error, metrics.mean_angle_error_deg) << std::endl;
    scene.pb_dump(pb_path("live"));
    return 0;
}
