#include "tests/template_checks.h"
#include "src/templates/vault/calgary_vault.h"
#include "src/templates/vault/surface_vault.h"

/// The assemblies of the vault template: every piece goes in without a clash, nothing locked, every solid closed.
int main() {

    // NURBS periodic C2 continuity on closed cylindrical/funnel/toroidal vaults and multi-patch sewn funnels
    const NurbsSurface funnel_surf = wood_vault::funnel_vault_surface(3400.0, 920.0, 2700.0);
    check(funnel_surf.is_periodic(0), "funnel vault surface: periodic C2 NURBS in u");
    const std::pair<double, double> f_du = funnel_surf.domain(0);
    const std::pair<double, double> f_dv = funnel_surf.domain(1);
    for (int j = 0; j <= 8; j++) {
        const double v = f_dv.first + (f_dv.second - f_dv.first) * (static_cast<double>(j) / 8.0);
        const Point p0 = funnel_surf.point_at(f_du.first, v);
        const Point p1 = funnel_surf.point_at(f_du.second, v);
        const Vector n0 = funnel_surf.normal_at(f_du.first, v).normalized();
        const Vector n1 = funnel_surf.normal_at(f_du.second, v).normalized();
        check(p0.distance(p1) < 1e-9 && n0.dot(n1) > 1.0 - 1e-12, "funnel vault surface: zero seam kink");
    }
    const NurbsSurface closed_torus = wood_vault::torus_vault_surface(3200.0, 1450.0, 1650.0, 360.0);
    check(closed_torus.is_periodic(0), "closed torus surface: periodic C2 NURBS in u");
    const std::vector<NurbsSurface> petals = wood_vault::sewn_funnel_surfaces(3400.0, 920.0, 2700.0, 480.0, 4);
    for (size_t k = 0; k < petals.size(); k++) {
        const NurbsSurface& sa = petals[k];
        const NurbsSurface& sb = petals[(k + 1) % petals.size()];
        const std::pair<double, double> ua = sa.domain(0);
        const std::pair<double, double> ub = sb.domain(0);
        const std::pair<double, double> va = sa.domain(1);
        for (int j = 0; j <= 8; j++) {
            const double v = va.first + (va.second - va.first) * (static_cast<double>(j) / 8.0);
            const Point pa = sa.point_at(ua.second, v);
            const Point pb = sb.point_at(ub.first, v);
            const Vector na = sa.normal_at(ua.second, v).normalized();
            const Vector nb = sb.normal_at(ub.first, v).normalized();
            check(pa.distance(pb) < 1e-9 && na.dot(nb) > 1.0 - 1e-12, "sewn funnel patches: exact C2 seam continuity");
        }
    }

    // NURBS and sewn multi-surface NGon vaults: planarized side joints, planar caps, shifted and bevelled facets
    wood_vault::SurfaceVaultGuide groin_guide = wood_vault::SurfaceVaultGuide::sewn_groin_vault();
    groin_guide.size_u = 1100.0;
    groin_guide.size_v = 1100.0;
    const wood_vault::SurfaceVault sewn_groin(groin_guide, "sewn_groin");
    check(sewn_groin.side_planarity() < 1e-6 && sewn_groin.cap_planarity() < 1e-6, "sewn groin vault: planar side joints and planar caps");
    check(!sewn_groin.get_contacts().empty(), "sewn groin vault: coplanar side-joint contacts across seams");
    check_template(sewn_groin, sewn_groin.elements().size());

    wood_vault::SurfaceVaultGuide shifted_guide = wood_vault::SurfaceVaultGuide::shifted_hex_vault();
    shifted_guide.size_u = 1100.0;
    shifted_guide.size_v = 800.0;
    const wood_vault::SurfaceVault shifted_hex(shifted_guide, "shifted_hex");
    check(shifted_hex.side_planarity() < 1e-6 && shifted_hex.cap_planarity() < 1e-6, "shifted hex vault: planar side joints and caps under tangential shift");
    check(!shifted_hex.get_contacts().empty(), "shifted hex vault: coplanar side-joint contacts");
    check_template(shifted_hex, shifted_hex.elements().size());

    wood_vault::SurfaceVaultGuide bevel_guide = wood_vault::SurfaceVaultGuide::bevelled_hex_dome();
    bevel_guide.size_u = 1100.0;
    bevel_guide.size_v = 950.0;
    const wood_vault::SurfaceVault bevelled_hex(bevel_guide, "bevelled_hex");
    check(bevelled_hex.side_planarity() < 1e-6 && bevelled_hex.cap_planarity() < 1e-6, "bevelled hex dome: planar bevelled side joints and caps");
    check(!bevelled_hex.get_contacts().empty(), "bevelled hex dome: coplanar bevelled contacts");
    check_template(bevelled_hex, bevelled_hex.elements().size());

    // Popescu (2017) knit-course increase/decrease funnel with half-brick running-bond equalization
    const wood_vault::SurfaceVault full_funnel(wood_vault::SurfaceVaultGuide::courses_funnel_vault(), "courses_funnel_full");
    check(full_funnel.side_planarity() < 1e-6 && full_funnel.cap_planarity() < 1e-6, "courses funnel: planar meridian head and bed joints");
    const std::pair<std::vector<Point>, std::vector<std::vector<size_t>>> funnel_mid =
        wood_vault::surface_vault_mesh(wood_vault::SurfaceVaultGuide::courses_funnel_vault()).to_vertices_and_faces();
    double min_funnel_edge = 1e30;
    for (const std::vector<size_t>& face : funnel_mid.second) {
        for (size_t k = 0; k < face.size(); k++) {
            min_funnel_edge = std::min(min_funnel_edge, funnel_mid.first[face[k]].distance(funnel_mid.first[face[(k + 1) % face.size()]]));
        }
    }
    check(min_funnel_edge > 45.0, fmt::format("courses funnel: zero Vernier T-joint slivers (min edge {:.2f} mm)", min_funnel_edge));
    wood_vault::SurfaceVaultGuide compact_funnel_guide = wood_vault::SurfaceVaultGuide::courses_funnel_vault();
    compact_funnel_guide.size_u = 850.0;
    compact_funnel_guide.size_v = 680.0;
    const wood_vault::SurfaceVault compact_funnel(compact_funnel_guide, "courses_funnel");
    check(compact_funnel.side_planarity() < 1e-6 && compact_funnel.cap_planarity() < 1e-6, "compact courses funnel: planar side and cap joints");
    check_template(compact_funnel, compact_funnel.elements().size());

    // Chalmers (Adiels, Ander & Williams, IASS 2017) constant-bed-height geodesic-coordinate NURBS brick vault
    wood_vault::SurfaceVaultGuide geod_surf_guide = wood_vault::SurfaceVaultGuide::geodesic_dome_vault();
    geod_surf_guide.size_u = 960.0;
    geod_surf_guide.size_v = 480.0;
    const wood_vault::SurfaceVault geodesic_dome(geod_surf_guide, "geodesic_dome");
    check(geodesic_dome.side_planarity() < 1e-6 && geodesic_dome.cap_planarity() < 1e-6, "geodesic dome: planar side and cap joints on orthogonal geodesic courses");
    check(!geodesic_dome.get_contacts().empty(), "geodesic dome: coplanar bed and head joint contacts");
    check_template(geodesic_dome, geodesic_dome.elements().size());

    // Calgary 2025 boundary-inclusive trivalent dual & variable-thickness chamfered blocks
    const wood_vault::CalgaryVault calgary_session(wood_vault::CalgaryVaultGuide::chamfered_blocks(), "calgary_chamfered_test");
    check(calgary_session.metrics().dual_faces >= 90 && calgary_session.metrics().support_blocks >= 4, "calgary dual shell: trivalent dual blocks and pier support cuts");
    check(calgary_session.metrics().min_thickness <= 105.0 && calgary_session.metrics().max_thickness >= 295.0, "calgary dual shell: Delaunay XY variable thickness 100..300 mm");
    check(calgary_session.metrics().chamfer_cuts >= 300 && calgary_session.metrics().side_planarity < 1e-6 && calgary_session.metrics().top_cap_planarity < 1e-6, "calgary dual shell: planar side interfaces, flat top caps, and trivalent chamfers");
    check(!calgary_session.get_contacts().empty(), "calgary dual shell: coplanar contacts");
    check_template(calgary_session, calgary_session.elements().size());

    std::cout << "vault_assembly: passed" << std::endl;
    return 0;
}
