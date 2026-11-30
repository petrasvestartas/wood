#include "wood_session.h"
#include "src/templates/tiling/tiling.h"

using namespace laika_cpp;
using namespace wood_session;

/// The oculus vault form-found with compas_tna, tiled after Du, Van Mele and Block (IASS 2023) with one rigid 280 x 140 x 15 tile.
int main() {

    wood_tiling::TilingVault vault(wood_tiling::TilingGuide::oculus_vault());
    const wood_tiling::TilingMetrics& metrics = vault.metrics();
    std::cout << fmt::format(
                     "{} tiles, {} half tiles, {} cut on the open edge, {} cut at a seam, {} pieces left out; joints {:.1f} mm median, 95 % under {:.1f} mm, {} wider than 20 mm, deepest overlap cut {:.1f} mm",
                     metrics.tiles,
                     metrics.half_tiles,
                     metrics.edge_cuts,
                     metrics.seam_cuts,
                     metrics.left_out,
                     metrics.median_joint,
                     metrics.joint_95,
                     metrics.wide_joints,
                     metrics.deepest_overlap
                 )
              << std::endl;
    vault.pb_dump(pb_path("live"));

    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
The oculus vault form-found with compas_tna (tools/tna/vault_tna.py: four corner supports and the oculus coming down to the ground), 6 m square, its surface without thickness, tiled after Du, Van Mele and Block (IASS 2023) with one standard tile, 280 x 140 x 15 with 10 mm joints. Step 1 and 2 come from tools/tiling/du_tiling.py: the vault remeshed field-aligned into near-square quads of half a tile and a joint, squared up on the vault, and the quads matched in pairs by a binary integer program that rewards the herringbone. Step 3 here: a rigid tile on every pair at the middle of its two quads' centres, along them, on the plane fitting their corners, a half tile on every quad left single; every tile slid on the vault and turned at most 10 degrees toward a 10 mm joint to every neighbour; then cut only on the open edge and a joint off a neighbour it still overlaps.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target templates_tiling_1_oculus_vault --parallel 6 && ./build/templates_tiling_1_oculus_vault && ../bash/publish-scene.sh --target templates_tiling_1_oculus_vault

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
