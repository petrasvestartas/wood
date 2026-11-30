#include "tests/template_checks.h"

/// A block of the box from low to high.
static std::shared_ptr<FacePlanarElement> block(const Point& low, const Point& high, const std::string& name) {

    const Polyline bottom = Polyline::rectangle(low, Vector::x_axis(), Vector::y_axis(), high[0] - low[0], high[1] - low[1]);

    return std::make_shared<FacePlanarElement>(bottom, bottom.translated(Vector(0.0, 0.0, high[2] - low[2])), name);
}

/// A block on a block lifts off; one walled in on every side is locked, and said to be.
static void blocks() {

    WoodSession scene("blocks");
    const std::shared_ptr<FacePlanarElement> under = block(Point(0.0, 0.0, 0.0), Point(400.0, 400.0, 100.0), "under");
    const std::shared_ptr<FacePlanarElement> core = block(Point(100.0, 100.0, 100.0), Point(300.0, 300.0, 200.0), "core");
    scene.add(under);
    scene.add(core);
    const ModuleSequence pair(scene, AssemblyModule::module("pair", {AssemblyModule::part(under), AssemblyModule::part(core)}));
    check(pair.locked().empty() && pair.modules()[0].moves[1].piece == "core", "blocks: the core goes in last");
    check(pair.modules()[0].moves[1].insertion.dot(Vector::z_axis()) < -0.999, "blocks: the core goes in straight down");
    check(pair.overlaps().empty() && pair.open_solids().empty(), "blocks: two closed solids that touch");

    // walls around the core and a lid on it, held as one piece
    std::vector<std::shared_ptr<Element>> shell = {under};
    shell.push_back(block(Point(0.0, 0.0, 100.0), Point(100.0, 400.0, 200.0), "left"));
    shell.push_back(block(Point(300.0, 0.0, 100.0), Point(400.0, 400.0, 200.0), "right"));
    shell.push_back(block(Point(100.0, 0.0, 100.0), Point(300.0, 100.0, 200.0), "front"));
    shell.push_back(block(Point(100.0, 300.0, 100.0), Point(300.0, 400.0, 200.0), "back"));
    shell.push_back(block(Point(0.0, 0.0, 200.0), Point(400.0, 400.0, 300.0), "lid"));
    for (size_t i = 1; i < shell.size(); i++)
        scene.add(shell[i]);
    const ModuleSequence closed(scene, AssemblyModule::module("closed", {AssemblyModule::part("shell", shell), AssemblyModule::part(core)}));
    check(closed.locked().size() == 2, "blocks: the core inside the shell is locked");
}

int main() {

    blocks();
    std::cout << "module_sequence: passed" << std::endl;
    return 0;
}
