#include "wood_session.h"
#include "src/templates/loft_panels/loft_panels.h"

using namespace laika_cpp;
using namespace wood_session;

/// The panel shell of an icosahedron offset 80 inwards: every corner where five panels meet splits on the offset surface.
int main() {

    const double phi = 0.5 * (1.0 + std::sqrt(5.0));
    const double scale = 500.0;
    std::vector<Point> corners;
    for (const std::array<double, 3>& corner : std::vector<std::array<double, 3>>{
             {-1.0, phi, 0.0}, {1.0, phi, 0.0}, {-1.0, -phi, 0.0}, {1.0, -phi, 0.0},
             {0.0, -1.0, phi}, {0.0, 1.0, phi}, {0.0, -1.0, -phi}, {0.0, 1.0, -phi},
             {phi, 0.0, -1.0}, {phi, 0.0, 1.0}, {-phi, 0.0, -1.0}, {-phi, 0.0, 1.0},
         })
        corners.push_back(Point(corner[0] * scale, corner[1] * scale, corner[2] * scale));
    // every corner pushed out or in by up to 12 %, so no two faces lean alike
    for (size_t i = 0; i < corners.size(); i++) {
        const double push = 1.0 + 0.12 * std::sin(2.3 * static_cast<double>(i) + 1.0);
        corners[i] = Point(corners[i][0] * push, corners[i][1] * push, corners[i][2] * push);
    }
    const std::vector<std::vector<size_t>> faces = {
        {0, 11, 5}, {0, 5, 1}, {0, 1, 7}, {0, 7, 10}, {0, 10, 11}, {1, 5, 9}, {5, 11, 4}, {11, 10, 2}, {10, 7, 6}, {7, 1, 8},
        {3, 9, 4}, {3, 4, 2}, {3, 2, 6}, {3, 6, 8}, {3, 8, 9}, {4, 9, 5}, {2, 4, 11}, {6, 2, 10}, {8, 6, 7}, {9, 8, 1},
    };

    const wood_loft_panels::LoftPanelsGuide guide = wood_loft_panels::LoftPanelsGuide::offset(Mesh::from_vertices_and_faces(corners, faces), 80.0);
    wood_loft_panels::LoftPanels shell(guide);
    std::cout << shell << std::endl;
    shell.pb_dump(pb_path("live"));

    return 0;
}

/*
|||||||| DESCRIPTION ||||||||
Step 1 of the loft panels: an icosahedron of edge 1000 offset 80 inwards, twenty closed panels from the original and the offset faces, and on each of the thirty seams one row of 10 mm pins every 100 along its top edge, halfway down the shallower wall. Five panels meet at every corner, so the offset corners split and two neighbouring walls end at different places on the offset surface; the pins are laid out once from the top edge both walls share and bored into both panels, so their holes line up.

|||||||| DIRECTORY ||||||||
cd wood_research/wood

|||||||| CMAKE CONFIGURE ||||||||
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

|||||||| CMAKE BUILD && RUN && CLOUDFLARE ||||||||
cmake --build build --target templates_loft_panels_1_icosahedron --parallel 6 && ./build/templates_loft_panels_1_icosahedron && ../bash/publish-scene.sh --target templates_loft_panels_1_icosahedron

|||||||| VIEW ||||||||
https://petrasvestartas.github.io/laika/
*/
