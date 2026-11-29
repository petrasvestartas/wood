#pragma once
#include "src/templates/tiling/tiling_guide.h"

using namespace laika_cpp;
using namespace wood_session;

namespace wood_tiling {

/// A patch of the vault as a grid of points on it, rows and columns, and the same grid flattened to the plane; a point of the
/// plane maps onto the vault through the cell holding it.
class PatchMap {
public:
    std::vector<std::vector<Point>> grid; // [column][row] on the vault.
    std::vector<std::vector<std::array<double, 2>>> flat; // [column][row] in the plane.

    /// The map of grid, flattened keeping its edge and diagonal lengths.
    explicit PatchMap(const std::vector<std::vector<Point>>& grid);

    /// The outline of the flattened patch, counter-clockwise, moved in so it runs inset mm inside the patch's sides on the vault.
    std::vector<std::array<double, 2>> outline(double inset) const;

    /// The point of the vault at a point of the plane, through the flattened cell holding it.
    Point map(const std::array<double, 2>& point) const;

private:
    double cell = 100.0;
    std::array<double, 2> low = {0.0, 0.0};
    std::array<int, 2> cells = {1, 1};
    std::vector<std::vector<std::array<size_t, 2>>> buckets;
};

/// How a tiled vault came out: the standard tiles, those cut along a seam or an edge, those fitted to their cell, the worst fit.
struct TilingMetrics {
    size_t band_tiles = 0;
    size_t field_tiles = 0;
    size_t standard_tiles = 0;
    size_t cut_tiles = 0;
    size_t fitted_tiles = 0;
    double worst_misfit = 0.0; // mm, the farthest a standard tile's corner, brought onto the vault, lands from its cell's corner.
};

/// A vault tiled in patches (Du, Van Mele and Block, IASS 2023: identical tiles, cut only where they must be): its surface
/// without thickness, running-bond courses around the oculus, and herringbone over field patches between the radials out to
/// the open edge, every patch flattened, laid without a gap and mapped back onto the vault.
class TilingVault : public WoodSession {
public:
    const TilingGuide guide; // The network, the surface and the tile.

    /// The tiled vault of guide as the session named name.
    explicit TilingVault(const TilingGuide& guide, const std::string& name = "tiling_vault");

    /// Not copied, as a session is not.
    TilingVault(const TilingVault&) = delete;

    /// Not assigned, as it is not copied.
    TilingVault& operator=(const TilingVault&) = delete;

    /// The tiles' counts and fit.
    const TilingMetrics& metrics() const;

private:
    double up = 1.0; // The sign that turns the surface's face normals up.
    TilingMetrics _metrics;

    /// The closest point of the vault's surface to point and the surface normal there, turned up.
    std::pair<Point, Vector> on_surface(const Point& point) const;

    /// The curves of the oculus band, half a course apart from the oculus edge out: point i of every curve offset from point i of
    /// the one before.
    std::vector<std::vector<Point>> compute_band() const;

    /// Adds the running-bond courses of the band, every course between two of its curves, in the group band.
    void add_band(const std::vector<std::vector<Point>>& band);

    /// The grid of the field patch over count radials from radial first, from the band's outer curve to the open edge.
    std::vector<std::vector<Point>> compute_patch(const std::vector<std::vector<Point>>& band, int first, int count) const;

    /// Adds the herringbone of a patch, in the group patch_<c>.
    void add_patch(const PatchMap& patch, int c);


    /// Adds the tile of a cell of a map: rectangle its tile in the plane (along its first side, counter-clockwise), cut the
    /// part of it left by a seam or an edge, empty when whole. A whole tile is the standard tile where its corners land within
    /// fit_tolerance of the mapped rectangle's and no corner farther than its thickness off the vault, else the mapped rectangle; a cut tile is the mapped cut. A mitre trims the tile
    /// to the side its normal points to, half a joint off it. Whether the tile was added: one the mitre leaves nothing of is not.
    bool add_tile(
        const std::function<Point(const std::array<double, 2>&)>& map,
        const std::array<std::array<double, 2>, 4>& rectangle,
        const std::vector<std::array<double, 2>>& cut,
        const std::string& name,
        const std::shared_ptr<TreeNode>& group,
        const std::optional<Plane>& mitre = std::nullopt
    );
};

} // namespace wood_tiling
