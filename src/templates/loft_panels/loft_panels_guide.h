#pragma once
#include "wood_session.h"

using namespace laika_cpp;
using namespace wood_session;

namespace wood_loft_panels {

/// The guide of a panel shell: a top polygon per panel (the original surface) and its bottom polygon (the offset surface),
/// lofted into one closed panel each, every two walls that share a top edge paired. A session that draws both surfaces.
class LoftPanelsGuide : public WoodSession {
public:
    const std::vector<Polyline> top; // Per panel, its outline on the original surface; neighbours share their edges exactly.
    const std::vector<Polyline> bottom; // Per panel, its outline on the offset surface, in the order of top.
    const double merge_precision; // mm under which two corners are one.

    LoftResult loft; // The panels, their walls and the facing wall pairs, paired by the top edge they share.
    std::vector<size_t> strays; // Panels lofted onto another face's offset (theirs is missing): its centre does not lie under the face.

    /// The guide of the polygon pairs top and bottom.
    LoftPanelsGuide(const std::vector<Polyline>& top, const std::vector<Polyline>& bottom, double merge_precision = 0.001);

    /// The guide of a PolygonEngineering dataset, data/templates/loft_panels/<name>.json: its "top" and "bottom" polygons.
    static LoftPanelsGuide from_dataset(const std::string& name);

    /// The guide of a polyhedral surface offset by depth along its face normals: every face's bottom corner where its offset
    /// plane meets the mitre planes of its two edges there, so neighbours share a corner only where three faces meet.
    static LoftPanelsGuide offset(const Mesh& surface, double depth);

private:
    /// The panels of the polygon pairs.
    LoftResult compute_loft() const;

    /// The panels whose offset face lies far from their own, by panel index.
    std::vector<size_t> compute_strays() const;
};

} // namespace wood_loft_panels
