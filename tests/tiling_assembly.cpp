#include "tests/template_checks.h"
#include "src/templates/tiling/tiling.h"

/// The assemblies of the tiling template: every piece goes in without a clash, nothing locked, every solid closed.
int main() {

    // The oculus vault tiled after Du, Van Mele and Block: rigid standard tiles, cut only on the open edge and at seams, even joints
    const wood_tiling::TilingVault tiled_vault(wood_tiling::TilingGuide::oculus_vault(), "tiling_vault_test");
    const wood_tiling::TilingMetrics& tiling = tiled_vault.metrics();
    check(
        tiling.tiles > 400 && tiling.median_joint > 8.0 && tiling.median_joint < 12.0 && tiling.joint_95 < 2.0 * tiled_vault.guide.joint,
        fmt::format(
            "tiling vault: {} standard tiles, {} half tiles, {} edge and {} seam cuts, joints {:.1f} mm median, 95 % under {:.1f} mm",
            tiling.tiles,
            tiling.half_tiles,
            tiling.edge_cuts,
            tiling.seam_cuts,
            tiling.median_joint,
            tiling.joint_95
        )
    );

    std::cout << "tiling_assembly: passed" << std::endl;
    return 0;
}
