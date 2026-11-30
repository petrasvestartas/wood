#pragma once
#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace wood_loft_panels {

/// Two walls of two panels that face each other: their top edges on one line, overlapping, and the seam where they overlap.
class PanelSeam {
public:
    LoftAdjPair walls; // The two panels and their facing walls, by index, the lower panel first.
    Line edge; // The overlap of the two top edges, on the first panel's: where both walls are.
};

/// The guide of a panel shell: a top polygon per panel (the original surface) and its bottom polygon (the offset surface),
/// lofted into one closed panel each, every two walls whose top edges meet on one line paired. A session that draws both surfaces.
class LoftPanelsGuide : public WoodSession {
public:
    const std::vector<Polyline> top; // Per panel, its outline on the original surface; neighbours share their edges, or lie on one line where a corner splits.
    const std::vector<Polyline> bottom; // The outlines of the offset surface, in any order, some perhaps missing.
    const double merge_precision; // mm under which two corners are one.
    static constexpr double PARALLEL_FACES = 0.999; // Cosine above which a bottom polygon's plane is parallel to its top's.
    static constexpr double PARALLEL_EDGES = 0.9999; // Cosine above which a bottom edge is parallel to a top edge.
    static constexpr double SEAM_TOLERANCE = 0.5; // mm from one top edge's line within which a neighbour's top edge lies on it.

    std::vector<Polyline> offsets; // Per top polygon its own bottom polygon, made from its neighbours where the file has none.
    std::vector<size_t> completed; // The top polygons whose bottom polygon was missing and is made, by index.
    LoftResult loft; // The panels and their walls.
    std::vector<PanelSeam> seams; // Every two walls whose top edges lie on one line and overlap: shared edges, and edges split at a corner.

    /// The guide of the polygon pairs top and bottom.
    LoftPanelsGuide(const std::vector<Polyline>& top, const std::vector<Polyline>& bottom, double merge_precision = 0.001);

    /// The guide of a PolygonEngineering dataset, data/templates/loft_panels/<name>.json: its "top" and "bottom" polygons.
    static LoftPanelsGuide from_dataset(const std::string& name);

    /// The guide of a polyhedral surface offset by depth along its face normals: every face's bottom corner where its offset
    /// plane meets the mitre planes of its two edges there, so neighbours share a corner only where three faces meet.
    static LoftPanelsGuide offset(const Mesh& surface, double depth);

private:
    /// Per top polygon its bottom polygon: parallel to it, an edge parallel to each of its edges, its other edges short split
    /// corners, the nearest such; empty where none is.
    std::vector<std::vector<Point>> compute_matched() const;

    /// The bottom polygon of a top polygon that has none: its neighbours' mean depth along its normal, each corner where that
    /// offset plane meets the mitre planes of its two edges, as LoftPanelsGuide::offset makes every corner.
    std::vector<Point> compute_missing(const std::vector<std::vector<Point>>& matched, size_t face) const;

    /// The panels of the top polygons and their bottom polygons, in order.
    LoftResult compute_loft() const;

    /// Every two quad walls of two panels whose top edges are parallel, within SEAM_TOLERANCE of one line and overlap by half
    /// the shorter: a shared top edge, or one the original surface splits at a corner.
    std::vector<PanelSeam> compute_seams() const;
};

} // namespace wood_loft_panels
