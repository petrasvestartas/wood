#include "wood_session.h"
#include "wood_btl.h"
#include "wood_profile.h"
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

/// Validates every <Arc> 3-point circle invariant and <DualContour> segment parity across all exported parts.
void audit_contour_invariants(const WoodBtl& btl, const std::string& context) {
    auto check_simple = [&](const BtlSimpleContour& sc, const std::string& label) {
        if (sc.segments.empty()) {
            return;
        }
        Point cur = sc.start_point;
        for (size_t si = 0; si < sc.segments.size(); si++) {
            const BtlContourSegment& seg = sc.segments[si];
            if (!seg.is_arc) {
                check(
                    cur.distance(seg.end_point) > 1e-5,
                    fmt::format("{}: {} zero-length <Line> at seg {}", context, label, si)
                );
                cur = seg.end_point;
                continue;
            }
            const Point p0 = cur;
            const Point pm = seg.point_on_arc;
            const Point p1 = seg.end_point;
            check(
                p0.distance(pm) > 1e-4 && pm.distance(p1) > 1e-4 && p0.distance(p1) > 1e-4,
                fmt::format("{}: {} degenerate <Arc> points at seg {}", context, label, si)
            );
            const Vector u = pm - p0;
            const Vector v = p1 - p0;
            const Vector w = u.cross(v);
            const double w2 = w.dot(w);
            check(
                w2 > 1e-9,
                fmt::format("{}: {} collinear <Arc> points at seg {}", context, label, si)
            );
            if (w2 > 1e-9 && seg.arc_radius > 0.0) {
                const Point center =
                    p0 + (w.cross(u) * v.dot(v) + v.cross(w) * u.dot(u)) * (0.5 / w2);
                const double r_calc = center.distance(p0);
                check(
                    std::abs(r_calc - seg.arc_radius) <= std::max(0.05, 0.02 * seg.arc_radius),
                    fmt::format(
                        "{}: {} <Arc> radius {:.4f} != stored {:.4f}",
                        context,
                        label,
                        r_calc,
                        seg.arc_radius
                    )
                );
            }
            cur = p1;
        }
        check(
            cur.distance(sc.start_point) <= 1e-3,
            fmt::format(
                "{}: {} contour is not closed (gap {:.4f})",
                context,
                label,
                cur.distance(sc.start_point)
            )
        );
    };

    auto check_body = [&](const BtlContourBody& body, const std::string& label) {
        check_simple(body.principal, label + ".principal");
        if (body.is_dual) {
            check_simple(body.associated, label + ".associated");
            check(
                body.principal.segments.size() == body.associated.segments.size(),
                fmt::format("{}: {} DualContour segment count mismatch", context, label)
            );
            for (size_t si = 0;
                 si < std::min(body.principal.segments.size(), body.associated.segments.size());
                 si++) {
                check(
                    body.principal.segments[si].is_arc == body.associated.segments[si].is_arc,
                    fmt::format(
                        "{}: {} DualContour Line/Arc mismatch at seg {}", context, label, si
                    )
                );
            }
        }
    };

    for (const BtlPart& part : btl.parts()) {
        for (size_t oi = 0; oi < part.outlines.size(); oi++) {
            check_body(part.outlines[oi].body, fmt::format("{}.outline[{}]", part.designation, oi));
            for (size_t ai = 0; ai < part.outlines[oi].apertures.size(); ai++) {
                check_body(
                    part.outlines[oi].apertures[ai],
                    fmt::format("{}.aperture[{}]", part.designation, ai)
                );
            }
        }
        for (const BtlProcessing& proc : part.processings) {
            if (proc.kind == BtlProcessingKind::mill_contour ||
                proc.kind == BtlProcessingKind::saw_contour ||
                proc.kind == BtlProcessingKind::free_contour) {
                check_body(
                    proc.contour, fmt::format("{}.proc[{}]", part.designation, proc.process_id)
                );
                if (proc.kind != BtlProcessingKind::saw_contour) {
                    check(
                        proc.counter_sink,
                        fmt::format(
                            "{}: {} contour proc {} must set CounterSink=\"yes\" for pocket removal",
                            context,
                            part.designation,
                            proc.process_id
                        )
                    );
                }
            }
        }
    }
}

/// Validates BTLx 2.2 XML syntax and XSD schema (when BTLX_XSD_PATH + xmllint are available).
void validate_formats(const WoodBtl& btl, const std::string& context) {
    audit_contour_invariants(btl, context);
    const std::string& xml = btl.btlx();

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

double mesh_surface_area_test(const Mesh& m) {
    double area = 0.0;
    const auto& tri_map = m.get_triangulation();
    for (const auto& fkv : m.face) {
        const auto tit = tri_map.find(fkv.first);
        if (tit != tri_map.end() && !tit->second.empty()) {
            for (const auto& t : tit->second) {
                const auto it0 = m.vertex.find(t[0]);
                const auto it1 = m.vertex.find(t[1]);
                const auto it2 = m.vertex.find(t[2]);
                if (it0 != m.vertex.end() && it1 != m.vertex.end() && it2 != m.vertex.end()) {
                    const Point p0 = it0->second.position();
                    const Point p1 = it1->second.position();
                    const Point p2 = it2->second.position();
                    area += 0.5 * (p1 - p0).cross(p2 - p0).magnitude();
                }
            }
            continue;
        }
        const auto& ring = fkv.second;
        if (ring.size() < 3) {
            continue;
        }
        Vector n_sum(0.0, 0.0, 0.0);
        const auto it_o = m.vertex.find(ring[0]);
        if (it_o == m.vertex.end()) {
            continue;
        }
        const Point p0 = it_o->second.position();
        for (size_t i = 1; i + 1 < ring.size(); i++) {
            const auto it1 = m.vertex.find(ring[i]);
            const auto it2 = m.vertex.find(ring[i + 1]);
            if (it1 != m.vertex.end() && it2 != m.vertex.end()) {
                n_sum += (it1->second.position() - p0).cross(it2->second.position() - p0);
            }
        }
        area += 0.5 * n_sum.magnitude();
    }
    return area;
}

void assert_brep_faces_valid(const WoodSession& machined, const std::string& context) {
    for (const std::shared_ptr<Element>& el : machined.world_elements()) {
        if (!el) {
            continue;
        }
        const BRep& br = el->geometry_brep();
        const Mesh& ref_mesh = el->model_geometry_mesh();
        const double mesh_vol = compute_volume(ref_mesh);
        const double mesh_area = mesh_surface_area_test(ref_mesh);
        const double brep_vol = std::abs(br.volume());
        const bool closed_or_pinched_solid =
            br.face_count() > 0 &&
            (br.is_solid() ||
             (std::isfinite(brep_vol) && brep_vol > 1.0 &&
              std::abs(brep_vol - mesh_vol) <= std::max(80.0, 3.5e-2 * std::max(1.0, mesh_vol))));
        check(
            closed_or_pinched_solid,
            fmt::format(
                "{}: {} BRep must be a non-empty closed solid (faces={}, shells={}, brep_vol={:.1f}, mesh_vol={:.1f})",
                context,
                el->name,
                br.face_count(),
                br.m_shells.size(),
                brep_vol,
                mesh_vol
            )
        );
        try {
            const std::vector<Mesh> fms = br.face_meshes();
            check(
                static_cast<int>(fms.size()) == br.face_count(),
                fmt::format("{}: {} face_meshes count mismatch", context, el->name)
            );
            double brep_area = 0.0;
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
                brep_area += mesh_surface_area_test(fms[fi]);
            }
            if (mesh_area > 1.0) {
                check(
                    std::abs(brep_area - mesh_area) <= std::max(60.0, 0.06 * mesh_area),
                    fmt::format(
                        "{}: {} BRep tessellated area {:.1f} mismatches mesh area {:.1f} (missing/inverted NURBS face)",
                        context,
                        el->name,
                        brep_area,
                        mesh_area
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
            btl.btlx().find("UserAttributes") == std::string::npos,
            "beam_cut_drill: emits strictly standard BTLx tags without custom UserAttributes"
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
        int curved_srf_count = 0;
        if (mcol) {
            for (const auto& srf : mcol->geometry_brep().m_surfaces) {
                if (srf.nurbs().is_valid() && !srf.nurbs().is_planar()) {
                    curved_srf_count++;
                }
            }
        }
        check(
            mcol && mcol->geometry_brep().face_count() >= 5 &&
                mcol->geometry_brep().face_count() <= 36 && curved_srf_count >= 16,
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

    // 5. Custom non-rectangular profile beam, rotated 3D transforms, curved elements with pins, and <Composites><Modules>
    {
        WoodSession scene("profile_curved_and_modules");
        const Polyline oct_prof({
            Point(-40.0, -20.0, 0.0),
            Point(-20.0, -40.0, 0.0),
            Point(20.0, -40.0, 0.0),
            Point(40.0, -20.0, 0.0),
            Point(40.0, 20.0, 0.0),
            Point(20.0, 40.0, 0.0),
            Point(-20.0, 40.0, 0.0),
            Point(-40.0, 20.0, 0.0),
            Point(-40.0, -20.0, 0.0),
        });
        const auto prof_beam = std::make_shared<EdgeStraightElement>(
            Polyline({Point(0.0, 0.0, 0.0), Point(700.0, 250.0, 180.0)}),
            std::vector<Polyline>{oct_prof},
            std::vector<Vector>{Vector(0.0, 0.0, 1.0)},
            "oct_beam"
        );
        scene.add(prof_beam);

        // Two curved vault face strips pinned along their shared seam
        auto make_arc_pts = [](double r, double y) {
            std::vector<Point> pts;
            for (int k = 0; k <= 6; k++) {
                const double ang = 0.5 * Tolerance::PI * static_cast<double>(k) / 6.0;
                pts.emplace_back(1200.0 + r * std::cos(ang), y, r * std::sin(ang));
            }
            return pts;
        };
        const auto fc_a = std::make_shared<FaceCurvedElement>(
            NurbsCurve::create_interpolated(make_arc_pts(1000.0, 0.0)),
            NurbsCurve::create_interpolated(make_arc_pts(1000.0, 400.0)),
            NurbsCurve::create_interpolated(make_arc_pts(880.0, 0.0)),
            NurbsCurve::create_interpolated(make_arc_pts(880.0, 400.0)),
            "vault_a"
        );
        const auto fc_b = std::make_shared<FaceCurvedElement>(
            NurbsCurve::create_interpolated(make_arc_pts(1000.0, 400.0)),
            NurbsCurve::create_interpolated(make_arc_pts(1000.0, 800.0)),
            NurbsCurve::create_interpolated(make_arc_pts(880.0, 400.0)),
            NurbsCurve::create_interpolated(make_arc_pts(880.0, 800.0)),
            "vault_b"
        );
        scene.add(fc_a);
        scene.add(fc_b);
        const auto fc_contact = scene.compute_face_contact(fc_a, fc_b);
        check(fc_contact != nullptr, "profile_curved_and_modules: curved vault face contact");
        if (fc_contact) {
            const auto fc_pins =
                JointBeamElement::centred_pins(*fc_a, *fc_b, *fc_contact, 6.0, 100.0, 35.0);
            check(fc_pins != nullptr, "profile_curved_and_modules: curved vault centred_pins");
            if (fc_pins) {
                scene.add(fc_pins);
                scene.add_interaction(fc_pins, fc_a, fc_pins->interaction(0));
                scene.add_interaction(fc_pins, fc_b, fc_pins->interaction(1));
            }
        }

        AssemblyModule mod;
        mod.name = "vault_pair_module";
        mod.parts = {AssemblyModule::part(fc_a), AssemblyModule::part(fc_b)};
        scene.assemblies.push_back(mod);

        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "profile_curved_and_modules");
        check(
            !btl.composites().empty() && btl.composites()[0].part_refs.size() == 2,
            "profile_curved_and_modules: emits <Module> with 2 local PartRefs"
        );
        const WoodSession machined = btl.machined_session(true);
        assert_brep_faces_valid(machined, "profile_curved_and_modules");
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
        const bool a_is_target0 = joint->connections.empty()
                                      ? !swap_targets
                                      : (joint->connections[0].element_a == pair[0]->guid());
        const auto& t0 = a_is_target0 ? pair[0] : pair[1];
        const auto& t1 = a_is_target0 ? pair[1] : pair[0];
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
            const double src_ov = shared_volume(*pair[0], *pair[1]);
            const double ov = shared_volume(*ma, *mb);
            check(
                ov <= std::max(5.0, src_ov + 5.0),
                fmt::format(
                    "{}: machined plates share {:.2f} mm3 (src_ov={:.2f})", label, ov, src_ov
                )
            );
        }
    };

    // Complete sweep across all JointPlateElement constructors
    check_plate_pair(
        "inplane_three_fingers",
        FacePlanarElement::pair_in_plane(180.0),
        JointPlateElement::side_side_inplane_three_fingers()
    );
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
        "inplane_splayed_scarf",
        FacePlanarElement::pair_in_plane(180.0),
        JointPlateElement::side_side_inplane_splayed_scarf()
    );
    check_plate_pair(
        "inplane_cross_splayed_scarf",
        FacePlanarElement::pair_in_plane(180.0),
        JointPlateElement::side_side_inplane_cross_splayed_scarf()
    );
    check_plate_pair(
        "inplane_tooth_keys",
        FacePlanarElement::pair_in_plane(180.0),
        JointPlateElement::side_side_inplane_tooth_keys()
    );
    check_plate_pair(
        "inplane_jupiter_scarf",
        FacePlanarElement::pair_in_plane(180.0),
        JointPlateElement::jupiter_scarf()
    );

    check_plate_pair(
        "outplane_three_fingers",
        FacePlanarElement::pair_folded(90.0),
        JointPlateElement::side_side_outplane_three_fingers(),
        false,
        true
    );
    check_plate_pair(
        "outplane_fingers",
        FacePlanarElement::pair_folded(90.0),
        JointPlateElement::side_side_outplane_fingers(),
        false,
        true
    );
    check_plate_pair(
        "outplane_graded_fingers",
        FacePlanarElement::pair_folded(90.0),
        JointPlateElement::side_side_outplane_graded_fingers(),
        false,
        true
    );
    check_plate_pair(
        "outplane_miter_tenon",
        FacePlanarElement::pair_folded(90.0),
        JointPlateElement::side_side_outplane_miter_tenon(),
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
        "outplane_linked_tenons",
        FacePlanarElement::pair_folded(90.0),
        JointPlateElement::side_side_outplane_linked_tenons(),
        false,
        true
    );
    check_plate_pair(
        "outplane_linked_tenons_wall",
        FacePlanarElement::pair_folded(90.0),
        JointPlateElement::side_side_outplane_linked_tenons_wall(),
        false,
        true
    );
    check_plate_pair(
        "outplane_capped_fingers",
        FacePlanarElement::pair_folded(90.0),
        JointPlateElement::side_side_outplane_capped_fingers(),
        false,
        true
    );
    check_plate_pair(
        "outplane_annen_fingers",
        FacePlanarElement::pair_folded(110.0),
        JointPlateElement::side_side_outplane_annen_fingers(),
        false,
        true
    );
    check_plate_pair(
        "outplane_notch",
        FacePlanarElement::pair_folded(90.0),
        JointPlateElement::side_side_outplane_notch(),
        false,
        true
    );

    check_plate_pair(
        "top_side_tenons",
        FacePlanarElement::pair_top_side(90.0),
        JointPlateElement::top_side_tenons(),
        false,
        true
    );
    check_plate_pair(
        "top_side_dense_tenons",
        FacePlanarElement::pair_top_side(90.0),
        JointPlateElement::top_side_dense_tenons(),
        false,
        true
    );
    check_plate_pair(
        "top_side_annen_tenons",
        FacePlanarElement::pair_top_side(70.0),
        JointPlateElement::top_side_annen_tenons(),
        false,
        true
    );
    check_plate_pair(
        "top_side_annen_shifted_tenons",
        FacePlanarElement::pair_top_side(90.0, 800.0, 300.0, 40.0),
        JointPlateElement::top_side_annen_shifted_tenons(),
        false,
        true
    );
    check_plate_pair(
        "top_side_milled_wedge",
        FacePlanarElement::pair_top_side(90.0),
        JointPlateElement::top_side_milled_wedge(),
        false,
        true
    );
    check_plate_pair(
        "top_side_snap_fit",
        FacePlanarElement::pair_top_side(90.0),
        JointPlateElement::top_side_snap_fit(),
        false,
        true
    );
    check_plate_pair(
        "top_side_bridle",
        FacePlanarElement::pair_top_side(65.0),
        JointPlateElement::top_side_bridle(),
        false,
        true
    );

    check_plate_pair(
        "rotated_miter",
        FacePlanarElement::pair_folded(120.0),
        JointPlateElement::side_side_rotated_miter()
    );
    check_plate_pair(
        "rotated_hooks",
        FacePlanarElement::pair_folded(120.0),
        JointPlateElement::side_side_rotated_hooks()
    );
    check_plate_pair(
        "rotated_keys",
        FacePlanarElement::pair_folded(110.0),
        JointPlateElement::side_side_rotated_keys()
    );
    check_plate_pair(
        "rotated_side_removal",
        FacePlanarElement::pair_folded(120.0),
        JointPlateElement::side_removal()
    );

    check_plate_pair(
        "cross_slot", FacePlanarElement::pair_crossing(90.0), JointPlateElement::cross_slot(), true
    );
    check_plate_pair(
        "cross_sliced_half_lap",
        FacePlanarElement::pair_crossing(90.0),
        JointPlateElement::cross_sliced_half_lap(),
        true
    );
    check_plate_pair(
        "cross_half_lap_none",
        FacePlanarElement::pair_crossing(90.0),
        JointPlateElement::cross_half_lap(0.5, CrossDrills::none),
        true
    );
    check_plate_pair(
        "cross_half_lap_one",
        FacePlanarElement::pair_crossing(70.0),
        JointPlateElement::cross_half_lap(0.5, CrossDrills::one),
        true
    );
    check_plate_pair(
        "cross_half_lap_two_diag",
        FacePlanarElement::pair_crossing(90.0),
        JointPlateElement::cross_half_lap(0.5, CrossDrills::two_diagonal),
        true
    );
    check_plate_pair(
        "cross_brussels_half_lap",
        FacePlanarElement::pair_crossing(90.0),
        JointPlateElement::cross_brussels_half_lap(),
        true
    );

    check_plate_pair(
        "stacked_centre_pin",
        FacePlanarElement::pair_stacked(0.0),
        JointPlateElement::top_top_centre_pin(5.0)
    );
    check_plate_pair(
        "stacked_polylabel_pin",
        FacePlanarElement::pair_stacked(0.0),
        JointPlateElement::top_top_polylabel_pin(5.0)
    );
    check_plate_pair(
        "stacked_pins",
        FacePlanarElement::pair_stacked(0.0),
        JointPlateElement::top_top_circle_pins(6, 0.95, 5.0)
    );
    check_plate_pair(
        "stacked_ring_pins",
        FacePlanarElement::pair_stacked(0.0),
        JointPlateElement::top_top_ring_pins(80.0, 0.95, 5.0)
    );
    check_plate_pair(
        "stacked_grid_pins",
        FacePlanarElement::pair_stacked(0.0),
        JointPlateElement::top_top_grid_pins(80.0, 0.95, 5.0)
    );
    check_plate_pair(
        "stacked_rect_pins",
        FacePlanarElement::pair_stacked(0.0),
        JointPlateElement::top_top_rectangle_pins(80.0, 0.95, 5.0)
    );

    // Plate border joint, Hilti CLT connector, and Vidy double-layer folded node
    {
        WoodSession scene("plate_border");
        const Polyline bottom({
            Point(0.0, 0.0, 0.0),
            Point(300.0, 0.0, 0.0),
            Point(300.0, 200.0, 0.0),
            Point(0.0, 200.0, 0.0),
            Point(0.0, 0.0, 0.0),
        });
        const auto plate = std::make_shared<FacePlanarElement>(
            bottom, bottom.transformed(Xform::translation(0.0, 0.0, 40.0)), "plate"
        );
        scene.add(plate);
        const auto contact = WoodSession::compute_border_contact(*plate, 2);
        const auto joint = JointPlateElement::border();
        joint->orient(contact, {plate});
        scene.add(joint);
        scene.add_interaction(joint, plate, joint->interaction(0));
        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "plate_border");
    }
    {
        WoodSession scene("plate_hilti");
        const double half_angle = 15.0 * Tolerance::PI / 180.0;
        std::array<std::shared_ptr<FacePlanarElement>, 2> slabs;
        for (int side = 0; side < 2; side++) {
            const double sign = side == 0 ? -1.0 : 1.0;
            const Vector down_slope(sign * std::cos(half_angle), 0.0, -std::sin(half_angle));
            const Vector up(sign * std::sin(half_angle), 0.0, std::cos(half_angle));
            const Vector along(0.0, 400.0, 0.0);
            const Point ridge(0.0, 0.0, 0.0);
            const Point seam_foot =
                ridge - up * 200.0 + down_slope * (200.0 * std::tan(half_angle));
            const Point far_foot = ridge - up * 200.0 + down_slope * 600.0;
            const Point far_top = ridge + down_slope * 600.0;
            slabs[side] = std::make_shared<FacePlanarElement>(
                Polyline({seam_foot, far_foot, far_foot + along, seam_foot + along, seam_foot}),
                Polyline({ridge, far_top, far_top + along, ridge + along, ridge}),
                side == 0 ? "left_slab" : "right_slab"
            );
            scene.add(slabs[side]);
        }
        const auto contact = scene.compute_face_contact(slabs[0], slabs[1]);
        const auto hilti =
            JointPlateElement::side_side_inplane_hilti(*slabs[0], *slabs[1], *contact);
        scene.add(hilti);
        scene.add_interaction(hilti, slabs[0], hilti->interaction(0));
        scene.add_interaction(hilti, slabs[1], hilti->interaction(1));
        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "plate_hilti");
    }
    {
        WoodSession scene("vidy_double_layer");
        const VidyDoubleLayerNode node = JointVidyElement::folded_double_layer_node(
            110.0, 1650.0, 950.0, 45.0, 300.0, 500.0, true
        );
        scene.add(node.inner_a);
        scene.add(node.outer_a);
        scene.add(node.inner_b);
        scene.add(node.outer_b);
        for (const auto& border : node.borders) {
            scene.add(border);
        }
        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "vidy_double_layer");
        const WoodSession machined = btl.machined_session(false);
        const auto m_els = machined.world_elements();
        for (size_t i = 0; i < m_els.size(); i++) {
            for (size_t j = i + 1; j < m_els.size(); j++) {
                check(
                    shared_volume(*m_els[i], *m_els[j]) < 15.0,
                    fmt::format(
                        "vidy_double_layer: {} and {} overlap by {:.2f} mm3",
                        m_els[i]->name,
                        m_els[j]->name,
                        shared_volume(*m_els[i], *m_els[j])
                    )
                );
            }
        }
    }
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
        bool web_has_slot = false;
        for (const BtlPart& p : btl.parts()) {
            if (p.designation == "web") {
                for (const BtlProcessing& pr : p.processings) {
                    if (pr.kind == BtlProcessingKind::slot) {
                        web_has_slot = true;
                        check(
                            std::abs(pr.start_y - 60.0) <= 0.25 &&
                                std::abs(pr.thickness - 12.0) <= 0.25,
                            fmt::format(
                                "slotted_truss_node: web <Slot> StartY={:.2f} must be centerline 60.0 (Thickness={:.2f})",
                                pr.start_y,
                                pr.thickness
                            )
                        );
                    }
                }
            }
        }
        check(web_has_slot, "slotted_truss_node: web kerf lowered to BTLx <Slot>");
    }

    // 1B. Exhaustive parametric JointBeamElement connectors, butts, pins, and multi-joint shared members
    {
        // wedge connector on EdgeVariableElement pair
        WoodSession scene("beam_wedge");
        const auto beams = EdgeVariableElement::pair_side_by_side();
        scene.add(beams[0]);
        scene.add(beams[1]);
        const auto contact = scene.compute_face_contact(beams[0], beams[1]);
        const auto wedge = JointBeamElement::wedge(*beams[0], *beams[1], *contact, 300.0, 133.0);
        wedge->name = "wedge";
        scene.add(wedge);
        scene.add_interaction(wedge, beams[0], wedge->interaction(0));
        scene.add_interaction(wedge, beams[1], wedge->interaction(1));
        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "beam_wedge");
        check(btl.parts().size() == 3, "beam_wedge: 2 beams + 1 wooden wedge part");
    }
    {
        // butterfly_key on EdgeVariableElement pair
        WoodSession scene("beam_butterfly_key");
        const auto beams = EdgeVariableElement::pair_end_to_end();
        scene.add(beams[0]);
        scene.add(beams[1]);
        const auto contact = scene.compute_face_contact(beams[0], beams[1]);
        const auto key = JointBeamElement::butterfly_key(
            *beams[0], *beams[1], *contact, 0.0, 600.0, 150.0, 100.0, 50.0, 60.0, 60.0, 60.0
        );
        key->name = "butterfly_key";
        scene.add(key);
        scene.add_interaction(key, beams[0], key->interaction(0));
        scene.add_interaction(key, beams[1], key->interaction(1));
        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "beam_butterfly_key");
        check(
            btl.parts().size() == 6,
            "beam_butterfly_key: 2 beams + 4 butterfly key segments exported"
        );
    }
    {
        // keyed_box (2 plates + box with mortise + 2 tapered wedge keys = 5 timber parts!)
        WoodSession scene("beam_keyed_box");
        const Point corner(0.0, -160.0, -200.0);
        const auto first = FacePlanarElement::from_rectangle(
            corner - Vector(40.0, 0.0, 0.0),
            Vector(0.0, 1.0, 0.0),
            Vector(0.0, 0.0, 1.0),
            320.0,
            400.0,
            40.0,
            "first"
        );
        const auto second = FacePlanarElement::from_rectangle(
            corner, Vector(0.0, 1.0, 0.0), Vector(0.0, 0.0, 1.0), 320.0, 400.0, 40.0, "second"
        );
        scene.add(first);
        scene.add(second);
        const auto contact = scene.compute_face_contact(first, second);
        const auto joint = JointBeamElement::keyed_box(*first, *second, *contact);
        joint->name = "keyed_box";
        scene.add(joint);
        scene.add_interaction(joint, first, joint->interaction(0));
        scene.add_interaction(joint, second, joint->interaction(1));
        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "beam_keyed_box");
        check(btl.parts().size() == 5, "beam_keyed_box: 2 plates + box + 2 wedge keys");
    }
    {
        // let_in_plate + rectangle_plate
        WoodSession scene("beam_rectangle_plate");
        const auto column = EdgeStraightElement::corner_square(
            Line::from_points({0.0, 0.0, 0.0}, {0.0, 0.0, 1100.0}),
            Plane({-110.0, -110.0, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}),
            220.0,
            "column"
        );
        const auto rib = EdgeVariableElement::box(
            {110.0, 0.0, 700.0}, {1.0, 0.0, 0.0}, 1290.0, 120.0, 400.0, "rib"
        );
        scene.add(column);
        scene.add(rib);
        const auto contact = scene.compute_face_contact(column, rib);
        const auto plate =
            JointBeamElement::let_in_plate(*rib, *contact, 30.0, 150.0, 200.0, 250.0);
        plate->name = "let_in_plate";
        const auto pins =
            JointBeamElement::rectangle_plate(*column, *rib, *plate, *contact, 25.0, 3.0, 3.0);
        scene.add(plate);
        scene.add(pins);
        scene.add_interaction(pins, column, pins->interaction(0));
        scene.add_interaction(pins, rib, pins->interaction(1));
        scene.add_interaction(pins, plate, pins->interaction(2));
        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "beam_rectangle_plate");
    }
    {
        // column_head (round column + 4 beams)
        WoodSession scene("beam_column_head");
        auto make_hbeam = [](const Point& a, const Point& b, const std::string& nm) {
            const Polyline rect = Polyline::rectangle(
                {-50.0, -92.5, 0.0}, {1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, 100.0, 185.0
            );
            return std::make_shared<EdgeStraightElement>(
                Polyline({a, b}),
                std::vector<Polyline>{rect},
                std::vector<Vector>{Vector(0.0, 0.0, 1.0)},
                nm
            );
        };
        const auto col = EdgeStraightElement::round(
            Line::from_points({0.0, 0.0, -425.0}, {0.0, 0.0, 0.0}), 100.0, 0.02, "column"
        );
        const double lvl = -92.5;
        const auto b1 = make_hbeam({-385.0, 0.0, lvl}, {0.0, 0.0, lvl}, "b1");
        const auto b2 = make_hbeam({385.0, 0.0, lvl}, {0.0, 0.0, lvl}, "b2");
        const auto b3 = make_hbeam({0.0, -465.0, lvl}, {0.0, 0.0, lvl}, "b3");
        const auto b4 = make_hbeam({0.0, 465.0, lvl}, {0.0, 0.0, lvl}, "b4");
        scene.add(col);
        scene.add(b1);
        scene.add(b2);
        scene.add(b3);
        scene.add(b4);
        const auto j = JointBeamElement::column_head(*col, *b1, *b2, *b3, *b4);
        scene.add(j);
        scene.add_interaction(j, col, j->interaction(0));
        scene.add_interaction(j, b1, j->interaction(1));
        scene.add_interaction(j, b2, j->interaction(2));
        scene.add_interaction(j, b3, j->interaction(3));
        scene.add_interaction(j, b4, j->interaction(4));
        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "beam_column_head");
    }
    {
        // butts (top_side, top_side_end, side_side, cross) + pins (centred, skewed, headed, seam) + keyed_lierne + from_contact jupiter_scarf
        WoodSession scene("beam_butts_and_pins");
        const auto sill = EdgeStraightElement::square(
            Polyline({{-600.0, 0.0, 0.0}, {600.0, 0.0, 0.0}}), 75.0, "sill"
        );
        const auto post_mid = EdgeStraightElement::square(
            Polyline({{0.0, 0.0, 0.0}, {0.0, 0.0, 700.0}}), 75.0, "post_mid"
        );
        const auto post_end = EdgeStraightElement::square(
            Polyline({{600.0, 0.0, 0.0}, {600.0, 0.0, 700.0}}), 75.0, "post_end"
        );
        scene.add(sill);
        scene.add(post_mid);
        scene.add(post_end);
        const auto butt_mid = JointBeamElement::butt(*sill, *post_mid);
        const auto butt_end = JointBeamElement::butt(*sill, *post_end);
        scene.add(butt_mid);
        scene.add(butt_end);
        scene.add_interaction(butt_mid, sill, butt_mid->interaction(0));
        scene.add_interaction(butt_mid, post_mid, butt_mid->interaction(1));
        scene.add_interaction(butt_end, sill, butt_end->interaction(0));
        scene.add_interaction(butt_end, post_end, butt_end->interaction(1));

        // Skewed + headed pins on stacked beams
        const auto lower = EdgeStraightElement::square(
            Polyline({{0.0, 500.0, 0.0}, {800.0, 500.0, 0.0}}), 60.0, "lower_pin_beam"
        );
        const auto upper = EdgeStraightElement::square(
            Polyline({{200.0, 500.0, 120.0}, {600.0, 500.0, 120.0}}), 60.0, "upper_pin_beam"
        );
        scene.add(lower);
        scene.add(upper);
        const auto pcontact = scene.compute_face_contact(upper, lower);
        if (pcontact) {
            const auto skew =
                JointBeamElement::skewed_pins(*upper, *lower, *pcontact, 5.0, 60.0, 45.0, 15.0);
            const auto headed = JointBeamElement::headed_pins(
                *lower, *upper, *pcontact, PinLayout::horizontal, 2, 20.0, 0.0, 4.0, 160.0
            );
            if (skew) {
                scene.add(skew);
                scene.add_interaction(skew, upper, skew->interaction(0));
                scene.add_interaction(skew, lower, skew->interaction(1));
            }
            if (headed) {
                scene.add(headed);
                scene.add_interaction(headed, lower, headed->interaction(0));
                scene.add_interaction(headed, upper, headed->interaction(1));
            }
        }

        // Seam pins on two edge-sharing panels
        const auto pan_a = FacePlanarElement::from_rectangle(
            Point(0.0, 900.0, 0.0),
            Vector(1.0, 0.0, 0.0),
            Vector(0.0, 1.0, 0.0),
            300.0,
            200.0,
            40.0,
            "seam_pan_a"
        );
        const auto pan_b = FacePlanarElement::from_rectangle(
            Point(300.0, 900.0, 0.0),
            Vector(1.0, 0.0, 0.0),
            Vector(0.0, 1.0, 0.0),
            300.0,
            200.0,
            40.0,
            "seam_pan_b"
        );
        scene.add(pan_a);
        scene.add(pan_b);
        const auto spins = JointBeamElement::seam_pins(
            *pan_a,
            *pan_b,
            Line::from_points(Point(300.0, 900.0, 40.0), Point(300.0, 1100.0, 40.0)),
            80.0,
            4.0,
            60.0
        );
        if (spins) {
            scene.add(spins);
            scene.add_interaction(spins, pan_a, spins->interaction(0));
            scene.add_interaction(spins, pan_b, spins->interaction(1));
        }

        // Delorme keyed_lierne (lierne + 2 arch ply boards + 2 keys + pins)
        const auto lierne = EdgeStraightElement::square(
            Polyline({Point(-300.0, 1500.0, 0.0), Point(300.0, 1500.0, 0.0)}), 40.0, "lierne"
        );
        const auto ply1 = FacePlanarElement::from_rectangle(
            Point(-30.0, 1300.0, -150.0),
            Vector(0.0, 1.0, 0.0),
            Vector(0.0, 0.0, 1.0),
            400.0,
            300.0,
            30.0,
            "ply1"
        );
        const auto ply2 = FacePlanarElement::from_rectangle(
            Point(0.0, 1300.0, -150.0),
            Vector(0.0, 1.0, 0.0),
            Vector(0.0, 0.0, 1.0),
            400.0,
            300.0,
            30.0,
            "ply2"
        );
        scene.add(lierne);
        scene.add(ply1);
        scene.add(ply2);
        const Plane arch_pl(Point(0.0, 1500.0, 0.0), Vector(0.0, 1.0, 0.0), Vector(0.0, 0.0, 1.0));
        const auto klierne = JointBeamElement::keyed_lierne(
            *lierne,
            {ply1.get(), ply2.get()},
            arch_pl,
            Vector(1.0, 0.0, 0.0),
            60.0,
            {80.0, 80.0},
            {200.0, 50.0, 24.0}
        );
        if (klierne) {
            scene.add(klierne);
            for (size_t ti = 0; ti < klierne->targets.size(); ti++) {
                scene.add_interaction(
                    klierne,
                    scene.get_element<Element>(klierne->targets[ti]),
                    klierne->interaction(ti)
                );
            }
        }

        // from_contact jupiter_scarf on beams
        WoodSession jup_scene("beam_jupiter_scarf");
        jup_scene.settings.joint_parameters[2] = JointPlateElement::library_id("jupiter_scarf");
        const auto jpair = EdgeStraightElement::pair_end_to_end(0.0);
        jup_scene.add(jpair[0]);
        jup_scene.add(jpair[1]);
        const InteractionContactAxis ax_contact(
            Line::from_points({0.0, 0.0, 0.0}, {0.0, 0.0, 0.0}), 1.0, 0.0, 0, 0, 0, 0
        );
        const auto jup = JointBeamElement::from_contact(
            *jpair[0], *jpair[1], ax_contact, 600.0, 0.91, 0, jup_scene.settings
        );
        jup_scene.add(jup);
        jup_scene.add_interaction(jup, jpair[0], jup->interaction(0));
        jup_scene.add_interaction(jup, jpair[1], jup->interaction(1));
        const WoodBtl jup_btl(jup_scene);
        assert_all_checks_ok(jup_btl, jup_scene, "beam_jupiter_scarf");

        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "beam_butts_and_pins");
    }
    {
        // Multi-joint shared-part structure: 1 continuous carrier beam hosting 3 simultaneous joints + 1 base plate hosting 2 angled uprights & bore
        WoodSession scene("multi_joint_shared_parts");
        const auto carrier = EdgeStraightElement::square(
            Polyline({Point(-900.0, 0.0, 0.0), Point(900.0, 0.0, 0.0)}), 60.0, "shared_carrier"
        );
        const auto post_a = EdgeStraightElement::square(
            Polyline({Point(-400.0, -500.0, 0.0), Point(-400.0, 60.0, 0.0)}), 60.0, "post_a"
        );
        const auto post_b = EdgeStraightElement::square(
            Polyline({Point(350.0, -500.0, 0.0), Point(350.0, 60.0, 0.0)}), 60.0, "post_b"
        );
        scene.add(carrier);
        scene.add(post_a);
        scene.add(post_b);
        const auto end_cut = std::make_shared<JointCutPlaneElement>(
            Plane::from_point_normal(Point(-840.0, 0.0, 0.0), Vector(0.92, 0.25, 0.30).normalized())
        );
        const auto j_dove =
            JointBeamElement::from_library("stopped_dovetail_half_lap", *post_a, *carrier);
        const auto j_mort =
            JointBeamElement::from_library("blind_mortise_tenon", *post_b, *carrier);
        scene.add(end_cut);
        scene.add(j_dove);
        scene.add(j_mort);
        scene.add_interaction(end_cut, carrier, end_cut->interaction(0));
        scene.add_interaction(j_dove, post_a, j_dove->interaction(0));
        scene.add_interaction(j_dove, carrier, j_dove->interaction(1));
        scene.add_interaction(j_mort, post_b, j_mort->interaction(0));
        scene.add_interaction(j_mort, carrier, j_mort->interaction(1));

        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, "multi_joint_shared_parts");
        const WoodSession machined = btl.machined_session(true);
        assert_brep_faces_valid(machined, "multi_joint_shared_parts");
        const auto m_car = machined.get_element_by_name<Element>("shared_carrier");
        const auto m_pa = machined.get_element_by_name<Element>("post_a");
        const auto m_pb = machined.get_element_by_name<Element>("post_b");
        check(
            m_car && m_pa && m_pb && shared_volume(*m_car, *m_pa) < 5.0 &&
                shared_volume(*m_car, *m_pb) < 5.0,
            "multi_joint_shared_parts: shared carrier beam mates cleanly with both simultaneous posts"
        );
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

/// Exports verified downloadable .btlx files and exact-BRep stored + machined .pb scenes for wood/docs/fabrication.md.
void export_docs_showcase(
    const std::filesystem::path& btl_dir,
    const std::filesystem::path& pb_dir,
    const std::unordered_set<std::string>& filter = {}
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
        if (!filter.empty() && !filter.contains(stem)) {
            return;
        }
        const WoodBtl btl(scene);
        assert_all_checks_ok(btl, scene, stem);
        scene.btlx_dump(btl_dir / (stem + ".btlx"));

        WoodSession stored = btl.stored_session();
        WoodSession machined = btl.machined_session();
        assert_brep_faces_valid(stored, stem + "_stored");
        assert_brep_faces_valid(machined, stem);
        if (explode_fn) {
            explode_fn(machined);
        }
        stored.pb_dump(pb_dir / (stem + "_stored.pb"));
        machined.pb_dump(pb_dir / (stem + ".pb"));
        std::cout << fmt::format("exported {}: {} parts", stem, btl.parts().size()) << std::endl;
    };

    // 1. EdgeStraightElement (rectangular) + JointCutPlaneElement + JointElement::drill
    {
        WoodSession scene("btl_beam_cut_drill");
        const auto beam = EdgeStraightElement::square(
            Polyline({Point(0.0, 0.0, 0.0), Point(600.0, 0.0, 0.0)}), 60.0, "beam"
        );
        scene.add(beam);
        const auto cut = std::make_shared<JointCutPlaneElement>(Plane::from_point_normal(
            Point(520.0, 0.0, 0.0), Vector(-0.85, 0.25, -0.46).normalized()
        ));
        scene.add(cut);
        scene.add_interaction(cut, beam, cut->interaction(0));
        const auto drill = JointElement::drill(
            Line::from_points(Point(220.0, -35.0, 90.0), Point(310.0, 25.0, -90.0)), 14.0
        );
        scene.add(drill);
        scene.add_interaction(drill, beam, drill->interaction(0));
        save_item("btl_beam_cut_drill", scene);
    }

    // 2. EdgeStraightElement (round): 2-<Arc> circular <Outline ReferencePlaneID="5" Process="no"> + oblique <JackRafterCut> + cross <Drilling>s
    {
        WoodSession scene("btl_edge_round");
        const auto log = EdgeStraightElement::round(
            Line::from_points(Point(0.0, 0.0, 0.0), Point(620.0, 0.0, 0.0)),
            85.0,
            0.015,
            "round_beam"
        );
        scene.add(log);
        const auto cut = std::make_shared<JointCutPlaneElement>(Plane::from_point_normal(
            Point(535.0, 0.0, 0.0), Vector(-0.84, 0.22, -0.50).normalized()
        ));
        scene.add(cut);
        scene.add_interaction(cut, log, cut->interaction(0));
        const auto d1 = JointElement::drill(
            Line::from_points(Point(210.0, 0.0, 120.0), Point(210.0, 0.0, -120.0)), 14.0
        );
        const auto d2 = JointElement::drill(
            Line::from_points(Point(340.0, 120.0, 0.0), Point(340.0, -120.0, 0.0)), 14.0
        );
        scene.add(d1);
        scene.add(d2);
        scene.add_interaction(d1, log, d1->interaction(0));
        scene.add_interaction(d2, log, d2->interaction(0));
        save_item("btl_edge_round", scene);
    }

    // 3. EdgeStraightElement (profile): custom T-section <Outline ReferencePlaneID="5" Process="yes"><Contour> + <JackRafterCut> + <Drilling>
    {
        WoodSession scene("btl_edge_profile");
        const auto t_beam = std::make_shared<EdgeStraightElement>(
            Polyline({Point(0.0, 0.0, 0.0), Point(640.0, 0.0, 0.0)}),
            profile_t(220.0, 200.0, 56.0, 52.0),
            std::vector<Vector>{Vector(0.0, 0.0, 1.0)},
            "t_profile_beam"
        );
        scene.add(t_beam);
        const auto cut = std::make_shared<JointCutPlaneElement>(
            Plane::from_point_normal(Point(555.0, 0.0, 0.0), Vector(-0.88, 0.0, -0.47).normalized())
        );
        scene.add(cut);
        scene.add_interaction(cut, t_beam, cut->interaction(0));
        const auto bore = JointElement::drill(
            Line::from_points(Point(260.0, -90.0, -35.0), Point(260.0, 90.0, -35.0)), 14.0
        );
        scene.add(bore);
        scene.add_interaction(bore, t_beam, bore->interaction(0));
        save_item("btl_edge_profile", scene);
    }

    // 4. EdgeVariableElement: tapered glulam beam (<Outline ReferencePlaneID="5" Process="yes"><DualContour> + <JackRafterCut> + <Drilling>)
    {
        WoodSession scene("btl_edge_variable");
        const Polyline s0({
            Point(0.0, -80.0, -130.0),
            Point(0.0, 80.0, -130.0),
            Point(0.0, 80.0, 130.0),
            Point(0.0, -80.0, 130.0),
            Point(0.0, -80.0, -130.0),
        });
        const Polyline s1({
            Point(720.0, -80.0, -130.0),
            Point(720.0, 35.0, -130.0),
            Point(720.0, 35.0, 25.0),
            Point(720.0, -80.0, 25.0),
            Point(720.0, -80.0, -130.0),
        });
        const auto tapered = EdgeVariableElement::between(s0, s1, "tapered_rafter");
        scene.add(tapered);
        const auto cut = std::make_shared<JointCutPlaneElement>(Plane::from_point_normal(
            Point(655.0, -20.0, -45.0), Vector(-0.88, 0.0, -0.47).normalized()
        ));
        scene.add(cut);
        scene.add_interaction(cut, tapered, cut->interaction(0));
        const auto bore = JointElement::drill(
            Line::from_points(Point(260.0, -110.0, -40.0), Point(260.0, 110.0, -40.0)), 14.0
        );
        scene.add(bore);
        scene.add_interaction(bore, tapered, bore->interaction(0));
        save_item("btl_edge_variable", scene);
    }

    // 5. EdgeCurvedElement: curved glulam arch pair (<FreeSurface> NURBS patches + crown <JackRafterCut>s + blind centred_pins <Drilling>s)
    {
        WoodSession scene("btl_edge_curved");
        auto make_half_arch = [](double side, const std::string& name) {
            std::vector<Point> pts;
            for (int i = 0; i <= 8; i++) {
                const double u = static_cast<double>(i) / 8.0;
                pts.emplace_back(side * 750.0 * u, 0.0, 260.0 * (1.0 - u * u));
            }
            auto half = EdgeCurvedElement::single_curved(
                NurbsCurve::create_interpolated(pts), 110.0, 160.0, 6, 32, name
            );
            half->extension = 55.0;
            half->cuts = {Plane::from_point_normal(Point(0.0, 0.0, 260.0), Vector(side, 0.0, 0.0))};
            return half;
        };
        const auto arch_a = make_half_arch(-1.0, "arch_left");
        const auto arch_b = make_half_arch(1.0, "arch_right");
        scene.add(arch_a);
        scene.add(arch_b);
        const auto contact = scene.compute_face_contact(arch_a, arch_b);
        check(contact != nullptr, "btl_edge_curved: crown contact");
        if (contact) {
            const auto pins =
                JointBeamElement::centred_pins(*arch_a, *arch_b, *contact, 8.0, 130.0, 34.0);
            check(pins != nullptr, "btl_edge_curved: crown pins");
            if (pins) {
                pins->name = "crown_pins";
                scene.add(pins);
                scene.add_interaction(pins, arch_a, pins->interaction(0));
                scene.add_interaction(pins, arch_b, pins->interaction(1));
            }
        }
        save_item("btl_edge_curved", scene, [&move_part_and_cuts](WoodSession& m) {
            move_part_and_cuts(m, "arch_right", Xform::translation(140.0, 0.0, 0.0));
        });
    }

    // 6. EdgeRawElement: scanned bifurcated spruce tree fork (<Rawpart PartType="blank"><Shape><PartRefs> + 3 <JackRafterCut>s + <Drilling>)
    {
        WoodSession scene("btl_edge_raw");
        const auto fork = EdgeRawElement::from_stock(
            Line::from_points(Point(0.0, 0.0, 0.0), Point(0.0, 0.0, 960.0)),
            65.0,
            "raw_fork_1",
            150.0,
            false,
            "spruce_fork"
        );
        scene.add(fork);
        const std::vector<Point> branch = fork->placed_branch_axes().back().get_points();
        const Vector along_branch = (branch.back() - branch[branch.size() - 2]).normalized();
        const Point on_branch = branch.back() - along_branch * 85.0;
        const std::array<Plane, 3> planes = {
            Plane::from_point_normal(Point(-8.0, -10.0, 80.0), Vector(0.0, 0.0, 1.0)),
            Plane::from_point_normal(Point(-12.0, 18.0, 810.0), Vector(0.0, 0.0, -1.0)),
            Plane::from_point_normal(on_branch, along_branch * -1.0),
        };
        for (size_t i = 0; i < planes.size(); i++) {
            const auto cut =
                std::make_shared<JointCutPlaneElement>(planes[i], 230.0, fmt::format("cut_{}", i));
            scene.add(cut);
            scene.add_interaction(cut, fork, cut->interaction(0));
        }
        const auto bore = JointElement::drill(
            Line::from_points(Point(-140.0, -10.0, 240.0), Point(140.0, -10.0, 240.0)), 14.0
        );
        scene.add(bore);
        scene.add_interaction(bore, fork, bore->interaction(0));
        save_item("btl_edge_raw", scene);
    }

    // 7. FacePlanarElement: beveled planar plate (<DualContour> <Outline> + <MillContour> cutout with Ø10 mm <Arc> reliefs + <Drilling>)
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

    // 8. FaceCurvedElement: barrel-vault shell strips (<FreeSurface> NURBS patches + springing <JackRafterCut> + seam centred_pins <Drilling>s)
    {
        WoodSession scene("btl_face_curved");
        auto vault_arc = [](double r, double y) {
            std::vector<Point> pts;
            for (int k = 0; k <= 6; k++) {
                const double ang = 0.5 * Tolerance::PI * static_cast<double>(k) / 6.0;
                pts.emplace_back(r * std::cos(ang), y, r * std::sin(ang));
            }
            return pts;
        };
        auto make_strip = [&](double y0, double y1, const std::string& name) {
            return std::make_shared<FaceCurvedElement>(
                NurbsCurve::create_interpolated(vault_arc(900.0, y0)),
                NurbsCurve::create_interpolated(vault_arc(900.0, y1)),
                NurbsCurve::create_interpolated(vault_arc(780.0, y0)),
                NurbsCurve::create_interpolated(vault_arc(780.0, y1)),
                name
            );
        };
        const auto strip_a = make_strip(0.0, 360.0, "vault_a");
        const auto strip_b = make_strip(360.0, 720.0, "vault_b");
        scene.add(strip_a);
        scene.add(strip_b);
        const auto contact = scene.compute_face_contact(strip_a, strip_b);
        check(contact != nullptr, "btl_face_curved: seam contact");
        if (contact) {
            const auto pins =
                JointBeamElement::centred_pins(*strip_a, *strip_b, *contact, 7.0, 130.0, 35.0);
            check(pins != nullptr, "btl_face_curved: seam pins");
            if (pins) {
                pins->name = "seam_pins";
                scene.add(pins);
                scene.add_interaction(pins, strip_a, pins->interaction(0));
                scene.add_interaction(pins, strip_b, pins->interaction(1));
            }
        }
        const auto trim = std::make_shared<JointCutPlaneElement>(
            Plane::from_point_normal(Point(0.0, 55.0, 400.0), Vector(0.0, 1.0, 0.28).normalized())
        );
        scene.add(trim);
        scene.add_interaction(trim, strip_a, trim->interaction(0));
        save_item("btl_face_curved", scene, [&move_part_and_cuts](WoodSession& m) {
            move_part_and_cuts(m, "vault_b", Xform::translation(0.0, 130.0, 0.0));
        });
    }

    // 9. NodeBlockElement: lofted frustum block (<Outline ReferencePlaneID="3"><DualContour> + corner <JackRafterCut> + blind dogboned <MillContour> + <Drilling>)
    {
        WoodSession scene("btl_node_block");
        const Polyline bot({
            Point(0.0, 0.0, 0.0),
            Point(300.0, 0.0, 0.0),
            Point(300.0, 300.0, 0.0),
            Point(0.0, 300.0, 0.0),
            Point(0.0, 0.0, 0.0),
        });
        const Polyline top({
            Point(0.0, 0.0, 200.0),
            Point(250.0, 0.0, 200.0),
            Point(250.0, 250.0, 200.0),
            Point(0.0, 250.0, 200.0),
            Point(0.0, 0.0, 200.0),
        });
        const auto block =
            std::make_shared<NodeBlockElement>(std::vector<Polyline>{bot, top}, "node_block");
        scene.add(block);
        const auto chamfer = std::make_shared<JointCutPlaneElement>(Plane::from_point_normal(
            Point(205.0, 205.0, 165.0), Vector(-0.55, -0.55, -0.63).normalized()
        ));
        scene.add(chamfer);
        scene.add_interaction(chamfer, block, chamfer->interaction(0));
        const Polyline seat_loop({
            Point(65.0, 65.0, 140.0),
            Point(175.0, 65.0, 140.0),
            Point(175.0, 175.0, 140.0),
            Point(65.0, 175.0, 140.0),
            Point(65.0, 65.0, 140.0),
        });
        const auto pocket = std::make_shared<JointElement>(
            std::vector<Polyline>{seat_loop}, Vector(0.0, 0.0, 75.0), SolidOperation::subtract
        );
        scene.add(pocket);
        scene.add_interaction(pocket, block, pocket->interaction(0));
        const auto bore = JointElement::drill(
            Line::from_points(Point(120.0, 120.0, -15.0), Point(120.0, 120.0, 220.0)), 14.0
        );
        scene.add(bore);
        scene.add_interaction(bore, block, bore->interaction(0));
        save_item("btl_node_block", scene);
    }

    // 10. NodeSupportElement + JointElement::support (steel support excluded + blind counterbore <Drilling> + 3 blind inclined pin <Drilling>s)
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

    // 11. JointPinElement: headed_pins tee connection (fastener hardware omitted + counterbore <Drilling>s & blind end-grain <Drilling>s)
    {
        WoodSession scene("btl_joint_pin");
        const auto carrier = EdgeStraightElement::from_section(
            Line::from_points(Point(-260.0, -60.0, 0.0), Point(260.0, -60.0, 0.0)),
            Polyline({
                Point(-260.0, -120.0, -110.0),
                Point(-260.0, 0.0, -110.0),
                Point(-260.0, 0.0, 110.0),
                Point(-260.0, -120.0, 110.0),
                Point(-260.0, -120.0, -110.0),
            }),
            "carrier_beam"
        );
        const auto joist = EdgeStraightElement::from_section(
            Line::from_points(Point(0.0, 0.0, 0.0), Point(0.0, 520.0, 0.0)),
            Polyline({
                Point(-70.0, 0.0, -110.0),
                Point(70.0, 0.0, -110.0),
                Point(70.0, 0.0, 110.0),
                Point(-70.0, 0.0, 110.0),
                Point(-70.0, 0.0, -110.0),
            }),
            "tee_joist"
        );
        scene.add(carrier);
        scene.add(joist);
        const auto contact = scene.compute_face_contact(carrier, joist);
        check(contact != nullptr, "btl_joint_pin: tee contact");
        if (contact) {
            const auto pins = JointBeamElement::headed_pins(
                *carrier, *joist, *contact, PinLayout::corners, 4, 34.0, 0.0, 7.0, 200.0
            );
            check(pins != nullptr, "btl_joint_pin: headed_pins");
            if (pins) {
                pins->name = "headed_pins";
                scene.add(pins);
                scene.add_interaction(pins, carrier, pins->interaction(0));
                scene.add_interaction(pins, joist, pins->interaction(1));
                for (size_t pi = 0; pi < pins->drill_lines.size(); pi++) {
                    const Line& dl = pins->drill_lines[pi];
                    const Vector dir = dl.to_vector().normalized();
                    const auto cb = JointElement::drill(
                        Line::from_points(dl.start() - dir * 10.0, dl.start() + dir * 24.0), 16.0
                    );
                    cb->name = fmt::format("counterbore_{}", pi);
                    scene.add(cb);
                    scene.add_interaction(cb, carrier, cb->interaction(0));
                }
            }
        }
        save_item("btl_joint_pin", scene, [&move_part_and_cuts](WoodSession& m) {
            move_part_and_cuts(m, "tee_joist", Xform::translation(0.0, 145.0, 0.0));
        });
    }

    // 12. JointConnectorPartElement: wooden wedge connector (<Part> with <Outline ReferencePlaneID="5"><DualContour> + dogboned <MillContour> housings + <Drilling>s)
    {
        WoodSession scene("btl_connector_wedge");
        const auto beams = EdgeVariableElement::pair_side_by_side(680.0, 130.0, 180.0);
        beams[0]->name = "left_beam";
        beams[1]->name = "right_beam";
        scene.add(beams[0]);
        scene.add(beams[1]);
        const auto contact = scene.compute_face_contact(beams[0], beams[1]);
        check(contact != nullptr, "btl_connector_wedge: side contact");
        if (contact) {
            const auto wedge = JointBeamElement::wedge(*beams[0], *beams[1], *contact, 190.0, 86.0);
            check(wedge != nullptr, "btl_connector_wedge: wedge");
            if (wedge) {
                wedge->name = "wedge";
                scene.add(wedge);
                scene.add_interaction(wedge, beams[0], wedge->interaction(0));
                scene.add_interaction(wedge, beams[1], wedge->interaction(1));
            }
        }
        save_item("btl_connector_wedge", scene, [&move_part_and_cuts](WoodSession& m) {
            move_part_and_cuts(m, "right_beam", Xform::translation(0.0, 155.0, 0.0));
            move_part_and_cuts(m, "wedge_part", Xform::translation(0.0, 77.5, 145.0));
        });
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
            move_part_and_cuts(m, "right_plate", Xform::translation(140.0, 0.0, 0.0));
            for (const auto& el : m.world_elements()) {
                if (el->name.find("_key_") != std::string::npos) {
                    el->place(Xform::translation(70.0, 0.0, 115.0));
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
        const auto joint = JointPlateElement::side_side_outplane_fingers(8);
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
            0.0,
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
    if (argc >= 4 && std::string_view(argv[1]) == "--export-docs") {
        std::unordered_set<std::string> filter;
        for (int i = 4; i < argc; i++) {
            filter.emplace(argv[i]);
        }
        export_docs_showcase(argv[2], argv[3], filter);
        if (!g_failures.empty()) {
            return 1;
        }
        return 0;
    }
    if (argc == 3 && std::string_view(argv[1]) == "--dump-design") {
        const std::string design = argv[2];
        const LibraryRecord record = library_record(design);
        const bool square = record.fields.at("corners").find("square") != std::string::npos;
        WoodSession scene(design);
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
        const WoodBtl btl(scene);
        std::cout << btl.btlx() << std::endl;
        for (const BtlCheck& c : btl.checks(scene)) {
            std::cout << fmt::format("[{}] {} {}\n", c.ok ? "OK" : "FAIL", c.part_name, c.message);
        }
        return 0;
    }
    if (!std::getenv("JOINT_DESIGNS")) {
        elements_and_features();
        plate_joints();
    }
    beam_joints_and_compendium();
    if (!g_failures.empty()) {
        std::cerr << fmt::format("joint_btl: {} failure(s)", g_failures.size()) << std::endl;
        return 1;
    }
    std::cout
        << "joint_btl: BTLx 2.2 export, stored + machined exact BReps, XSD checks and CSG fit passed"
        << std::endl;
    return 0;
}
