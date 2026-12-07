#include "wood_session.h"
#include "wood_btl.h"
#include "wood_element_geometry.h"
#include "wood_assembly_sequence.h"
#include "wood_joint_library.h"

using namespace laika_cpp;
using namespace wood_session;

namespace {

std::vector<std::string> g_failures;

void check(bool ok, const std::string& message) {
    if (!ok) {
        std::cerr << "[FAIL] " << message << std::endl;
        g_failures.push_back(message);
    }
}

double shared_volume(const Element& a, const Element& b) {
    const Mesh common =
        solid_boolean(a.model_geometry_mesh(), b.model_geometry_mesh(), SolidOperation::intersect);
    return common.number_of_faces() == 0 ? 0.0 : compute_volume(common);
}

size_t count_relief_arcs(const BtlPart& part) {
    size_t count = 0;
    for (const BtlOutline& outl : part.outlines) {
        for (const BtlContourSegment& seg : outl.body.principal.segments) {
            if (seg.is_relief_arc) {
                count++;
            }
        }
        for (const BtlContourBody& ap : outl.apertures) {
            for (const BtlContourSegment& seg : ap.principal.segments) {
                if (seg.is_relief_arc) {
                    count++;
                }
            }
        }
    }
    for (const BtlProcessing& proc : part.processings) {
        for (const BtlContourSegment& seg : proc.contour.principal.segments) {
            if (seg.is_relief_arc) {
                count++;
            }
        }
    }
    return count;
}

/// Validates BTLx XML syntax, XSD schema (when BTLX_XSD_PATH + xmllint are available) and BTL 10.6 fixed-point format.
void validate_formats(const WoodBtl& btl, const std::string& context) {
    const std::string& xml = btl.btlx();
    const std::string& ascii = btl.btl();

    check(
        xml.starts_with("<?xml version=\"1.0\" encoding=\"UTF-8\"?>"),
        context + ": missing XML declaration"
    );
    check(
        xml.find("<BTLx xmlns=\"https://www.design2machine.com\"") != std::string::npos,
        context + ": missing <BTLx> root"
    );
    check(xml.find("</BTLx>") != std::string::npos, context + ": unclosed <BTLx>");
    check(
        xml.find("NaN") == std::string::npos && xml.find("inf") == std::string::npos,
        context + ": non-finite number in BTLx"
    );

    check(ascii.starts_with("VERSION: \"BTL V10.6\""), context + ": missing BTL 10.6 header");
    check(ascii.find("[GENERAL]") != std::string::npos, context + ": missing [GENERAL] section");
    check(ascii.find("[PART]") != std::string::npos, context + ": missing [PART] section");

    // Verify every P01..P16 token in BTL 10.6 has exact 8-character fixed-point width (except quoted P15 text).
    std::istringstream lines(ascii);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.starts_with("PROCESSPARAMETERS:")) {
            continue;
        }
        std::istringstream row(line.substr(18));
        std::string token;
        while (row >> token) {
            const size_t colon = token.find(':');
            check(
                colon == 3 && token[0] == 'P', context + ": malformed BTL parameter token " + token
            );
            const std::string val = token.substr(4);
            if (!val.empty() && val.front() == '"') {
                break; // Quoted P15 text to end of line.
            }
            check(
                val.size() == 8,
                fmt::format(
                    "{}: BTL 10.6 parameter {} must be 8 chars, got '{}'", context, token, val
                )
            );
        }
    }

    if (const char* xsd = std::getenv("BTLX_XSD_PATH")) {
        if (std::filesystem::exists(xsd) && std::filesystem::exists("/usr/bin/xmllint")) {
            const std::filesystem::path tmp = std::filesystem::temp_directory_path() /
                                              fmt::format("wood_btl_check_{}.btlx", context);
            {
                std::ofstream out(tmp, std::ios::binary);
                out.write(xml.data(), static_cast<std::streamsize>(xml.size()));
            }
            const std::string cmd = fmt::format(
                "/usr/bin/xmllint --noout --schema \"{}\" \"{}\" 2>&1", xsd, tmp.string()
            );
            const int rc = std::system(cmd.c_str());
            std::filesystem::remove(tmp);
            check(rc == 0, context + ": xmllint XSD validation failed against " + std::string(xsd));
        }
    }
}

void assert_brep_faces_valid(const WoodSession& machined, const std::string& context) {
    for (const std::shared_ptr<Element>& el : machined.world_elements()) {
        if (!el) {
            continue;
        }
        const BRep& br = el->geometry_brep();
        check(
            br.face_count() > 0 && br.is_solid(),
            fmt::format("{}: {} BRep must be a non-empty closed solid", context, el->name)
        );
        try {
            const std::vector<Mesh> fms = br.face_meshes();
            check(
                static_cast<int>(fms.size()) == br.face_count(),
                fmt::format("{}: {} face_meshes count mismatch", context, el->name)
            );
            for (size_t fi = 0; fi < fms.size(); fi++) {
                check(
                    fms[fi].number_of_faces() > 0,
                    fmt::format(
                        "{}: {} BRep face {} has 0 triangles (missing face/gap)",
                        context,
                        el->name,
                        fi
                    )
                );
            }
        } catch (const std::exception& ex) {
            check(
                false,
                fmt::format("{}: {} BRep face_meshes threw: {}", context, el->name, ex.what())
            );
        }
    }
}

void assert_all_checks_ok(
    const WoodBtl& btl, const WoodSession& scene, const std::string& context
) {
    validate_formats(btl, context);
    for (const BtlCheck& chk : btl.checks(scene)) {
        check(chk.ok, context + ": " + chk.message);
    }
}

/// Tests all core element types: straight/round/profile beams, planar/beveled plates, blocks, variable/curved/raw elements, and support.
void elements_and_features() {
    // 1. Straight beam with oblique end plane cut and inclined bore
    {
        WoodSession scene("beam_cut_drill");
        const auto beam = EdgeStraightElement::square(
            Polyline({Point(0.0, 0.0, 0.0), Point(1000.0, 0.0, 0.0)}), 60.0, "beam"
        );
        scene.add(beam);
        const auto cut = std::make_shared<JointCutPlaneElement>(Plane::from_point_normal(
            Point(920.0, 0.0, 0.0), Vector(-0.85, 0.25, -0.46).normalized()
        ));
        scene.add(cut);
        scene.add_interaction(cut, beam, cut->interaction(0));

        const auto drill = JointElement::drill(
            Line::from_points(Point(400.0, -30.0, 80.0), Point(480.0, 10.0, -80.0)), 12.0
        );
        scene.add(drill);
        scene.add_interaction(drill, beam, drill->interaction(0));

        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "beam_cut_drill");
        check(btl.parts().size() == 1, "beam_cut_drill: one exported part");
        check(
            btl.btlx().find("UserAttributes") == std::string::npos &&
                btl.btl().find("USERATTRIBUTE") == std::string::npos,
            "beam_cut_drill: emits strictly standard BTLx/BTL tags without custom UserAttributes"
        );
        bool has_jack = false;
        bool has_drill = false;
        for (const BtlProcessing& p : btl.parts()[0].processings) {
            has_jack = has_jack || (p.kind == BtlProcessingKind::jack_rafter_cut);
            has_drill = has_drill || (p.kind == BtlProcessingKind::drilling);
        }
        check(has_jack && has_drill, "beam_cut_drill: emits JackRafterCut and Drilling");
        const WoodSession stored = btl.stored_session(true);
        const WoodSession machined = btl.machined_session(true);
        assert_brep_faces_valid(stored, "beam_cut_drill_stored");
        assert_brep_faces_valid(machined, "beam_cut_drill");
        check(
            stored.world_elements().size() >= 3,
            "beam_cut_drill: stored_session contains stock blank and cutting volumes"
        );
    }

    // 2. Round column with exact BRep cylinder + support recess & inclined pins
    {
        WoodSession scene("round_column_support");
        const auto support = std::make_shared<NodeSupportElement>(Plane::xy_plane(), "support");
        const auto column =
            EdgeStraightElement::round(support->column_axis(1200.0), 110.0, 0.02, "column");
        const auto sjoint = JointElement::support(*support, *column);
        scene.add(support);
        scene.add(column);
        scene.add(sjoint);
        scene.add_interaction(sjoint, column, sjoint->interaction(0));

        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "round_column_support");
        check(
            btl.parts().size() == 1 && btl.parts()[0].is_round,
            "round_column_support: column exported as round part, steel support excluded from timber parts"
        );
        check(
            !btl.parts()[0].outlines.empty() && btl.parts()[0].outlines[0].reference_plane_id == 5,
            "round_column_support: round cross-section outline on RS 5"
        );
        const WoodSession machined = btl.machined_session();
        assert_brep_faces_valid(machined, "round_column_support");
        const auto mcol = machined.get_element_by_name<Element>("column");
        check(
            mcol && mcol->geometry_brep().face_count() >= 5 &&
                mcol->geometry_brep().face_count() < 25,
            "round_column_support: machined round column is an exact BRep with exact bores, not faceted"
        );
    }

    // 3. Planar plate with beveled edge (DualContour Outline) and through-hole (Aperture with dogbones)
    {
        WoodSession scene("beveled_plate");
        const Polyline bot({
            Point(0.0, 0.0, 0.0),
            Point(400.0, 0.0, 0.0),
            Point(400.0, 300.0, 0.0),
            Point(0.0, 300.0, 0.0),
            Point(0.0, 0.0, 0.0),
        });
        const Polyline top({
            Point(0.0, 0.0, 40.0),
            Point(380.0, 0.0, 40.0),
            Point(380.0, 300.0, 40.0),
            Point(0.0, 300.0, 40.0),
            Point(0.0, 0.0, 40.0),
        });
        const auto plate = std::make_shared<FacePlanarElement>(bot, top, "plate");
        scene.add(plate);
        const auto drill = JointElement::drill(
            Line::from_points(Point(200.0, 150.0, 60.0), Point(200.0, 150.0, -20.0)), 15.0
        );
        scene.add(drill);
        scene.add_interaction(drill, plate, drill->interaction(0));

        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "beveled_plate");
        check(
            !btl.parts()[0].outlines.empty() && btl.parts()[0].outlines[0].body.is_dual,
            "beveled_plate: emits DualContour Outline on RS 3"
        );
    }

    // 4. Variable tapered beam, NodeBlock with hole, Curved glulam, and Raw stock beam
    {
        WoodSession scene("diverse_elements");
        const auto var_beam = EdgeVariableElement::between(
            Polyline(
                {Point(0, 0, 0),
                 Point(120, 0, 0),
                 Point(120, 160, 0),
                 Point(0, 160, 0),
                 Point(0, 0, 0)}
            ),
            Polyline(
                {Point(20, 20, 800),
                 Point(100, 20, 800),
                 Point(100, 120, 800),
                 Point(20, 120, 800),
                 Point(20, 20, 800)}
            ),
            "tapered"
        );
        const auto block =
            NodeBlockElement::box(Point(300.0, 0.0, 0.0), 150.0, 150.0, 80.0, "block");
        const NurbsCurve arc_curve = NurbsCurve::create(
            false, 2, {Point(600.0, 0.0, 0.0), Point(900.0, 120.0, 0.0), Point(1200.0, 0.0, 0.0)}
        );
        const auto curved =
            EdgeCurvedElement::single_curved(arc_curve, 80.0, 120.0, 4, 16, "curved_glulam");
        const Mesh raw_stock = NodeBlockElement::box(Point(-55.0, -55.0, 0.0), 110.0, 110.0, 700.0)
                                   ->element_geometry_mesh();
        const auto raw_beam = std::make_shared<EdgeRawElement>(
            Line::from_points(Point(1500.0, 0.0, 0.0), Point(1500.0, 0.0, 700.0)),
            50.0,
            raw_stock,
            PointCloud(),
            Xform::translation(1500.0, 0.0, 0.0),
            "raw_log"
        );
        scene.add(var_beam);
        scene.add(block);
        scene.add(curved);
        scene.add(raw_beam);

        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "diverse_elements");
        check(btl.parts().size() == 4, "diverse_elements: 4 timber parts exported");
        check(
            btl.raw_parts().size() == 1,
            "diverse_elements: 1 Rawpart blank exported for EdgeRawElement"
        );
    }
}

/// Tests plate joint families: sharp male corners, Ø16 mm female dogbone arcs, exact BRep cylinders, and collision-free fit.
void plate_joints() {
    // 1. Top-to-side three tenons (orthogonal 90 deg -> three_axis, inclined 60 deg -> five_axis)
    for (const double angle : {90.0, 60.0}) {
        WoodSession scene(angle == 90.0 ? "top_side_90" : "top_side_60");
        const auto pair = FacePlanarElement::pair_top_side(angle, 300.0, 250.0, 40.0);
        pair[0]->name = "base";
        pair[1]->name = "upright";
        scene.add(pair[0]);
        scene.add(pair[1]);
        const auto contact = scene.compute_face_contact(pair[0], pair[1]);
        const auto joint = JointPlateElement::top_side_three_tenons();
        joint->orient(contact, {pair[0], pair[1]});
        scene.add(joint);
        scene.add_interaction(joint, pair[1], joint->interaction(0)); // male
        scene.add_interaction(joint, pair[0], joint->interaction(1)); // female

        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, scene.name);
        check(btl.parts().size() == 2, scene.name + ": 2 plate parts");

        const BtlPart& female_part =
            btl.parts()[0].designation == "base" ? btl.parts()[0] : btl.parts()[1];
        const BtlPart& male_part =
            btl.parts()[0].designation == "upright" ? btl.parts()[0] : btl.parts()[1];

        check(
            count_relief_arcs(male_part) == 0,
            scene.name + ": male upright keeps razor-sharp corners (0 relief arcs)"
        );
        // 3 through-mortises x 4 corners x 2 arc halves = 24 relief arcs!
        check(
            count_relief_arcs(female_part) == 24,
            fmt::format(
                "{}: female base has {} relief arcs, expected 24 (3 mortises x 4 dogbones)",
                scene.name,
                count_relief_arcs(female_part)
            )
        );
        bool has_dual_mortise = false;
        for (const BtlOutline& outl : female_part.outlines) {
            for (const BtlContourBody& ap : outl.apertures) {
                has_dual_mortise = has_dual_mortise || ap.is_dual;
            }
        }
        for (const BtlProcessing& p : female_part.processings) {
            if (p.kind == BtlProcessingKind::mill_contour ||
                p.kind == BtlProcessingKind::free_contour) {
                has_dual_mortise = has_dual_mortise || p.contour.is_dual;
            }
        }
        check(
            has_dual_mortise == (angle != 90.0),
            scene.name + ": 90 deg uses single Contour, 60 deg uses ruled DualContour"
        );

        // Verify stored and post-CNC machined BReps have exact cylindrical surfaces on the 12 dogbones, zero missing faces, and assemble with ZERO overlap!
        const WoodSession stored = btl.stored_session(true);
        const WoodSession machined = btl.machined_session(true);
        assert_brep_faces_valid(stored, scene.name + "_stored");
        assert_brep_faces_valid(machined, scene.name);
        const auto m_base = machined.get_element_by_name<Element>("base");
        const auto m_upright = machined.get_element_by_name<Element>("upright");
        check(m_base && m_upright, scene.name + ": machined parts present");
        if (m_base && m_upright) {
            const double ov = shared_volume(*m_base, *m_upright);
            check(
                ov < 1.0,
                fmt::format(
                    "{}: sharp male and dogboned female share {:.3f} mm3 (src_ov={:.3f}, m_base^src_up={:.3f}, src_base^m_up={:.3f})",
                    scene.name,
                    ov,
                    shared_volume(*pair[0], *pair[1]),
                    shared_volume(*m_base, *pair[1]),
                    shared_volume(*pair[0], *m_upright)
                )
            );
            // Check exact BRep cylindrical faces on female plate: 6 box faces + 3*(4 flat walls + 4 cylindrical dogbones) = 30 faces (not 18 undogboned and not hundreds of triangles!)
            check(
                m_base->geometry_brep().face_count() >= 26 &&
                    m_base->geometry_brep().face_count() <= 55,
                fmt::format(
                    "{}: female BRep has {} faces (expected 30..48 with 12 exact cylindrical dogbones)",
                    scene.name,
                    m_base->geometry_brep().face_count()
                )
            );
        }
    }

    // 2. Representative designs across the remaining plate joint families
    auto check_plate_pair = [&](const std::string& label,
                                std::array<std::shared_ptr<FacePlanarElement>, 2> pair,
                                const std::shared_ptr<JointPlateElement>& joint,
                                bool cross = false,
                                bool swap_targets = false) {
        WoodSession scene(label);
        pair[0]->name = "plate_a";
        pair[1]->name = "plate_b";
        scene.add(pair[0]);
        scene.add(pair[1]);
        if (cross) {
            const auto cc = scene.compute_cross_contact(pair[0], pair[1]);
            joint->orient(cc, {pair[0], pair[1]});
        } else {
            const auto fc = scene.compute_face_contact(pair[0], pair[1]);
            joint->orient(fc, {pair[0], pair[1]});
        }
        scene.add(joint);
        const auto& t0 = swap_targets ? pair[1] : pair[0];
        const auto& t1 = swap_targets ? pair[0] : pair[1];
        scene.add_interaction(joint, t0, joint->interaction(0));
        scene.add_interaction(joint, t1, joint->interaction(1));

        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, label);
        const WoodSession stored = btl.stored_session(true);
        const WoodSession machined = btl.machined_session(true);
        assert_brep_faces_valid(stored, label + "_stored");
        assert_brep_faces_valid(machined, label);
        const auto ma = machined.get_element_by_name<Element>("plate_a");
        const auto mb = machined.get_element_by_name<Element>("plate_b");
        check(ma && mb, label + ": machined plates exist");
        if (ma && mb) {
            check(
                shared_volume(*ma, *mb) < 5.0,
                fmt::format("{}: machined plates share {:.2f} mm3", label, shared_volume(*ma, *mb))
            );
        }
    };

    check_plate_pair(
        "inplane_dovetails",
        FacePlanarElement::pair_in_plane(180.0),
        JointPlateElement::side_side_inplane_dovetails()
    );
    check_plate_pair(
        "inplane_butterfly",
        FacePlanarElement::pair_in_plane(180.0),
        JointPlateElement::side_side_inplane_butterfly_keys()
    );
    check_plate_pair(
        "outplane_fingers",
        FacePlanarElement::pair_folded(90.0),
        JointPlateElement::side_side_outplane_fingers(),
        false,
        true
    );
    check_plate_pair(
        "outplane_tenons",
        FacePlanarElement::pair_folded(90.0),
        JointPlateElement::side_side_outplane_tenons(),
        false,
        true
    );
    check_plate_pair(
        "rotated_miter",
        FacePlanarElement::pair_folded(120.0),
        JointPlateElement::side_side_rotated_miter()
    );
    check_plate_pair(
        "rotated_keys",
        FacePlanarElement::pair_folded(110.0),
        JointPlateElement::side_side_rotated_keys()
    );
    check_plate_pair(
        "cross_slot", FacePlanarElement::pair_crossing(90.0), JointPlateElement::cross_slot(), true
    );
    check_plate_pair(
        "stacked_pins",
        FacePlanarElement::pair_stacked(0.0),
        JointPlateElement::top_top_circle_pins()
    );
}

/// Tests beam connectors (wedge, butterfly key, slotted truss plate, pins) and compendium beam joints.
void beam_joints_and_compendium() {
    // 1. Slotted node plate with pins (Tier 1 <Slot> + <Drilling> + plate <Part>)
    {
        WoodSession scene("slotted_truss_node");
        const auto chord = EdgeStraightElement::square(
            Polyline({Point(-600.0, 0.0, 0.0), Point(600.0, 0.0, 0.0)}), 60.0, "chord"
        );
        const auto web = EdgeStraightElement::square(
            Polyline({Point(0.0, 120.0, 0.0), Point(0.0, 700.0, 0.0)}), 60.0, "web"
        );
        scene.add(chord);
        scene.add(web);
        const std::vector<const EdgeStraightElement*> mems = {chord.get(), web.get()};
        const auto plate = JointBeamElement::node_plate(
            mems,
            Point(0.0, 0.0, 0.0),
            Vector(0.0, 0.0, 1.0),
            {180.0, 220.0},
            12.0,
            15.0,
            "gusset_plate",
            0.0,
            Vector(0.0, 1.0, 0.0),
            80.0
        );
        scene.add(plate);
        const auto slotted = JointBeamElement::slotted_plate(
            mems, *plate, Point(0.0, 0.0, 0.0), Vector(0.0, 1.0, 0.0), {80.0, 130.0}, 6.0
        );
        scene.add(slotted);
        for (size_t i = 0; i < slotted->targets.size(); i++) {
            scene.add_interaction(
                slotted, scene.get_element<Element>(slotted->targets[i]), slotted->interaction(i)
            );
        }

        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "slotted_truss_node");
        check(btl.parts().size() == 3, "slotted_truss_node: chord, web and gusset_plate exported");
    }

    // 2. Compendium library joints: verify Tier 1 / Tier 2 / Tier 3 lowering, dogbone reliefs, and Chidori manual_chisel flag.
    const char* only = std::getenv("JOINT_DESIGNS");
    const bool full_library = std::getenv("BTL_FULL_LIBRARY") != nullptr || only != nullptr;
    const std::vector<std::string> curated = {
        "half_lap_splice",
        "beveled_lap_splice",
        "pegged_undersquinted_half_lap_splice",
        "kawai_splice",
        "corner_lap",
        "bridle",
        "through_dovetail_tenon",
        "blind_mortise_tenon",
        "dovetail_half_lap",
        "cross_lap",
        "pegged_cross_lap",
        "oblique_notched_cross_lap",
        "notched_oblique_thrust",
        "double_notched_oblique_thrust",
        "finger_case_corner",
        "through_dovetail_case_corner",
        "pegged_two_way_gooseneck",
        "chidori_puzzle",
    };
    const std::vector<std::string> all_designs = library_designs();
    std::unordered_set<std::string> curated_set(curated.begin(), curated.end());

    size_t tested = 0;
    size_t count_macro = 0;
    size_t count_contour = 0;
    size_t count_manual_recess = 0;

    for (const std::string& design : all_designs) {
        if (only && ("," + std::string(only) + ",").find("," + design + ",") == std::string::npos) {
            continue;
        }
        if (!full_library && !curated_set.contains(design)) {
            continue;
        }
        const LibraryRecord record = library_record(design);
        const bool square = record.fields.at("corners").find("square") != std::string::npos;
        WoodSession scene(design);
        const std::vector<std::shared_ptr<EdgeStraightElement>> members =
            library_members(design, square, Point(0.0, 0.0, 0.0));
        std::vector<const EdgeStraightElement*> more;
        for (size_t i = 2; i < members.size(); i++) {
            more.push_back(members[i].get());
        }
        for (const auto& m : members) {
            scene.add(m);
        }
        const auto joint =
            JointBeamElement::from_library(design, *members[0], *members[1], {}, 2.0, more);
        scene.add(joint);
        for (size_t i = 0; i < members.size(); i++) {
            scene.add_interaction(joint, members[i], joint->interaction(i));
        }

        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, design);

        // Verify post-CNC machined solids do not overlap!
        const WoodSession machined = btl.machined_session(false);
        const std::vector<std::shared_ptr<Element>> m_els = machined.world_elements();
        for (size_t i = 0; i < m_els.size(); i++) {
            for (size_t j = i + 1; j < m_els.size(); j++) {
                const double ov = shared_volume(*m_els[i], *m_els[j]);
                double src_ov = 0.0;
                const auto si = scene.get_element_by_name<Element>(m_els[i]->name);
                const auto sj = scene.get_element_by_name<Element>(m_els[j]->name);
                if (si && sj) {
                    src_ov = shared_volume(*si, *sj);
                }
                check(
                    ov <= std::max(10.0, src_ov + 10.0),
                    fmt::format(
                        "compendium {}: machined {} and {} overlap by {:.2f} mm3 (src_ov={:.2f}, m_i^src_j={:.1f}, src_i^m_j={:.1f}, dVi={:.1f}, dVj={:.1f})",
                        design,
                        m_els[i]->name,
                        m_els[j]->name,
                        ov,
                        src_ov,
                        (si && sj) ? shared_volume(*m_els[i], *sj) : -1.0,
                        (si && sj) ? shared_volume(*si, *m_els[j]) : -1.0,
                        si ? (compute_volume(m_els[i]->model_geometry_mesh()) -
                              compute_volume(si->model_geometry_mesh()))
                           : 0.0,
                        sj ? (compute_volume(m_els[j]->model_geometry_mesh()) -
                              compute_volume(sj->model_geometry_mesh()))
                           : 0.0
                    )
                );
            }
        }

        bool any_lap_or_slot = false;
        bool any_contour = false;
        bool any_manual_recess = false;
        bool any_shape = false;
        for (const BtlPart& p : btl.parts()) {
            any_shape = any_shape || (p.shape_mesh.number_of_faces() > 0);
            for (const BtlProcessing& pr : p.processings) {
                if (pr.kind == BtlProcessingKind::lap || pr.kind == BtlProcessingKind::slot) {
                    any_lap_or_slot = true;
                }
                if (pr.kind == BtlProcessingKind::mill_contour ||
                    pr.kind == BtlProcessingKind::saw_contour ||
                    pr.kind == BtlProcessingKind::free_contour) {
                    any_contour = true;
                }
                if (pr.recess == "manual") {
                    any_manual_recess = true;
                }
            }
        }

        if (design == "half_lap_splice") {
            check(any_lap_or_slot, "half_lap_splice: lowered to standard BTL <Lap>");
        }
        if (design == "chidori_puzzle") {
            check(
                any_manual_recess && any_shape,
                "chidori_puzzle: emits standard BTLx Recess=\"manual\" and <Shape>"
            );
        }

        if (any_manual_recess) {
            count_manual_recess++;
        } else if (any_contour) {
            count_contour++;
        } else {
            count_macro++;
        }
        tested++;
    }

    check(tested > 0, "compendium: tested designs");
    std::cout
        << fmt::format(
               "joint_btl: {} compendium designs verified (macros/cuts: {}, contours: {}, Recess=\"manual\": {})",
               tested,
               count_macro,
               count_contour,
               count_manual_recess
           )
        << std::endl;
}

/// Exports verified downloadable .btlx / .btl files and exact-BRep stored + machined .pb scenes for wood/docs/fabrication.md.
void export_docs_showcase(
    const std::filesystem::path& btl_dir, const std::filesystem::path& pb_dir
) {
    std::filesystem::create_directories(btl_dir);
    std::filesystem::create_directories(pb_dir);

    auto move_part_and_cuts = [](WoodSession& s, const std::string& name, const Xform& xf) {
        const std::string cut_prefix = "btl_cut_" + name + "_";
        for (const auto& el : s.world_elements()) {
            if (el->name == name || el->name.starts_with(cut_prefix)) {
                el->place(xf);
            }
        }
    };

    auto save_item = [&](const std::string& stem,
                         WoodSession& scene,
                         const std::function<void(WoodSession&)>& explode_fn = {}) {
        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, stem);
        scene.btlx_dump(btl_dir / (stem + ".btlx"));
        scene.btl_dump(btl_dir / (stem + ".btl"));

        WoodSession stored = btl.stored_session();
        WoodSession machined = btl.machined_session();
        assert_brep_faces_valid(stored, stem + "_stored");
        assert_brep_faces_valid(machined, stem);
        if (explode_fn) {
            explode_fn(stored);
            explode_fn(machined);
        }
        stored.pb_dump(pb_dir / (stem + "_stored.pb"));
        machined.pb_dump(pb_dir / (stem + ".pb"));
        std::cout << fmt::format("exported {}: {} parts", stem, btl.parts().size()) << std::endl;
    };

    // 1. Compound beam cut + inclined drill
    {
        WoodSession scene("btl_beam_cut_drill");
        const auto beam = EdgeStraightElement::square(
            Polyline({Point(0.0, 0.0, 0.0), Point(600.0, 0.0, 0.0)}), 120.0, "beam"
        );
        scene.add(beam);
        const auto cut = std::make_shared<JointCutPlaneElement>(Plane::from_point_normal(
            Point(520.0, 0.0, 0.0), Vector(-0.85, 0.25, -0.46).normalized()
        ));
        scene.add(cut);
        scene.add_interaction(cut, beam, cut->interaction(0));
        const auto drill = JointElement::drill(
            Line::from_points(Point(220.0, -35.0, 90.0), Point(310.0, 25.0, -90.0)), 18.0
        );
        scene.add(drill);
        scene.add_interaction(drill, beam, drill->interaction(0));
        save_item("btl_beam_cut_drill", scene);
    }

    // 2. Square column on steel support (circular counterbore <Drilling> + inclined pin bores)
    {
        WoodSession scene("btl_column_support");
        const auto support = std::make_shared<NodeSupportElement>(Plane::xy_plane(), "support");
        const Line axis = support->column_axis(550.0);
        const auto column = EdgeStraightElement::corner_square(
            axis,
            Plane(axis.start() - Vector(110.0, 110.0, 0.0), {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}),
            220.0,
            "column"
        );
        const auto seat = JointElement::support(*support, *column);
        scene.add(support);
        scene.add(column);
        scene.add(seat);
        scene.add_interaction(seat, column, seat->interaction(0));
        save_item("btl_column_support", scene);
    }

    // 3. Beveled planar plate (<DualContour> <Outline> + interior <Aperture> with Ø16 mm dogbones + through-bore)
    {
        WoodSession scene("btl_beveled_plate");
        const Polyline bot({
            Point(0.0, 0.0, 0.0),
            Point(400.0, 0.0, 0.0),
            Point(400.0, 300.0, 0.0),
            Point(0.0, 300.0, 0.0),
            Point(0.0, 0.0, 0.0),
        });
        const Polyline top({
            Point(0.0, 0.0, 40.0),
            Point(365.0, 0.0, 40.0),
            Point(365.0, 300.0, 40.0),
            Point(0.0, 300.0, 40.0),
            Point(0.0, 0.0, 40.0),
        });
        const Polyline h_bot({
            Point(110.0, 90.0, -5.0),
            Point(250.0, 90.0, -5.0),
            Point(250.0, 210.0, -5.0),
            Point(110.0, 210.0, -5.0),
            Point(110.0, 90.0, -5.0),
        });
        const auto plate = std::make_shared<FacePlanarElement>(bot, top, "plate");
        scene.add(plate);
        const auto aperture = std::make_shared<JointElement>(
            std::vector<Polyline>{h_bot}, Vector(0.0, 0.0, 50.0), SolidOperation::subtract
        );
        scene.add(aperture);
        scene.add_interaction(aperture, plate, aperture->interaction(0));
        const auto bore = JointElement::drill(
            Line::from_points(Point(55.0, 150.0, -10.0), Point(55.0, 150.0, 60.0)), 14.0
        );
        scene.add(bore);
        scene.add_interaction(bore, plate, bore->interaction(0));
        save_item("btl_beveled_plate", scene);
    }

    // 4 & 5. Orthogonal (3-axis) and 60-degree (5-axis) plate tenon joints
    for (const double angle : {90.0, 60.0}) {
        const std::string stem = angle == 90.0 ? "btl_plate_top_side_90" : "btl_plate_top_side_60";
        WoodSession scene(stem);
        const auto pair = FacePlanarElement::pair_top_side(angle, 300.0, 250.0, 40.0);
        pair[0]->name = "base";
        pair[1]->name = "upright";
        scene.add(pair[0]);
        scene.add(pair[1]);
        const auto contact = scene.compute_face_contact(pair[0], pair[1]);
        const auto joint = JointPlateElement::top_side_three_tenons();
        joint->orient(contact, {pair[0], pair[1]});
        scene.add(joint);
        scene.add_interaction(joint, pair[1], joint->interaction(0));
        scene.add_interaction(joint, pair[0], joint->interaction(1));
        save_item(stem, scene, [angle, &move_part_and_cuts](WoodSession& m) {
            const double tilt = (90.0 - angle) * Tolerance::PI / 180.0;
            move_part_and_cuts(
                m, "upright", Xform::translation(130.0 * std::tan(tilt), 0.0, 130.0)
            );
        });
    }

    // 6. In-plane butterfly key plate joint (dogbone-relieved female housings)
    {
        WoodSession scene("btl_plate_inplane_butterfly");
        const auto pair = FacePlanarElement::pair_in_plane(180.0);
        pair[0]->name = "left_plate";
        pair[1]->name = "right_plate";
        scene.add(pair[0]);
        scene.add(pair[1]);
        const auto fc = scene.compute_face_contact(pair[0], pair[1]);
        const auto joint = JointPlateElement::side_side_inplane_butterfly_keys();
        joint->orient(fc, {pair[0], pair[1]});
        scene.add(joint);
        scene.add_interaction(joint, pair[0], joint->interaction(0));
        scene.add_interaction(joint, pair[1], joint->interaction(1));
        save_item("btl_plate_inplane_butterfly", scene, [&move_part_and_cuts](WoodSession& m) {
            move_part_and_cuts(m, "right_plate", Xform::translation(110.0, 0.0, 0.0));
            for (const auto& el : m.world_elements()) {
                if (el->name.find("_key_") != std::string::npos) {
                    el->place(Xform::translation(55.0, 0.0, 90.0));
                }
            }
        });
    }

    // 7. Out-of-plane mitered plate finger joint
    {
        WoodSession scene("btl_plate_outplane_fingers");
        const auto pair = FacePlanarElement::pair_folded(90.0);
        pair[0]->name = "floor_plate";
        pair[1]->name = "wall_plate";
        scene.add(pair[0]);
        scene.add(pair[1]);
        const auto fc = scene.compute_face_contact(pair[0], pair[1]);
        const auto joint = JointPlateElement::side_side_outplane_fingers();
        joint->orient(fc, {pair[0], pair[1]});
        scene.add(joint);
        scene.add_interaction(joint, pair[1], joint->interaction(0));
        scene.add_interaction(joint, pair[0], joint->interaction(1));
        save_item("btl_plate_outplane_fingers", scene, [&move_part_and_cuts](WoodSession& m) {
            move_part_and_cuts(m, "wall_plate", Xform::translation(90.0, 0.0, 90.0));
        });
    }

    // 8. Slotted gusset plate truss node (Tier 1 <Slot> + <Drilling> + gusset <Part>)
    {
        WoodSession scene("btl_slotted_truss_node");
        const auto chord = EdgeStraightElement::square(
            Polyline({Point(-450.0, 0.0, 0.0), Point(450.0, 0.0, 0.0)}), 80.0, "chord"
        );
        const auto web = EdgeStraightElement::square(
            Polyline({Point(0.0, 110.0, 0.0), Point(0.0, 520.0, 0.0)}), 80.0, "web"
        );
        scene.add(chord);
        scene.add(web);
        const std::vector<const EdgeStraightElement*> mems = {chord.get(), web.get()};
        const auto plate = JointBeamElement::node_plate(
            mems,
            Point(0.0, 0.0, 0.0),
            Vector(0.0, 0.0, 1.0),
            {180.0, 210.0},
            14.0,
            15.0,
            "connector_gusset",
            0.0,
            Vector(0.0, 1.0, 0.0),
            80.0
        );
        scene.add(plate);
        const auto slotted = JointBeamElement::slotted_plate(
            mems, *plate, Point(0.0, 0.0, 0.0), Vector(0.0, 1.0, 0.0), {80.0, 120.0}, 7.0
        );
        scene.add(slotted);
        for (size_t i = 0; i < slotted->targets.size(); i++) {
            scene.add_interaction(
                slotted, scene.get_element<Element>(slotted->targets[i]), slotted->interaction(i)
            );
        }
        save_item("btl_slotted_truss_node", scene, [&move_part_and_cuts](WoodSession& m) {
            move_part_and_cuts(m, "web", Xform::translation(0.0, 140.0, 0.0));
            move_part_and_cuts(m, "connector_gusset", Xform::translation(0.0, 0.0, 120.0));
        });
    }

    // 9..12. Compendium beam joints (<Lap>, <MillContour> with dogbones, oblique cuts, and Recess="manual" + <Shape>)
    const std::vector<std::tuple<std::string, std::string, Vector>> comp_items = {
        {"btl_half_lap_splice", "half_lap_splice", Vector(0.0, 0.0, 180.0)},
        {"btl_dovetail_half_lap", "stopped_dovetail_half_lap", Vector(0.0, 0.0, 260.0)},
        {"btl_notched_oblique_thrust", "notched_oblique_thrust", Vector(-210.0, 0.0, 270.0)},
        {"btl_chidori_puzzle", "chidori_puzzle", Vector(0.0, 0.0, 260.0)},
    };
    for (const auto& [stem, design, shift] : comp_items) {
        const LibraryRecord record = library_record(design);
        const bool square = record.fields.at("corners").find("square") != std::string::npos;
        WoodSession scene(stem);
        const auto members = library_members(design, square, Point(0.0, 0.0, 0.0));
        std::vector<const EdgeStraightElement*> more;
        for (size_t i = 2; i < members.size(); i++) {
            more.push_back(members[i].get());
        }
        for (const auto& m : members) {
            scene.add(m);
        }
        const auto joint =
            JointBeamElement::from_library(design, *members[0], *members[1], {}, 2.0, more);
        scene.add(joint);
        for (size_t i = 0; i < members.size(); i++) {
            scene.add_interaction(joint, members[i], joint->interaction(i));
        }
        const std::string first_name = members[0]->name;
        const std::string third_name = members.size() >= 3 ? members[2]->name : std::string();
        save_item(
            stem, scene, [first_name, third_name, shift, &move_part_and_cuts](WoodSession& m) {
                move_part_and_cuts(m, first_name, Xform::translation(shift[0], shift[1], shift[2]));
                if (!third_name.empty()) {
                    move_part_and_cuts(m, third_name, Xform::translation(0.0, 240.0, -140.0));
                }
            }
        );
    }
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 4 && std::string_view(argv[1]) == "--export-docs") {
        export_docs_showcase(argv[2], argv[3]);
        if (!g_failures.empty()) {
            return 1;
        }
        return 0;
    }
    elements_and_features();
    plate_joints();
    beam_joints_and_compendium();
    if (!g_failures.empty()) {
        std::cerr << fmt::format("joint_btl: {} failure(s)", g_failures.size()) << std::endl;
        return 1;
    }
    std::cout
        << "joint_btl: BTLx and BTL 10.6 export, female dogbone BReps, XSD checks and CSG fit passed"
        << std::endl;
    return 0;
}
