#pragma once
#include "src/templates/vault/vault.h"

using namespace laika_cpp;
using namespace wood_session;

namespace wood_vault {

// ═══════════════════════════════════════════════════════════════════════════
// Calgary 2025 Trivalent Dual & Variable-Thickness Shell Materialisation
// ═══════════════════════════════════════════════════════════════════════════

/// Quality, thickness, and planarity diagnostics of a Calgary 2025 trivalent dual shell.
struct CalgaryDualMetrics {
    size_t dual_faces = 0; // Number of trivalent dual block polygons.
    size_t support_blocks = 0; // Number of blocks resting on the four pier support borders.
    size_t chamfer_cuts = 0; // Number of interior trivalent corner chamfer cuts applied.
    double min_thickness = 0.0; // Minimum interpolated vertex thickness in mm.
    double max_thickness = 0.0; // Maximum interpolated vertex thickness in mm.
    double side_planarity = 0.0; // Worst shared side-interface non-planarity in mm.
    double top_cap_planarity = 0.0; // Worst extrados cap non-planarity in mm.
};

/// Remeshes guide.shell preserving borders, builds its NURBS-smoothed trivalent dual, and interpolates vertex thicknesses.
Mesh calgary_dual_mesh(
    const CalgaryVaultGuide& guide,
    std::vector<double>* out_vertex_thickness = nullptr,
    std::set<std::pair<size_t, size_t>>* out_support_edges = nullptr
);

/// Builds variable-thickness planar-sided flat-top stereotomic blocks (with optional chamfers/bevels) for guide.
std::vector<std::shared_ptr<Element>> calgary_vault(
    const CalgaryVaultGuide& guide,
    CalgaryDualMetrics* metrics = nullptr,
    Mesh* out_dual_mesh = nullptr
);

/// Calgary 2025 asymmetric four-pier trivalent dual shell session with variable thickness and planarized contacts.
class CalgaryVault : public WoodSession {
public:
    const CalgaryVaultGuide guide; // Shell geometry, variable thickness parameters, and chamfer/bevel settings.

    /// Remeshes the thrust shell, builds the smoothed trivalent dual, extrudes variable-thickness blocks, and computes contacts.
    explicit CalgaryVault(
        const CalgaryVaultGuide& guide = CalgaryVaultGuide::variable_thickness_blocks(),
        const std::string& name = "vault_calgary_dual"
    );

    /// Returns the NURBS-smoothed boundary-inclusive trivalent dual mesh.
    const Mesh& dual_mesh() const;

    /// Returns block count, thickness range, chamfer count, and planarity diagnostics.
    const CalgaryDualMetrics& metrics() const;

private:
    Mesh _dual_mesh; // Boundary-inclusive trivalent dual polygon mesh.
    CalgaryDualMetrics _metrics; // Thickness and planarity diagnostics.
};

}
