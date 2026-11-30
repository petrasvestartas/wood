#pragma once
#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace wood_tiling {

/// The inputs of a tiled vault after Du, Van Mele and Block (IASS 2023): the vault form found with compas_tna (tools/tna), its
/// quad mesh of near-square faces of half a tile and a joint, and the faces matched in pairs, one pair per tile, in herringbone
/// (steps 1 and 2, tools/tiling/du_tiling.py), and the one standard tile.
struct TilingGuide {
    Mesh surface; // The vault, without thickness, the tiles are laid on.
    std::vector<Point> quad_points; // Step 1, quadrangulation: the corners of the quad mesh, on the vault.
    std::vector<std::array<size_t, 4>> quad_faces; // The quads, counter-clockwise seen from above the vault.
    std::vector<std::array<size_t, 2>> pairs; // Step 2, matching: two neighbouring quads per tile.

    double tile_length = 280.0; // mm, every tile.
    double tile_width = 140.0; // mm.
    double thickness = 15.0; // mm.
    double joint = 10.0; // mm between two tiles.
    int relaxation = 3000; // Steps the tiles slide and turn on the vault toward a joint to every neighbour.
    double max_turn_degrees = 10.0; // The most a tile turns from its matched pair, so the pattern keeps its lines.
    double min_piece_width = 20.0; // mm, a cut piece narrower than this is left out.

    /// The oculus vault of data/templates: tiling_vault_surface.json scaled to the span of tiling_vault_du.json, with its quads
    /// and pairs.
    static TilingGuide oculus_vault();
};

} // namespace wood_tiling
