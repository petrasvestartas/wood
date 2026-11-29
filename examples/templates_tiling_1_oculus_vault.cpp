#include "wood_session.h"
#include "src/templates/tiling/tiling.h"

using namespace laika_cpp;
using namespace wood_session;

/// The oculus vault form-found with compas_tna, tiled in patches with identical 280 x 140 x 15 tiles.
int main(int argc, char** argv) {

    wood_tiling::TilingGuide guide = wood_tiling::TilingGuide::oculus_vault();
    if (argc > 1)
        guide.patches_per_side = std::stoi(argv[1]);
    wood_tiling::TilingVault vault(guide);
    const wood_tiling::TilingMetrics& metrics = vault.metrics();
    std::cout << fmt::format(
                     "band {} tiles, field {} tiles: {} standard, {} cut, {} fitted, worst standard misfit {:.1f} mm",
                     metrics.band_tiles,
                     metrics.field_tiles,
                     metrics.standard_tiles,
                     metrics.cut_tiles,
                     metrics.fitted_tiles,
                     metrics.worst_misfit
                 )
              << std::endl;
    vault.pb_dump(pb_path("live"));

    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
The oculus vault form-found with compas_tna (tools/tna/vault_tna.py: four corner supports and the oculus coming down to the ground), scaled to 6 m square, its surface shown without thickness and tiled in patches with one standard tile, 280 x 140 x 15 with 10 mm joints: three running-bond courses around the oculus, every course between two offsets of the oculus edge and mitred where the oculus comes down, and two herringbone field patches per side between the corner radials out to the open edges, each flattened, laid in an exact herringbone, cut half a joint off its seams and mapped back onto the vault. A whole tile is the rigid standard tile where its corners land within 5 mm of its mapped cell, else it is cut to the cell; a tile that would bend off its plane by more than its thickness is cut in two. An argument sets the patches per side.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target templates_tiling_1_oculus_vault --parallel 6 && ./build/templates_tiling_1_oculus_vault && ../bash/publish-scene.sh --target templates_tiling_1_oculus_vault

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
