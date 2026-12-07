cmake_minimum_required(VERSION 3.22)
project(wood CXX)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_BUILD_TYPE Release)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
    add_compile_options(/utf-8)
endif()

# laika_cpp: where the kernel comes from. First hit wins:
#
#   1. -DLAIKA_CPP_LOCAL=<dir>, or the LAIKA_CPP_LOCAL environment variable
#   2. ../laika_cpp next to this repo - a plain checkout beside wood.
#   3. ../laika/laika_cpp - the wood_research layout (see ../README.md), where
#      the kernel arrives inside the `laika` monorepo it is authored in. One
#      checkout shared by wood and wood_nano, so `git pull` there updates both.
#   4. a fresh FetchContent clone of GitHub main (CI, or a lone checkout)
#
# wood_nano resolves the kernel the same way, in the same order.
include(FetchContent)

set(LAIKA_CPP_LOCAL "" CACHE PATH
    "Local laika_cpp checkout; ../laika_cpp, ../laika/laika_cpp, or a GitHub clone when empty")

set(LAIKA_CPP_DIR "")
foreach(_candidate IN ITEMS
        "${LAIKA_CPP_LOCAL}"
        "$ENV{LAIKA_CPP_LOCAL}"
        "${CMAKE_CURRENT_SOURCE_DIR}/../laika_cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/../laika/laika_cpp")
    if(NOT "${_candidate}" STREQUAL "" AND EXISTS "${_candidate}/CMakeLists.txt")
        get_filename_component(LAIKA_CPP_DIR "${_candidate}" REALPATH)
        break()
    endif()
endforeach()

if(LAIKA_CPP_DIR)
    message(STATUS "wood: using local laika_cpp at ${LAIKA_CPP_DIR}")
else()
    FetchContent_Declare(laika_cpp
        GIT_REPOSITORY https://github.com/petrasvestartas/laika_cpp.git
        GIT_TAG        main
        GIT_SHALLOW    TRUE
    )
    FetchContent_GetProperties(laika_cpp)
    if(NOT laika_cpp_POPULATED)
        FetchContent_Populate(laika_cpp)
    endif()
    set(LAIKA_CPP_DIR "${laika_cpp_SOURCE_DIR}")
    message(STATUS "wood: fetched laika_cpp to ${LAIKA_CPP_DIR}")
endif()

# No generated/ mirror here any more: laika_cpp anchors its protobuf sources to LAIKA_CPP_ROOT.
set(ENABLE_UNITY_BUILD OFF CACHE BOOL "Disable laika_cpp unity build" FORCE)
add_subdirectory(${LAIKA_CPP_DIR} laika_cpp EXCLUDE_FROM_ALL)

set(WOOD_SOURCES
    src/joinery_solver/wood_config.cpp
    src/joinery_solver/wood_settings.cpp
    src/joinery_solver/wood_serialization.cpp
    src/joinery_solver/wood_io.cpp
    src/joinery_solver/wood_btl.cpp
    src/joinery_solver/wood_view.cpp
    src/joinery_solver/wood_elements/wood_element.cpp
    src/joinery_solver/wood_elements/wood_element_joint_cut_plane.cpp
    src/joinery_solver/wood_elements/wood_element_face_planar.cpp
    src/joinery_solver/wood_elements/wood_element_face_curved.cpp
    src/joinery_solver/wood_elements/wood_element_edge_variable.cpp
    src/joinery_solver/wood_elements/wood_element_edge_curved.cpp
    src/joinery_solver/wood_elements/wood_element_node_support.cpp
    src/joinery_solver/wood_elements/wood_element_edge.cpp
    src/joinery_solver/wood_elements/wood_element_edge_straight.cpp
    src/joinery_solver/wood_elements/wood_element_edge_raw.cpp
    src/joinery_solver/wood_elements/wood_element_node_block.cpp
    src/joinery_solver/wood_elements/wood_element_joint.cpp
    src/joinery_solver/wood_elements/wood_element_joint_plate.cpp
    src/joinery_solver/wood_elements/wood_element_joint_beam.cpp
    src/joinery_solver/wood_elements/wood_element_joint_pin.cpp
    src/joinery_solver/wood_elements/wood_element_joint_connector_part.cpp
    src/joinery_solver/wood_elements/wood_element_geometry.cpp
    src/joinery_solver/wood_algorithms/wood_solid_boolean.cpp
    src/joinery_solver/wood_algorithms/wood_brep_drill.cpp
    src/joinery_solver/wood_algorithms/wood_profile_boolean.cpp
    src/joinery_solver/wood_elements/wood_profile.cpp
    src/templates/module_contact.cpp
    src/templates/template_chamfer.cpp
    src/templates/cavity_border.cpp
    src/templates/development.cpp
    src/templates/fold_unfolding.cpp
    src/templates/vidy_joint_kernel.cpp
    src/joinery_solver/wood_interaction/wood_interaction_contact/wood_interaction_contact_face.cpp
    src/joinery_solver/wood_interaction/wood_interaction_contact/wood_interaction_contact_axis.cpp
    src/joinery_solver/wood_interaction/wood_interaction_contact/wood_interaction_contact_cross.cpp
    src/joinery_solver/wood_interaction/wood_interaction_feature/wood_interaction_feature_plate.cpp
    src/joinery_solver/wood_interaction/wood_interaction_feature/wood_interaction_feature_beam.cpp
    src/joinery_solver/wood_interaction/wood_interaction_feature/wood_interaction_feature_plate_beam.cpp
    src/joinery_solver/wood_interaction/wood_interaction_feature/wood_interaction_feature_solid.cpp
    src/joinery_solver/wood_interaction/wood_interaction_feature/wood_interaction_feature_plane.cpp
    src/joinery_solver/wood_algorithms/wood_contact_detection.cpp
    src/joinery_solver/wood_algorithms/wood_feature_detection.cpp
    src/joinery_solver/wood_algorithms/wood_feature_detection_beam.cpp
    src/joinery_solver/wood_algorithms/wood_feature_construction.cpp
    src/joinery_solver/wood_algorithms/wood_feature_solver.cpp
    src/joinery_solver/wood_algorithms/wood_assignment.cpp
    src/joinery_solver/wood_algorithms/wood_merge_modifier.cpp
    src/joinery_solver/wood_session.cpp
    src/joinery_solver/wood_instance.cpp
    src/joinery_solver/wood_algorithms/wood_three_valence.cpp
    src/joinery_solver/wood_algorithms/wood_joint_classification.cpp
    src/joinery_solver/wood_elements/wood_joint_library.cpp
    src/joinery_solver/wood_elements/wood_joint_move.cpp
    src/joinery_solver/wood_algorithms/wood_assembly_sequence.cpp
    src/joinery_solver/wood_algorithms/wood_assembly_module.cpp
    src/joinery_solver/wood_algorithms/wood_module_sequence.cpp
)

# The wood protobuf messages (src/proto/*.proto), generated into generated/ by tools/regen_proto.sh
# and committed, as laika_cpp does with its own; CI regenerates them with the pinned protoc and fails on a
# difference. The wood_regen_proto target below runs the same command when that protoc is present.
file(GLOB WOOD_PROTO_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/generated/*.pb.cc)
if(NOT MSVC)
    set_source_files_properties(${WOOD_PROTO_SOURCES} PROPERTIES COMPILE_OPTIONS "-w")
endif()

# wood_core: the joinery solver, compiled once and shared by every target (ADD_EXE below), as
# laika_cpp does with laika_core.
# Clipper2 does the 2D polygon booleans (wood_contact_detection.cpp, wood_merge_modifier.cpp). It ships
# inside laika_cpp but laika_core does not compile it, so the three translation units it needs
# are built here. Any other consumer that compiles those files has to add them too.
set(WOOD_CLIPPER2_SOURCES
    ${LAIKA_CPP_DIR}/src/clipper2/clipper.engine.cpp
    ${LAIKA_CPP_DIR}/src/clipper2/clipper.offset.cpp
    ${LAIKA_CPP_DIR}/src/clipper2/clipper.rectclip.cpp
)

add_library(wood_core OBJECT ${WOOD_SOURCES} ${WOOD_CLIPPER2_SOURCES} ${WOOD_PROTO_SOURCES})
# The std and kernel headers every wood file needs, compiled once and reused by every target.
target_precompile_headers(wood_core PRIVATE src/joinery_solver/pch.h)
# One warning set for the library and every target, so the precompiled header matches everywhere.
if(NOT MSVC)
    target_compile_options(wood_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
target_include_directories(wood_core PUBLIC
    ${LAIKA_CPP_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/joinery_solver
    ${CMAKE_CURRENT_SOURCE_DIR}/src/joinery_solver/wood_elements
    ${CMAKE_CURRENT_SOURCE_DIR}/src/joinery_solver/wood_interaction
    ${CMAKE_CURRENT_SOURCE_DIR}/src/joinery_solver/wood_interaction/wood_interaction_contact
    ${CMAKE_CURRENT_SOURCE_DIR}/src/joinery_solver/wood_interaction/wood_interaction_feature
    ${CMAKE_CURRENT_SOURCE_DIR}/src/joinery_solver/wood_interaction/wood_interaction_structure
    ${CMAKE_CURRENT_SOURCE_DIR}/src/joinery_solver/wood_algorithms
    ${CMAKE_CURRENT_SOURCE_DIR}/generated
)
# laika_core's usage requirements: src, fmt, json, guid, yaml, and the protobuf gencode,
# protobuf and abseil headers as SYSTEM. Linking keeps that flag; spelling the include list out
# through $<TARGET_PROPERTY:laika_core,INTERFACE_INCLUDE_DIRECTORIES> turned abseil into a plain
# -I and flooded every wood file with its -Wpedantic warnings. An object library linking an object
# library takes only the usage requirements; ADD_EXE still links laika_core's objects itself.
target_link_libraries(wood_core PUBLIC laika_core)

# Manifold, the mesh boolean behind solid_boolean and apply_solid_cuts: guaranteed closed results
# where wood's BSP split had opened up on chained cuts (the floor column head). Pinned, static, no
# tests, bindings, 2D cross sections or parallel backend, so it pulls in no further dependency.
FetchContent_Declare(manifold
    GIT_REPOSITORY https://github.com/elalish/manifold.git
    GIT_TAG        v3.5.4
    GIT_SHALLOW    TRUE
)
set(MANIFOLD_TEST OFF)
set(MANIFOLD_CROSS_SECTION OFF)
set(MANIFOLD_CBIND OFF)
set(MANIFOLD_PYBIND OFF)
set(MANIFOLD_JSBIND OFF)
set(MANIFOLD_PAR OFF)
set(MANIFOLD_EXPORT OFF)
set(MANIFOLD_DOWNLOADS OFF)
set(BUILD_SHARED_LIBS OFF)
FetchContent_MakeAvailable(manifold)
if(EXISTS "${manifold_SOURCE_DIR}/src/impl.cpp")
    file(READ "${manifold_SOURCE_DIR}/src/impl.cpp" _manifold_impl)
    string(REPLACE
        "if (std::abs(dot(v - base, normal)) < tolerance_) {"
        "if (std::abs(dot(v - base, normal)) < tolerance_ && dot(faceNormal_[h / 3], normal) > 0) {"
        _manifold_impl_patched "${_manifold_impl}")
    if(NOT "${_manifold_impl}" STREQUAL "${_manifold_impl_patched}")
        file(WRITE "${manifold_SOURCE_DIR}/src/impl.cpp" "${_manifold_impl_patched}")
    endif()
endif()
if(EXISTS "${manifold_SOURCE_DIR}/src/edge_op.cpp")
    file(READ "${manifold_SOURCE_DIR}/src/edge_op.cpp" _manifold_edge_op)
    string(REPLACE
        "if (ref.meshID != oldRef.meshID || ref.faceID != oldRef.faceID ||\n            la::dot(faceNormal_[pair / 3], faceNormal_[tri]) < -0.5) {"
        "if (la::dot(faceNormal_[pair / 3], faceNormal_[tri]) > -1.0 + 1e-6 &&\n            (ref.meshID != oldRef.meshID || ref.faceID != oldRef.faceID ||\n             la::dot(faceNormal_[pair / 3], faceNormal_[tri]) < -0.5)) {"
        _manifold_edge_op_patched "${_manifold_edge_op}")
    if(NOT "${_manifold_edge_op}" STREQUAL "${_manifold_edge_op_patched}")
        file(WRITE "${manifold_SOURCE_DIR}/src/edge_op.cpp" "${_manifold_edge_op_patched}")
    endif()
endif()
target_link_libraries(wood_core PUBLIC manifold::manifold)

find_program(WOOD_PROTOC protoc HINTS ${LAIKA_CPP_DIR}/.protoc/36.2/bin ${LAIKA_DEPS_PREFIX}/bin NO_DEFAULT_PATH)
if(WOOD_PROTOC)
    file(GLOB WOOD_PROTO_FILES ${CMAKE_CURRENT_SOURCE_DIR}/src/proto/*.proto)
    add_custom_target(wood_regen_proto
        COMMAND ${WOOD_PROTOC} --cpp_out=${CMAKE_CURRENT_SOURCE_DIR}/generated
                --proto_path=${CMAKE_CURRENT_SOURCE_DIR}/src/proto
                --proto_path=${LAIKA_CPP_DIR}/../laika_proto
                ${WOOD_PROTO_FILES}
        DEPENDS ${WOOD_PROTO_FILES}
        COMMENT "Regenerating wood/generated from src/proto"
        VERBATIM
    )
endif()

# Every executable in this project: wood solver + laika kernel + protobuf.
# Extra sources (e.g. the dataset runners) go in ${ARGN} and are compiled per target.
function(ADD_EXE NAME SRC)
    add_executable(${NAME} ${SRC} ${ARGN})
    target_link_libraries(${NAME} PRIVATE wood_core laika_core)
    if(NOT MSVC)
        target_compile_options(${NAME} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    target_precompile_headers(${NAME} REUSE_FROM wood_core)
    LINK_PROTOBUF(${NAME})
endfunction()

# wood's folder, for a template's program that reads wood's tests or data (WOOD_SOURCE_DIR)
set(WOOD_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}" CACHE INTERNAL "wood's source folder")

# A template built on its own adds wood as a subdirectory: it needs wood_core and ADD_EXE, none of wood's programs.
if(NOT PROJECT_IS_TOP_LEVEL)
    return()
endif()

ADD_EXE(two_plates                        examples/two_plates.cpp)
ADD_EXE(1_session_contacts               examples/1_session_contacts.cpp)
ADD_EXE(2_contacts                       examples/2_contacts.cpp)
ADD_EXE(3_features                       examples/3_features.cpp)
ADD_EXE(4_traversal                      examples/4_traversal.cpp)
ADD_EXE(5_settings                       examples/5_settings.cpp)
ADD_EXE(6_custom_joint                   examples/6_custom_joint.cpp)
ADD_EXE(7_assignment                     examples/7_assignment.cpp)
ADD_EXE(8_beams                          examples/8_beams.cpp)
ADD_EXE(9_cross_joints                   examples/9_cross_joints.cpp)
ADD_EXE(10_profile_cuts                  examples/10_profile_cuts.cpp)
ADD_EXE(11_drill_solids                  examples/11_drill_solids.cpp)
ADD_EXE(12_solid_features                examples/12_solid_features.cpp)
ADD_EXE(main_all_datasets                examples/main_all_datasets.cpp src/joinery_solver/wood_datasets.cpp)
ADD_EXE(main_dataset_runner              examples/main_dataset_runner.cpp src/joinery_solver/wood_datasets.cpp)
# main_cross_polylines is gone: it was built on session_cpp's ElementFeature /
# CrossElementFeature subsystem, deleted upstream in 57a9b3f7 as "dead
# ElementFeature/Joint subsystem (only-self-referential, real joinery bypasses
# it)". There is no replacement to port it to - Element::add_feature is a mesh
# transform, not a pairwise relation - and it was the only caller left.
ADD_EXE(main_session_round_trip          examples/main_session_round_trip.cpp)
ADD_EXE(joint_elements                   tests/joint_elements.cpp)
ADD_EXE(interaction_ownership            tests/interaction_ownership.cpp)
ADD_EXE(brep_drill                       tests/brep_drill.cpp)
ADD_EXE(joint_hilti                      tests/joint_hilti.cpp)
ADD_EXE(joint_pins                       tests/joint_pins.cpp)
ADD_EXE(joint_beams                      tests/joint_beams.cpp)
ADD_EXE(joint_border                     tests/joint_border.cpp)
ADD_EXE(joint_butt                       tests/joint_butt.cpp)
ADD_EXE(joint_assembly                   tests/joint_assembly.cpp)
ADD_EXE(joint_btl                        tests/joint_btl.cpp)
ADD_EXE(plate_assignment                 tests/plate_assignment.cpp)
ADD_EXE(rust_elements                    tests/rust_elements.cpp)
target_compile_definitions(rust_elements PRIVATE WOOD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
# The geometry oracle: every plate joint design measured on a joined pair, goldens under tests/golden/joint_library.
ADD_EXE(joint_library                    tests/joint_library.cpp)
target_compile_definitions(joint_library PRIVATE WOOD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
# The joint units on the JointPlate family pages: every oracle design written as what each plate keeps inside the joint's box (tools/joint_library_figures/make.sh).
ADD_EXE(joint_tiles                      tools/joint_library_figures/joint_tiles.cpp)
target_compile_definitions(joint_tiles PRIVATE WOOD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
# The scoreboard: every dataset against the 2025 solver's merged outlines in tests/golden/reference_2025 (tools/reference_2025.py).
ADD_EXE(reference_datasets               tests/reference_datasets.cpp)
ADD_EXE(element_tags                     tests/element_tags.cpp)
target_compile_definitions(element_tags PRIVATE WOOD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
ADD_EXE(module_sequence                  tests/module_sequence.cpp)

enable_testing()
set(WOOD_TEST_TARGETS
    joint_elements
    interaction_ownership
    brep_drill
    joint_hilti
    joint_pins
    joint_beams
    joint_border
    joint_butt
    joint_assembly
    joint_btl
    plate_assignment
    rust_elements
    element_tags
    module_sequence
    joint_library
    reference_datasets
    main_session_round_trip
)
foreach(_test_target IN LISTS WOOD_TEST_TARGETS)
    add_test(
        NAME ${_test_target}
        COMMAND $<TARGET_FILE:${_test_target}>
        WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    )
endforeach()
add_custom_target(run_tests
    COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
    DEPENDS ${WOOD_TEST_TARGETS}
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
    COMMENT "Running wood test suite"
)
target_compile_definitions(reference_datasets PRIVATE WOOD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

# ═══════════════════════════════════════════════════════════════════════════
# Templates
# ═══════════════════════════════════════════════════════════════════════════
# Every template is a repository of its own (github.com/petrasvestartas/template_<name>), a submodule under
# templates/: `git clone --recursive`, or `git submodule update --init` in a checkout. wood builds each one that is
# checked out with its examples and tests, each after the templates it builds on; their programs land in build/ beside
# wood's. Code two templates share stays in wood (src/templates/*.h). A template also builds alone against wood (its README).
set(WOOD_TEMPLATE_TARGETS ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
foreach(template IN ITEMS
    chevron reciprocal plaited cross module folding_flat folding_cylindrical folding_developable vidy
    floor frame grid truss vault tiling loft_panels translation_shells delorme)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/templates/${template}/CMakeLists.txt")
        add_subdirectory(templates/${template})
    else()
        message(STATUS "wood: templates/${template} is not checked out (git submodule update --init)")
    endif()
endforeach()
ADD_EXE(element_face_planar                    examples/elements/element_face_planar.cpp)
ADD_EXE(element_face_planar_holes              examples/elements/element_face_planar_holes.cpp)
ADD_EXE(element_face_planar_session            examples/elements/element_face_planar_session.cpp)
ADD_EXE(element_face_planar_joints      examples/elements/element_face_planar_joints.cpp)
ADD_EXE(element_face_curved             examples/elements/element_face_curved.cpp)
ADD_EXE(element_edge_straight                     examples/elements/element_edge_straight.cpp)
ADD_EXE(element_edge_curved              examples/elements/element_edge_curved.cpp)
ADD_EXE(element_edge_variable            examples/elements/element_edge_variable.cpp)
ADD_EXE(element_edge_variable_cut_plane        examples/elements/element_edge_variable_cut_plane.cpp)
ADD_EXE(element_edge_straight_column                   examples/elements/element_edge_straight_column.cpp)
ADD_EXE(element_edge_straight_session    examples/elements/element_edge_straight_session.cpp)
ADD_EXE(element_edge_straight_holes      examples/elements/element_edge_straight_holes.cpp)
ADD_EXE(element_edge_straight_cut_plane  examples/elements/element_edge_straight_cut_plane.cpp)
ADD_EXE(element_edge_curved_session      examples/elements/element_edge_curved_session.cpp)
ADD_EXE(element_edge_curved_holes        examples/elements/element_edge_curved_holes.cpp)
ADD_EXE(element_edge_curved_cut_plane    examples/elements/element_edge_curved_cut_plane.cpp)
ADD_EXE(element_edge_curved_joints       examples/elements/element_edge_curved_joints.cpp)
ADD_EXE(element_edge_variable_session    examples/elements/element_edge_variable_session.cpp)
ADD_EXE(element_edge_variable_holes      examples/elements/element_edge_variable_holes.cpp)
ADD_EXE(element_edge_raw                 examples/elements/element_edge_raw.cpp)
ADD_EXE(element_edge_raw_proxy           examples/elements/element_edge_raw_proxy.cpp)
ADD_EXE(element_edge_raw_session         examples/elements/element_edge_raw_session.cpp)
ADD_EXE(element_edge_raw_holes           examples/elements/element_edge_raw_holes.cpp)
ADD_EXE(element_edge_raw_cut_plane       examples/elements/element_edge_raw_cut_plane.cpp)
ADD_EXE(element_edge_raw_cross           examples/elements/element_edge_raw_cross.cpp)
ADD_EXE(element_edge_raw_joints          examples/elements/element_edge_raw_joints.cpp)
ADD_EXE(element_edge_raw_truss           examples/elements/element_edge_raw_truss.cpp)
ADD_EXE(element_edge_raw_nexorade        examples/elements/element_edge_raw_nexorade.cpp)
ADD_EXE(element_edge_raw_bench           examples/elements/element_edge_raw_bench.cpp)
ADD_EXE(element_edge_raw_side_top_nexorade examples/elements/element_edge_raw_side_top_nexorade.cpp)
ADD_EXE(element_edge_raw_bent_shell      examples/elements/element_edge_raw_bent_shell.cpp)
ADD_EXE(element_edge_raw_two_layer       examples/elements/element_edge_raw_two_layer.cpp)
ADD_EXE(element_edge_raw_dome            examples/elements/element_edge_raw_dome.cpp)
ADD_EXE(element_edge_raw_arch            examples/elements/element_edge_raw_arch.cpp)
ADD_EXE(element_face_planar_cut_plane    examples/elements/element_face_planar_cut_plane.cpp)
ADD_EXE(element_face_curved_session      examples/elements/element_face_curved_session.cpp)
ADD_EXE(element_face_curved_holes        examples/elements/element_face_curved_holes.cpp)
ADD_EXE(element_face_curved_cut_plane    examples/elements/element_face_curved_cut_plane.cpp)
ADD_EXE(element_face_curved_joints       examples/elements/element_face_curved_joints.cpp)
ADD_EXE(element_node_block_session       examples/elements/element_node_block_session.cpp)
ADD_EXE(element_node_block_cut_plane     examples/elements/element_node_block_cut_plane.cpp)
ADD_EXE(element_joint_support            examples/elements/element_joint_support.cpp)
ADD_EXE(element_joint_cut_plane          examples/elements/element_joint_cut_plane.cpp)
ADD_EXE(element_node_block                    examples/elements/element_node_block.cpp)
ADD_EXE(element_node_support                  examples/elements/element_node_support.cpp)
ADD_EXE(element_joint_plate_top_side_three_tenons examples/elements/element_joint_plate_top_side_three_tenons.cpp)
ADD_EXE(element_joint_plate_top_side_annen_tenons examples/elements/element_joint_plate_top_side_annen_tenons.cpp)
ADD_EXE(element_joint_plate_top_side_annen_shifted_tenons examples/elements/element_joint_plate_top_side_annen_shifted_tenons.cpp)
ADD_EXE(element_joint_plate_top_side_dense_tenons examples/elements/element_joint_plate_top_side_dense_tenons.cpp)
ADD_EXE(element_joint_plate_top_side_tenons examples/elements/element_joint_plate_top_side_tenons.cpp)
ADD_EXE(element_joint_plate_top_side_snap_fit examples/elements/element_joint_plate_top_side_snap_fit.cpp)
ADD_EXE(element_joint_plate_vidy_node examples/elements/element_joint_plate_vidy_node.cpp)
ADD_EXE(element_joint_plate_top_side_custom examples/elements/element_joint_plate_top_side_custom.cpp)
ADD_EXE(element_joint_plate_side_side_inplane_three_fingers examples/elements/element_joint_plate_side_side_inplane_three_fingers.cpp)
ADD_EXE(element_joint_plate_side_side_inplane_dovetails examples/elements/element_joint_plate_side_side_inplane_dovetails.cpp)
ADD_EXE(element_joint_plate_side_side_inplane_butterfly_keys examples/elements/element_joint_plate_side_side_inplane_butterfly_keys.cpp)
ADD_EXE(element_joint_plate_side_side_inplane_tooth_keys examples/elements/element_joint_plate_side_side_inplane_tooth_keys.cpp)
ADD_EXE(element_joint_plate_side_side_inplane_custom examples/elements/element_joint_plate_side_side_inplane_custom.cpp)
ADD_EXE(element_joint_plate_side_side_outplane_three_fingers examples/elements/element_joint_plate_side_side_outplane_three_fingers.cpp)
ADD_EXE(element_joint_plate_side_side_outplane_fingers examples/elements/element_joint_plate_side_side_outplane_fingers.cpp)
ADD_EXE(element_joint_plate_side_side_outplane_graded_fingers examples/elements/element_joint_plate_side_side_outplane_graded_fingers.cpp)
ADD_EXE(element_joint_plate_side_side_outplane_miter_tenon examples/elements/element_joint_plate_side_side_outplane_miter_tenon.cpp)
ADD_EXE(element_joint_plate_side_side_outplane_tenons examples/elements/element_joint_plate_side_side_outplane_tenons.cpp)
ADD_EXE(element_joint_plate_side_side_outplane_linked_tenons examples/elements/element_joint_plate_side_side_outplane_linked_tenons.cpp)
ADD_EXE(element_joint_plate_side_side_outplane_linked_tenons_wall examples/elements/element_joint_plate_side_side_outplane_linked_tenons_wall.cpp)
ADD_EXE(element_joint_plate_side_side_outplane_capped_fingers examples/elements/element_joint_plate_side_side_outplane_capped_fingers.cpp)
ADD_EXE(element_joint_plate_side_side_outplane_annen_fingers examples/elements/element_joint_plate_side_side_outplane_annen_fingers.cpp)
ADD_EXE(element_joint_plate_side_side_outplane_notch examples/elements/element_joint_plate_side_side_outplane_notch.cpp)
ADD_EXE(element_joint_plate_side_side_outplane_custom examples/elements/element_joint_plate_side_side_outplane_custom.cpp)
ADD_EXE(element_joint_plate_cross_slot examples/elements/element_joint_plate_cross_slot.cpp)
ADD_EXE(element_joint_plate_cross_custom examples/elements/element_joint_plate_cross_custom.cpp)
ADD_EXE(element_joint_plate_top_top_centre_pin examples/elements/element_joint_plate_top_top_centre_pin.cpp)
ADD_EXE(element_joint_plate_top_top_polylabel_pin examples/elements/element_joint_plate_top_top_polylabel_pin.cpp)
ADD_EXE(element_joint_plate_top_top_circle_pins examples/elements/element_joint_plate_top_top_circle_pins.cpp)
ADD_EXE(element_joint_plate_top_top_ring_pins examples/elements/element_joint_plate_top_top_ring_pins.cpp)
ADD_EXE(element_joint_plate_top_top_grid_pins examples/elements/element_joint_plate_top_top_grid_pins.cpp)
ADD_EXE(element_joint_plate_top_top_rectangle_pins examples/elements/element_joint_plate_top_top_rectangle_pins.cpp)
ADD_EXE(element_joint_plate_top_top_custom examples/elements/element_joint_plate_top_top_custom.cpp)
ADD_EXE(element_joint_plate_border examples/elements/element_joint_plate_border.cpp)
ADD_EXE(element_joint_plate_parameters   examples/elements/element_joint_plate_parameters.cpp)
ADD_EXE(element_joint_plate_side_side_rotated_miter examples/elements/element_joint_plate_side_side_rotated_miter.cpp)
ADD_EXE(element_joint_plate_side_side_rotated_hooks examples/elements/element_joint_plate_side_side_rotated_hooks.cpp)
ADD_EXE(element_joint_plate_side_side_rotated_keys examples/elements/element_joint_plate_side_side_rotated_keys.cpp)
ADD_EXE(element_joint_plate_side_side_rotated_custom examples/elements/element_joint_plate_side_side_rotated_custom.cpp)
ADD_EXE(element_joint_plate_side_side_rotated_side_removal examples/elements/element_joint_plate_side_side_rotated_side_removal.cpp)
ADD_EXE(element_joint_drill                  examples/elements/element_joint_drill.cpp)
ADD_EXE(element_joint_cutter                 examples/elements/element_joint_cutter.cpp)
ADD_EXE(element_joint_beam_cross_slot examples/elements/element_joint_beam_cross_slot.cpp)
ADD_EXE(element_joint_beam_cross_sliced_half_lap examples/elements/element_joint_beam_cross_sliced_half_lap.cpp)
ADD_EXE(element_joint_beam_cross_half_lap examples/elements/element_joint_beam_cross_half_lap.cpp)
ADD_EXE(element_joint_beam_cross_half_lap_diagonal_drills examples/elements/element_joint_beam_cross_half_lap_diagonal_drills.cpp)
ADD_EXE(element_joint_beam_cross_half_lap_drill examples/elements/element_joint_beam_cross_half_lap_drill.cpp)
ADD_EXE(element_joint_beam_cross_brussels_half_lap examples/elements/element_joint_beam_cross_brussels_half_lap.cpp)
ADD_EXE(element_joint_beam_top_side_milled_wedge examples/elements/element_joint_beam_top_side_milled_wedge.cpp)
ADD_EXE(element_joint_beam_top_side_bridle examples/elements/element_joint_beam_top_side_bridle.cpp)
ADD_EXE(element_joint_beam_column_head examples/elements/element_joint_beam_column_head.cpp)
ADD_EXE(element_joint_beam_column_head_rotated examples/elements/element_joint_beam_column_head_rotated.cpp)
ADD_EXE(element_joint_beam_keyed_box examples/elements/element_joint_beam_keyed_box.cpp)
ADD_EXE(element_joint_beam_side_side_inplane_splayed_scarf examples/elements/element_joint_beam_side_side_inplane_splayed_scarf.cpp)
ADD_EXE(element_joint_beam_jupiter_scarf examples/elements/element_joint_beam_jupiter_scarf.cpp)
ADD_EXE(element_joint_beam_side_side_inplane_cross_splayed_scarf examples/elements/element_joint_beam_side_side_inplane_cross_splayed_scarf.cpp)
ADD_EXE(element_joint_beam_side_side_rotated_miter examples/elements/element_joint_beam_side_side_rotated_miter.cpp)
ADD_EXE(element_joint_beam_wedge             examples/elements/element_joint_beam_wedge.cpp)
ADD_EXE(element_joint_beam_butt              examples/elements/element_joint_beam_butt.cpp)
ADD_EXE(element_joint_beam_butt_plates       examples/elements/element_joint_beam_butt_plates.cpp)
ADD_EXE(element_joint_plate_side_side_inplane_hilti examples/elements/element_joint_plate_side_side_inplane_hilti.cpp)
ADD_EXE(element_joint_plate_side_side_inplane_hilti_angles examples/elements/element_joint_plate_side_side_inplane_hilti_angles.cpp)
ADD_EXE(element_joint_beam_rectangle_plate   examples/elements/element_joint_beam_rectangle_plate.cpp)
ADD_EXE(element_joint_beam_node_plate        examples/elements/element_joint_beam_node_plate.cpp)
ADD_EXE(element_joint_beam_butterfly_key     examples/elements/element_joint_beam_butterfly_key.cpp)
ADD_EXE(element_joint_beam_library            examples/elements/element_joint_beam_library.cpp)
ADD_EXE(element_joint_beam_library_tiles      examples/elements/element_joint_beam_library_tiles.cpp)
ADD_EXE(element_joint_beam_centred_pins      examples/elements/element_joint_beam_centred_pins.cpp)
ADD_EXE(element_joint_beam_skewed_pins       examples/elements/element_joint_beam_skewed_pins.cpp)
ADD_EXE(element_joint_beam_headed_pins       examples/elements/element_joint_beam_headed_pins.cpp)
ADD_EXE(element_joint_pin                          examples/elements/element_joint_pin.cpp)
ADD_EXE(element_joint_plate_btl                    examples/elements/element_joint_plate_btl.cpp)
ADD_EXE(element_joint_beam_btl                     examples/elements/element_joint_beam_btl.cpp)
ADD_EXE(element_edge_straight_sections                      examples/elements/element_edge_straight_sections.cpp)

# Documentation: `cmake --build build --target docs` writes build/docs/html from the headers'
# docstrings, src/docs.md as the main page (its Mermaid fences rendered by the footer) and
# docs/examples.md, docs/elements.md with a page per element under docs/elements, docs/templates.md and a page per
# template family under docs/templates (their code and examples from the submodules under templates/) (their pictures under docs/images, the floor's beside its page in docs/templates/floor); Doxygen only.
find_package(Doxygen QUIET)
if(DOXYGEN_FOUND)
    set(DOXYGEN_PROJECT_NAME "Wood")
    set(DOXYGEN_PROJECT_BRIEF "Timber joinery on the session kernel")
    set(DOXYGEN_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/docs)
    set(DOXYGEN_USE_MDFILE_AS_MAINPAGE ${CMAKE_CURRENT_SOURCE_DIR}/src/docs.md)
    set(DOXYGEN_FILE_PATTERNS *.h *.md)
    set(DOXYGEN_FILTER_PATTERNS "*.md=${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/mermaid_filter.sh")
    # `\include` shows the examples without their trailing description and build block
    set(WOOD_DOC_EXAMPLES_OUT ${CMAKE_BINARY_DIR}/doc_examples)
    set(DOXYGEN_EXAMPLE_PATH ${WOOD_DOC_EXAMPLES_OUT} ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen)
    set(DOXYGEN_IMAGE_PATH
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/images
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/images/btl
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/images/elements
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/images/diagrams
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/images/examples
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/templates
    )
    set(DOXYGEN_EXTRACT_ALL YES)
    set(DOXYGEN_EXTRACT_STATIC YES)
    set(DOXYGEN_JAVADOC_AUTOBRIEF YES)
    set(DOXYGEN_MARKDOWN_SUPPORT YES)
    set(DOXYGEN_TOC_INCLUDE_HEADINGS 2)
    set(DOXYGEN_GENERATE_TREEVIEW YES)
    set(DOXYGEN_TREEVIEW_WIDTH 280)
    set(DOXYGEN_DISABLE_INDEX YES)
    set(DOXYGEN_FULL_SIDEBAR NO)
    set(DOXYGEN_PROJECT_LOGO ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/wood_icon.svg)
    set(DOXYGEN_PROJECT_ICON ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/wood_icon.svg)
    set(DOXYGEN_HTML_HEADER ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/header.html)
    set(DOXYGEN_HTML_FOOTER ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/footer.html)
    # doxygen-awesome-css v2.3.4 (MIT, jothepro/doxygen-awesome-css), committed under docs/doxygen/;
    # wood.css on top of it gives the look: white, green and brown, the pictures without an edge.
    set(DOXYGEN_HTML_EXTRA_STYLESHEET
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/doxygen-awesome.css
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/wood.css)
    file(GLOB_RECURSE WOOD_DOC_EXTRA_IMAGES CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/images/*.webp
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/images/*.png
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/images/*.gif
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/images/*.svg
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/templates/*.webp
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/templates/*.png
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/templates/*.svg
    )
    file(GLOB WOOD_DOC_EXTRA_BTL CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/btl/*.btlx
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/btl/*.btl
    )
    set(DOXYGEN_HTML_EXTRA_FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/app.js
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/icons.svg
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/hero.mp4
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/hero_2x.mp4
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/hero_small.mp4
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/hero.webp
        ${WOOD_DOC_EXTRA_IMAGES}
        ${WOOD_DOC_EXTRA_BTL}
    )
    set(DOXYGEN_HTML_COLORSTYLE LIGHT)
    set(DOXYGEN_HTML_DYNAMIC_SECTIONS NO)
    set(DOXYGEN_HTML_CODE_FOLDING NO)
    set(DOXYGEN_SHOW_FILES NO)
    set(DOXYGEN_SHOW_NAMESPACES NO)
    set(DOXYGEN_SOURCE_BROWSER NO)
    set(DOXYGEN_WARN_IF_UNDOCUMENTED NO)
    set(DOXYGEN_QUIET YES)
    set(DOXYGEN_HAVE_DOT NO)
    # the templates' classes, from every checked-out submodule's src/
    file(GLOB WOOD_TEMPLATE_SOURCES LIST_DIRECTORIES true ${CMAKE_CURRENT_SOURCE_DIR}/templates/*/src)
    doxygen_add_docs(docs
        ${CMAKE_CURRENT_SOURCE_DIR}/src/docs.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/wood_kernel.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/elements.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/elements
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/fabrication.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/joint_library_todo.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/templates.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/templates
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/examples.md
        ${CMAKE_CURRENT_SOURCE_DIR}/src/joinery_solver
        ${CMAKE_CURRENT_SOURCE_DIR}/src/templates
        ${WOOD_TEMPLATE_SOURCES}
        COMMENT "Doxygen: build/docs/html"
    )
    add_custom_target(wood_doc_examples
        COMMAND ${CMAKE_COMMAND} -DWOOD_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
                -DWOOD_DOC_EXAMPLES_OUT=${WOOD_DOC_EXAMPLES_OUT}
                -P ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/strip_example_footers.cmake
        COMMENT "Docs: examples without their build footers"
        VERBATIM
    )
    add_dependencies(docs wood_doc_examples)
    add_custom_command(TARGET docs POST_BUILD
        COMMAND ${CMAKE_COMMAND} -DWOOD_HTML_DIR=${DOXYGEN_OUTPUT_DIRECTORY}/html -P ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/lazy_images.cmake
        VERBATIM
    )
endif()
