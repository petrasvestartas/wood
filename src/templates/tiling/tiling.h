#pragma once
#include "src/templates/tiling/tiling_guide.h"

using namespace laika_cpp;
using namespace wood_session;

namespace wood_tiling {

/// A rigid tile on the vault: the point of the vault under its middle, its axes along its length and width, its normal up from
/// the vault, and its size.
struct Tile {
    Point origin;
    Vector x;
    Vector y;
    Vector normal;
    double length = 0.0;
    double width = 0.0;
};

/// How a tiled vault came out: whole tiles, half tiles on quads left single, tiles cut on the open edge or at a seam, pieces
/// left out, and the joints between neighbours once the tiles are relaxed.
struct TilingMetrics {
    size_t tiles = 0;
    size_t half_tiles = 0;
    size_t edge_cuts = 0;
    size_t seam_cuts = 0;
    size_t left_out = 0;
    double median_joint = 0.0; // mm, between two neighbouring tiles.
    double joint_95 = 0.0; // mm, the joint 95 % of joints are narrower than.
    size_t wide_joints = 0; // Joints wider than twice the joint.
    double deepest_overlap = 0.0; // mm, the most two relaxed tiles overlap before the seam cut, positive.
};

/// A vault tiled after Du, Van Mele and Block (IASS 2023): its quads (step 1) matched in pairs (step 2), a rigid standard tile on
/// every pair and a half tile on every quad left single (step 3), the tiles slid and turned a little on the vault toward even
/// joints, and cut only on the open edge and where two still overlap.
class TilingVault : public WoodSession {
public:
    const TilingGuide guide; // The vault, its quads and pairs, and the tile.

    /// The tiled vault of guide as the session named name.
    explicit TilingVault(const TilingGuide& guide, const std::string& name = "tiling_vault");

    /// Not copied, as a session is not.
    TilingVault(const TilingVault&) = delete;

    /// Not assigned, as it is not copied.
    TilingVault& operator=(const TilingVault&) = delete;

    /// The tiles' counts and joints.
    const TilingMetrics& metrics() const;

private:
    const double up; // The sign that turns the surface's face normals up.
    TilingMetrics _metrics;

    /// The sign that turns the face normals of surface up, on the whole.
    static double compute_up(const Mesh& surface);

    /// The closest point of the vault to point and the vault's normal there, up.
    std::pair<Point, Vector> on_surface(const Point& point) const;

    /// The centre of quad q.
    Point quad_centre(size_t q) const;

    /// Adds the quad mesh, in the group quadrangulation.
    void add_quadrangulation();

    /// Adds a line between the centres of the two quads of every pair, in the group matching.
    void add_matching();

    /// Step 3: a tile on every pair, then a half tile on every quad left single, in that order.
    std::vector<Tile> compute_tiles() const;

    /// Adds every tile where step 3 places it, before it is relaxed, as its outline, in the group placed.
    void add_placed(const std::vector<Tile>& placed);

    /// The tile of every quad, by compute_tiles' order.
    std::vector<size_t> compute_quad_tiles() const;

    /// Every two tiles on quads side by side, lower index first.
    std::vector<std::array<size_t, 2>> compute_neighbours(const std::vector<size_t>& quad_tiles) const;

    /// The tiles slid on the vault and turned at most max_turn_degrees from where they were placed, step by step, each toward a
    /// joint to every neighbour, an overlap pushed apart and a gap pulled shut alike.
    std::vector<Tile> compute_relaxed(const std::vector<Tile>& placed, const std::vector<std::array<size_t, 2>>& neighbours) const;

    /// Every tile's outline in its own plane, x along its length: the rectangle, cut on the vault's open edge, then a joint off
    /// a lower neighbour it overlaps; empty where nothing min_piece_width wide is left.
    std::vector<std::vector<std::array<double, 2>>> compute_outlines(const std::vector<Tile>& relaxed, const std::vector<std::array<size_t, 2>>& neighbours);

    /// Adds every tile with an outline, flat, its thickness up from the vault, in the group tiles.
    void add_tiles(const std::vector<Tile>& relaxed, const std::vector<std::vector<std::array<double, 2>>>& outlines);
};

} // namespace wood_tiling
