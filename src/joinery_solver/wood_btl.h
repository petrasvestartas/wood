#pragma once

#include "pch.h"
#include "wood_brep_drill.h"

using namespace laika_cpp;

namespace wood_session {

class WoodSession;

/// How a timber part or joint can be fabricated on standard CNC machinery.
enum class Fabricability : int {
    three_axis = 0, // Vertical 2.5D milling, sawing and drilling in standard orthogonal setups.
    five_axis =
        1, // Compound-angle plane cuts, inclined bores, oblique macros or ruled DualContours.
    manual_chisel = 2, // Blind sharp undercuts or internal round posts flagged Recess="manual".
};

/// Name of a fabricability class: "three_axis", "five_axis" or "manual_chisel".
std::string_view to_string(Fabricability fabricability);

/// Export settings for BTLx (.btlx) and classic BTL V10.6 (.btl) output.
struct BtlOptions {
    std::string btlx_version = "2.2.0"; // Schema version ("2.1.0", "2.2.0" or "2.4.0").
    int btl_scale_unit = 1; // BTL 10.6 fixed-point decimal places (1 -> 0.1 mm, 2 -> 0.01 mm).
    double plate_tool_diameter =
        10.0; // Plate router diameter in mm; female dogbone radius = d/2 + relief_margin.
    double beam_tool_diameter =
        16.0; // Beam end-mill diameter in mm; female dogbone radius = d/2 + relief_margin.
    double relief_margin =
        0.1; // Extra clearance radius in mm over d/2 so a nominal cutter enters cleanly.
    double fit_clearance = 0.0; // Optional bearing clearance offset in mm.
    bool three_axis_plates =
        false; // True forces top-face RS 3 contours and dogbones on all concave seats.
    bool emit_markings =
        true; // Emit partner contact footprints (<Marking>) and member labels (<Text>).
    bool emit_x3d_shape = false; // Attach X3D <Shape> IndexedFaceSet mesh to every <Part>.
};

/// Which of the six boundary faces of a machining volume are bounded by remaining timber ("yes") vs open to air ("no").
struct BtlMachiningLimits {
    bool start = true;
    bool end = true;
    bool front = true;
    bool back = true;
    bool top = true;
    bool bottom = true;
};

/// A right-handed local coordinate frame in project or part coordinates: ReferencePoint, XVector and YVector.
struct BtlFrame {
    Point origin = Point(0.0, 0.0, 0.0);
    Vector x_axis = Vector(1.0, 0.0, 0.0);
    Vector y_axis = Vector(0.0, 1.0, 0.0);
    Vector z_axis =
        Vector(0.0, 0.0, 1.0); // Always x_axis x y_axis (outward normal on reference sides).
};

/// A user-defined reference plane (ID >= 100) expressed in a part's local PartRef coordinates.
struct BtlUserPlane {
    int id = 100;
    BtlFrame frame;
};

/// One line or circular arc segment in a BTL/BTLx contour, in the hosting ReferencePlane's coordinates.
struct BtlContourSegment {
    bool is_arc = false; // False for <Line>, true for 3-point <Arc>.
    Point end_point = Point(0.0, 0.0, 0.0);
    Point point_on_arc = Point(0.0, 0.0, 0.0); // Midpoint on the circular arc when is_arc is true.
    Point arc_center = Point(
        0.0, 0.0, 0.0
    ); // Analytic circle centre for exact BRep dogbone cylinder reconstruction.
    double arc_radius =
        0.0; // Analytic circle radius (> 0 for a baked corner-relief dogbone or round outline).
    bool is_relief_arc =
        false; // True when inserted as a female/housing dogbone or T-bone relief arc.
    double inclination = 0.0; // Segment inclination in degrees [-89.9, 89.9] for single contours.
    bool face_limited = true; // False when this segment opens out of the stock (destructible).
    std::string
        recess; // Empty, "automatic", "noPassOver", "passOverStart", "passOverEnd" or "passOverAll".
};

/// A simple 2D/3D contour (StartPoint followed by Line and Arc segments) in ReferencePlane coordinates.
struct BtlSimpleContour {
    Point start_point = Point(0.0, 0.0, 0.0);
    std::vector<BtlContourSegment> segments;
    std::vector<Point>
        sharp_ring; // Unrelieved sharp polygon corners (for exact ruled prism + cylindrical bore CSG).
};

/// Either a single extruded contour (depth + inclination) or a ruled DualContour (matched Principal + Associated loops).
struct BtlContourBody {
    bool is_dual = false;
    BtlSimpleContour principal;
    BtlSimpleContour
        associated; // Populated with the same segment count as principal when is_dual is true.
    double depth = 0.0;
    bool depth_bounded = true;
    double inclination = 0.0;
    bool face_limited_top = false;
    bool face_limited_bottom = true;
};

/// An outer part cross-section or plate perimeter (`<Outline ReferencePlaneID="1..6">`) with optional interior `<Apertures>`.
struct BtlOutline {
    int reference_plane_id = 3; // 1..6 (3 for plate top perimeter, 5 for beam end-grain profile).
    bool process =
        true; // "yes" when machined from rectangular stock, "no" for pre-shaped round/profile stock.
    BtlContourBody body;
    std::vector<BtlContourBody> apertures;
};

/// Processing kind in the unified BTLx / BTL 10.6 intermediate representation.
enum class BtlProcessingKind : int {
    jack_rafter_cut = 0,
    double_cut = 1,
    longitudinal_cut = 2,
    saw_cut = 3,
    slot = 4,
    drilling = 5,
    lap = 6,
    birds_mouth = 7,
    tenon = 8,
    mortise = 9,
    dovetail_tenon = 10,
    dovetail_mortise = 11,
    step_joint = 12,
    step_joint_notch = 13,
    simple_scarf = 14,
    scarf_joint = 15,
    pocket = 16,
    free_contour = 17,
    mill_contour = 18,
    saw_contour = 19,
    free_surface = 20,
    marking = 21,
    text = 22,
};

/// One parametric or contour machining operation on a part, anchored to ReferencePlaneID (1..6 or >= 100).
struct BtlProcessing {
    BtlProcessingKind kind = BtlProcessingKind::jack_rafter_cut;
    std::string name = "Cut";
    std::string
        group_name; // Non-empty groups related cuts of one joint into a BTLx <ProcessingGroup>.
    int process_id = 1;
    int reference_plane_id = 3;
    bool process = true;
    std::string
        recess; // Empty, "automatic", "manual", "exact", "directionLength", "directionWidth", "directionDiagonal".
    std::string tool_position = "left"; // "left", "center" or "right".
    bool orientation_start = true; // True -> "start", false -> "end".

    // Parametric coordinates and angles (mm and degrees, following the design2machine BTLx manual).
    double start_x = 0.0;
    double start_y = 0.0;
    double start_depth = 0.0;
    double angle = 90.0;
    double inclination = 90.0;
    double angle2 = 90.0;
    double inclination2 = 90.0;
    double slope = 0.0;
    double rotation = 90.0;
    double bevel = 0.0;
    double length = 0.0;
    double width = 0.0;
    double height = 0.0;
    double depth = 0.0;
    double thickness = 0.0;
    double diameter = 0.0;
    double step_depth = 0.0;
    double heel_depth = 0.0;
    double cone_angle = 15.0;
    double shape_radius = 0.0;
    double internal_angle = 90.0;
    double tilt_ref_side = 90.0;
    double tilt_end_side = 90.0;
    double tilt_opp_side = 90.0;
    double tilt_start_side = 90.0;
    double angle_ref_point = 90.0;
    double angle_opp_point = 90.0;
    bool depth_limited = true;
    bool start_limited = false;
    bool end_limited = false;
    bool length_limited_top = true;
    bool length_limited_bottom = true;
    bool counter_sink = false;
    std::string shape =
        "square"; // TenonShapeType / StepShapeType / ScarfShapeType / MarkingStyleType.
    std::string text_value;
    BtlMachiningLimits limits;
    bool has_limits = false;

    // Contour and freeform payloads.
    BtlContourBody contour;
    std::vector<BtlContourBody> apertures;
    NurbsSurface surface;
};

/// One placement instance of a part or rawpart in project coordinates.
struct BtlPlacement {
    std::string guid; // Braced "{XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}".
    int uid = 1; // Sequential positive integer UID for classic BTL 10.6.
    BtlFrame position;
};

/// One fabricatable timber member or wooden connector piece (`<Part>` / `[PART]`).
struct BtlPart {
    int single_member_number = 1;
    int order_number = 1;
    std::string designation;
    std::string annotation;
    std::string element_guid; // Source element GUID in WoodSession (first instance).
    std::string element_type; // Source wood element class name.
    bool is_plate = false;
    bool is_round = false;
    double round_radius = 0.0;
    double length = 0.0; // X extent in PartRef (mm).
    double height = 0.0; // Y extent in PartRef (mm).
    double width = 0.0; // Z extent in PartRef (mm).
    double start_offset = 0.0;
    double end_offset = 0.0;
    Vector grain_direction = Vector(1.0, 0.0, 0.0); // In PartRef.
    int reference_side = 3; // 1..4
    Fabricability fabricability = Fabricability::three_axis;
    std::vector<BtlPlacement> transformations; // Count == transformations.size().
    std::vector<BtlOutline> outlines;
    std::vector<BtlUserPlane> user_planes;
    std::vector<BtlProcessing> processings;
    Mesh shape_mesh; // In PartRef coordinates, for optional X3D <Shape> or raw blanks.
};

/// An unprocessed blank or nesting stock panel (`<Rawpart>` / `[RAWPART]`).
struct BtlRawPart {
    int single_member_number = 1000;
    std::string designation;
    std::string part_type = "blank"; // "nesting", "beam", "blank" or "package".
    double length = 0.0;
    double height = 0.0;
    double width = 0.0;
    BtlPlacement transformation;
    Mesh raw_mesh_local; // Closed stock mesh in Rawpart coordinates.
    std::vector<BtlPlacement> part_refs; // Referenced <Part> GUIDs/UIDs in Rawpart coordinates.
};

/// A prefabrication sub-assembly (`<Module>` / `[COMPOSITE]`).
struct BtlComposite {
    std::string name;
    std::string guid;
    int uid = 100;
    BtlFrame position;
    std::vector<BtlPlacement> part_refs;
};

/// Cutting tool category for a generated CNC toolpath preview.
enum class BtlToolKind : int {
    end_mill = 0, // Cylindrical router bit or end-mill (contours, pockets, laps, dogbone reliefs).
    saw_blade = 1, // Circular saw or slot cutter (plane cuts, kerfs, saw contours, thin slots).
    drill_bit = 2, // Twist drill, auger or Forstner bit (bores and circular counterbores).
    marking_pen = 3, // Inkjet or scribe head (layout lines and member labels).
};

/// Motion segment type along a generated CNC toolpath trajectory.
enum class BtlMotionKind : int {
    rapid = 0, // Safe-clearance rapid positioning move above the reference plane.
    lead_in = 1, // Plunge or ramp from safe clearance into the cut start.
    cut = 2, // Active material-removal feed pass (cutter centerline, kerf or bore axis).
    retract = 3, // Withdrawal from cut end back to safe clearance.
    tool_axis = 4, // Periodic 5-axis cutter-axis orientation ruling on inclined/beveled walls.
};

/// One motion polyline of a CNC toolpath in local PartRef coordinates.
struct BtlToolSegment {
    BtlMotionKind motion = BtlMotionKind::cut;
    Polyline polyline_part; // Trajectory in PartRef coordinates (mm).
};

/// Complete CNC toolpath generated for one BTL/BTLx outline, aperture or processing on a part.
struct BtlToolpath {
    int single_member_number = 1;
    std::string part_name;
    std::string operation_name;
    BtlToolKind tool_kind = BtlToolKind::end_mill;
    double tool_diameter = 10.0;
    int reference_plane_id = 3;
    bool five_axis = false;
    std::vector<BtlToolSegment> segments;
};

/// One validation or geometric parity finding on an exported part.
struct BtlCheck {
    std::string part_name;
    bool ok = true;
    std::string message;
    double expected_volume = 0.0;
    double machined_volume = 0.0;
    double max_relief_volume = 0.0;
};

/// Converts a WoodSession into machine-independent BTLx (.btlx) and BTL 10.6 (.btl) fabrication data and verifies CSG parity.
class WoodBtl {
public:
    const BtlOptions options;

    /// Builds every stock part, lowers joints to BTL/BTLx processings with female corner reliefs, and classifies fabricability.
    explicit WoodBtl(const WoodSession& scene, const BtlOptions& options = BtlOptions());

    const std::string& project_name() const {
        return _project_name;
    }

    const std::string& project_guid() const {
        return _project_guid;
    }

    const std::vector<BtlRawPart>& raw_parts() const {
        return _raw_parts;
    }

    const std::vector<BtlPart>& parts() const {
        return _parts;
    }

    const std::vector<BtlComposite>& composites() const {
        return _composites;
    }

    /// Generated CNC cutter-centerline, saw-pass and drill-plunge toolpaths for all exported parts.
    const std::vector<BtlToolpath>& toolpaths() const {
        return _toolpaths;
    }

    Fabricability fabricability() const {
        return _fabricability;
    }

    /// Schema-valid BTLx XML string.
    const std::string& btlx() const {
        return _btlx;
    }

    /// Classic BTL V10.6 fixed-point ASCII string.
    const std::string& btl() const {
        return _btl;
    }

    /// The six standard right-handed ReferenceSide frames (1..6) of a part in its PartRef coordinates.
    static BtlFrame reference_side_frame(const BtlPart& part, int side);

    /// Resolves ReferencePlaneID (1..6 or >= 100 UserReferencePlane) to a right-handed frame in PartRef coordinates.
    static BtlFrame resolve_plane(const BtlPart& part, int reference_plane_id);

    /// Appends styled 3D CNC toolpath polylines (aligned to each member's current placement in `target`) under group `"toolpaths"`.
    void add_toolpaths_to_session(WoodSession& target, bool include_rapids = true) const;

    /// Reconstructs every `<Part>` from its stock box and subtracts its emitted BTLx processings (with exact cylindrical BReps when build_exact_breps is true, and optional 3D CNC toolpaths when include_toolpaths is true).
    WoodSession
    machined_session(bool build_exact_breps = true, bool include_toolpaths = false) const;

    /// Runs XSD-range, structural and CSG volume parity checks against the source scene.
    std::vector<BtlCheck> checks(const WoodSession& scene) const;

private:
    std::string _project_name;
    std::string _project_guid;
    std::vector<BtlRawPart> _raw_parts;
    std::vector<BtlPart> _parts;
    std::vector<BtlComposite> _composites;
    std::vector<BtlToolpath> _toolpaths;
    Fabricability _fabricability = Fabricability::three_axis;
    std::string _btlx;
    std::string _btl;

    struct SourceMember {
        std::shared_ptr<Element> element; // World-placed element view.
        std::string guid;
        BtlFrame part_ref; // PartRef -> World frame.
        Xform world_to_part;
        Xform part_to_world;
        bool is_connector_part = false;
    };

    std::pair<std::vector<BtlPart>, std::vector<SourceMember>>
    compute_stock_parts(const WoodSession& scene) const;

    std::vector<BtlRawPart> compute_raw_parts(
        const std::vector<BtlPart>& parts, const std::vector<SourceMember>& members
    ) const;

    void compute_joint_processings(
        const WoodSession& scene,
        std::vector<BtlPart>& parts,
        const std::vector<SourceMember>& members
    ) const;

    std::vector<BtlComposite>
    compute_composites(const WoodSession& scene, const std::vector<BtlPart>& parts) const;

    Fabricability compute_overall_fabricability(const std::vector<BtlPart>& parts) const;
    std::vector<BtlToolpath> compute_toolpaths(const std::vector<BtlPart>& parts) const;

    std::string compute_btlx_xml() const;
    std::string compute_btl_ascii() const;
};

}
