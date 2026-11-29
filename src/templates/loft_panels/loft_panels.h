#pragma once
#include "wood_session.h"
#include "src/templates/loft_panels/loft_panels_guide.h"

using namespace laika_cpp;
using namespace wood_session;

namespace wood_loft_panels {

/// Two panels whose walls share a top edge: the panels and the edge.
class Seam {
public:
    std::shared_ptr<NodeBlockElement> a; // The first panel, the lower index.
    std::shared_ptr<NodeBlockElement> b; // The second panel.
    Line edge; // Their shared top edge, from the original surface: the same for both, whatever their offsets do.
};

/// The panel shell of a guide: a closed panel per polygon pair, a contact on every seam where the two walls touch, and pins
/// along every seam, made once from its top edge and bored into both panels.
class LoftPanels : public WoodSession {
public:
    static constexpr double PIN_SPACING = 100.0; // mm between two pins along a seam, its count from the top edge's length.
    static constexpr double PIN_RADIUS = 5.0; // mm, every seam pin.
    static constexpr double PIN_LENGTH = 60.0; // mm, every seam pin, centred on the seam.

    const LoftPanelsGuide guide; // The geometry the shell is built from; every element is in the session.

    /// The shell of the guide as the session named name.
    explicit LoftPanels(const LoftPanelsGuide& guide, const std::string& name = "loft_panels");

    /// Not copied, as a session is not.
    LoftPanels(const LoftPanels&) = delete;

    /// Not assigned, as it is not copied.
    LoftPanels& operator=(const LoftPanels&) = delete;

private:
    /// Adds every panel, panel_<i>, in the group panels.
    void add_panels();

    /// Per facing wall pair of the guide: the two panels and their top edge; a contact on it where the walls touch, seam_<k>.
    std::vector<Seam> add_contacts();

    /// Adds the pins of every seam, seam_pins_<k>, in the group connectors, on both of its panels.
    void add_connectors(const std::vector<Seam>& seams);
};

} // namespace wood_loft_panels
