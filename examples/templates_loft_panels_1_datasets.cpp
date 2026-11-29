#include "wood_session.h"
#include "src/templates/loft_panels/loft_panels.h"

using namespace laika_cpp;
using namespace wood_session;

/// The loft panel shells of the twelve PolygonEngineering test files, each in its group.
int main() {

    const std::vector<std::string> datasets = {
        "test_00_single_panel", "test_01_icosahedron", "test_02_chamfered_cube", "test_03_random",
        "test_04_split_large_planar", "test_05_hex_freeform_a_inward_offset", "test_06_hex_freeform_a_outward_offset",
        "test_07_hex_freeform_b_inward_offset", "test_08_hex_freeform_b_outward_offset", "test_09_planar_soap_inward_offset",
        "test_10_planar_soap_outward_offset", "test_11_planar_bowties",
    };

    WoodSession scene("templates_loft_panels_1_datasets");
    for (const std::string& dataset : datasets) {
        const wood_loft_panels::LoftPanelsGuide guide = wood_loft_panels::LoftPanelsGuide::from_dataset(dataset);
        const wood_loft_panels::LoftPanels shell(guide, dataset);
        scene.graft(shell, scene.add_group(dataset));
        std::cout << fmt::format("{}: {} panels, {} seams", dataset, guide.loft.panels.size(), guide.loft.adjacency.size()) << std::endl;
    }
    scene.pb_dump(pb_path("live"));

    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
The twelve test files of the PolygonEngineering plugin (github.com/petrasvestartas/PolygonEngineering/tree/main/data), converted by tools/tna/polygon_engineering_datasets.py: every face of the original surface lofted onto its face of the offset surface into a closed panel, and on every seam one row of 10 mm pins every 100 along the top edge both walls share, bored into both panels. Each dataset is a group named after its file.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target templates_loft_panels_1_datasets --parallel 6 && ./build/templates_loft_panels_1_datasets && ../bash/publish-scene.sh --target templates_loft_panels_1_datasets

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
