#pragma once
#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace wood_tiling {

/// The inputs of a tiled vault: the thrust network found with compas_tna (tools/tna), a quad pattern of rings around the oculus and
/// radials out to the open edge, the surface subdivided from it, and the one standard tile every course and patch is laid with.
struct TilingGuide {
    std::vector<Point> network; // The thrust network's nodes, ring by ring from the oculus (ring 0) out to the edge: node j * radials + i.
    int radials = 48; // Nodes around a ring.
    int rings = 10; // Rings of quads between the oculus and the edge.
    int per_side = 12; // Radials between two corner supports; the corners are radials 0, per_side, 2 per_side, 3 per_side of the last ring.
    int drop_down = 12; // The radial of the oculus node standing on the ground.
    Mesh surface; // The vault's surface, the network subdivided, the tiles are laid on.

    double tile_length = 280.0; // mm, every standard tile.
    double tile_width = 140.0; // mm.
    double thickness = 15.0; // mm.
    double joint = 10.0; // mm between two tiles.
    int band_courses = 3; // Running-bond courses around the oculus.
    int patches_per_side = 2; // Herringbone patches between two corner radials, side by side: smaller ones flatten with less stretch, larger ones keep more tiles whole.
    double herringbone_degrees = 45.0; // The herringbone of the field patches turned from their inner edge.
    double min_cut_width = 10.0; // mm, a piece cut off narrower than this, a joint, is left out; the herringbone is shifted to keep pieces under twice it few.
    double fit_tolerance = 5.0; // mm a standard tile's corner may land from its cell's corner, half a joint so no two tiles touch; beyond, the tile is cut to its cell.
    int sampling = 8; // Points per network edge along the oculus, the band's curves and the patches' rows.

    /// The oculus vault of data/templates, tiling_vault_thrust_network.json and tiling_vault_surface.json, scaled to span mm square.
    static TilingGuide oculus_vault(double span = 6000.0);
};

} // namespace wood_tiling
