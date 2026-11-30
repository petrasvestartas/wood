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
    src/templates/grid/grid_guide.cpp
    src/templates/grid/grid_designs.cpp
    src/templates/grid/grid.cpp
    src/templates/frame/frame_guide.cpp
    src/templates/frame/frame.cpp
    src/templates/vault/vault.cpp
    src/templates/vault/planarity.cpp
    src/templates/vault/surface_division.cpp
    src/templates/vault/surface_vault.cpp
    src/templates/vault/calgary_vault.cpp
    src/templates/tiling/tiling.cpp
    src/templates/vault/arch.cpp
    src/templates/vault/barrel.cpp
    src/templates/vault/dome.cpp
    src/templates/vault/wall.cpp
    src/templates/vault/cross_vault.cpp
    src/templates/vault/cloister_vault.cpp
    src/templates/vault/gothic_ribbed_vault.cpp
    src/templates/floor/floor_guide.cpp
    src/templates/floor/floor.cpp
    src/templates/loft_panels/loft_panels_guide.cpp
    src/templates/loft_panels/loft_panels.cpp
    src/templates/truss/truss_guide.cpp
    src/templates/truss/truss.cpp
    src/templates/truss/carpentry_truss.cpp
    src/templates/module/framed_panel.cpp
    src/templates/module_contact.cpp
    src/templates/module/wall.cpp
    src/templates/module/spatial_module.cpp
    src/templates/module/module_building.cpp
    src/templates/timber_floor/timber_floor.cpp
    src/templates/timber_floor/earth_floor.cpp
    src/templates/timber_floor/floor_sizing.cpp
    src/templates/module/room_module.cpp
    src/templates/module/cassette_shell.cpp
    src/templates/plaited/plaited_guide.cpp
    src/templates/plaited/plaited.cpp
    src/templates/vidy/origami_shell.cpp
    src/templates/vidy/vidy_guide.cpp
    src/templates/vidy/vidy.cpp
    src/templates/delorme/delorme_guide.cpp
    src/templates/delorme/delorme.cpp
    src/templates/cylindrical_folding/reflection_fold.cpp
    src/templates/cylindrical_folding/cylinder_vault.cpp
    src/templates/cylindrical_folding/curved_folded_beam.cpp
    src/templates/cylindrical_folding/corner_fan.cpp
    src/templates/cylindrical_folding/cylinder_carving.cpp
    src/templates/folding/fold_mesh.cpp
    src/templates/folding/fold_strips.cpp
    src/templates/folding/reflex_fold.cpp
    src/templates/folding/diamond_mesh.cpp
    src/templates/folding/prismatic_fold.cpp
    src/templates/folding/counter_fold.cpp
    src/templates/folding/conical_fold.cpp
    src/templates/folding/folded_frame.cpp
    src/templates/folding/single_fold.cpp
    src/templates/folding/diagonal_fold.cpp
    src/templates/folding/fold_composition.cpp
    src/templates/folding/truncated_pyramid.cpp
    src/templates/folding/triangle_fold.cpp
    src/templates/template_chamfer.cpp
    src/templates/cavity_border.cpp
    src/templates/chevron/chevron.cpp
    src/templates/chevron/chevron_shifted.cpp
    src/templates/chevron/chevron_assembly.cpp
    src/templates/shells/translation_shell.cpp
    src/templates/cross/vda_mesh.cpp
    src/templates/development.cpp
    src/templates/fold_unfolding.cpp
    src/templates/developable_folding/developable_folding_guide.cpp
    src/templates/developable_folding/curved_fold.cpp
    src/templates/developable_folding/curved_crease_unfolding.cpp
    src/templates/developable_folding/crease_quadrants.cpp
    src/templates/developable_folding/curved_crease_tube.cpp
    src/templates/developable_folding/space_curve_ridge.cpp
    src/templates/developable_folding/space_curve_fold.cpp
    src/templates/developable_folding/curved_miura.cpp
    src/templates/vidy_joint_kernel.cpp
    src/templates/reciprocal/reciprocal_boundary.cpp
    src/templates/reciprocal/reciprocal_surface.cpp
    src/templates/reciprocal/reciprocal_guide.cpp
    src/templates/reciprocal/reciprocal_rotation.cpp
    src/templates/reciprocal/reciprocal_move.cpp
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
ADD_EXE(floor_elements                   tests/floor_elements.cpp)
if(MSVC)
    # two Floor objects on the stack overflow the Windows default of 1 MB
    target_link_options(floor_elements PRIVATE /STACK:33554432)
endif()
ADD_EXE(brep_drill                       tests/brep_drill.cpp)
ADD_EXE(joint_hilti                      tests/joint_hilti.cpp)
ADD_EXE(joint_pins                       tests/joint_pins.cpp)
ADD_EXE(loft_panels_elements             tests/loft_panels_elements.cpp)
ADD_EXE(joint_beams                      tests/joint_beams.cpp)
ADD_EXE(joint_border                     tests/joint_border.cpp)
ADD_EXE(joint_butt                       tests/joint_butt.cpp)
ADD_EXE(joint_assembly                   tests/joint_assembly.cpp)
ADD_EXE(grid_massing                     tests/grid_massing.cpp)
ADD_EXE(frame_massing                    tests/frame_massing.cpp)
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
ADD_EXE(plaited_elements                 tests/plaited_elements.cpp)
ADD_EXE(vidy_elements                    tests/vidy_elements.cpp)
ADD_EXE(delorme_elements                 tests/delorme_elements.cpp)
ADD_EXE(module_sequence                  tests/module_sequence.cpp)
ADD_EXE(vidy_assembly                    tests/vidy_assembly.cpp)
ADD_EXE(folding_assembly                 tests/folding_assembly.cpp)
ADD_EXE(module_assembly                  tests/module_assembly.cpp)
ADD_EXE(plaited_assembly                 tests/plaited_assembly.cpp)
ADD_EXE(cross_assembly                   tests/cross_assembly.cpp)
ADD_EXE(developable_folding_assembly     tests/developable_folding_assembly.cpp)
ADD_EXE(grid_assembly                    tests/grid_assembly.cpp)
ADD_EXE(frame_assembly                   tests/frame_assembly.cpp)
ADD_EXE(vault_assembly                   tests/vault_assembly.cpp)
ADD_EXE(tiling_assembly                  tests/tiling_assembly.cpp)
ADD_EXE(truss_butt                       tests/truss_butt.cpp)
ADD_EXE(truss_assembly                   tests/truss_assembly.cpp)
ADD_EXE(chevron_joint_tiles              tools/joint_library_figures/chevron_joint_tiles.cpp)
target_compile_definitions(chevron_joint_tiles PRIVATE WOOD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")

enable_testing()
set(WOOD_TEST_TARGETS
    joint_elements
    interaction_ownership
    floor_elements
    brep_drill
    joint_hilti
    joint_pins
    joint_beams
    joint_border
    joint_butt
    joint_assembly
    grid_massing
    frame_massing
    plate_assignment
    rust_elements
    element_tags
    plaited_elements
    vidy_elements
    delorme_elements
    module_sequence
    vidy_assembly
    folding_assembly
    module_assembly
    plaited_assembly
    cross_assembly
    developable_folding_assembly
    grid_assembly
    frame_assembly
    vault_assembly
    tiling_assembly
    truss_butt
    truss_assembly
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
ADD_EXE(templates_shells_1_translation_shell      examples/templates_shells_1_translation_shell.cpp)
ADD_EXE(templates_shells_2_custom_curves            examples/templates_shells_2_custom_curves.cpp)
ADD_EXE(templates_folding_1_reflex_fold            examples/templates_folding_1_reflex_fold.cpp)
ADD_EXE(templates_chevron_1_chevron                examples/templates_chevron_1_chevron.cpp)
ADD_EXE(templates_chevron_2_shifted                examples/templates_chevron_2_shifted.cpp)
ADD_EXE(templates_chevron_3_max2_arch              examples/templates_chevron_3_max2_arch.cpp)
ADD_EXE(templates_chevron_4_chevron_assembly examples/templates_chevron_4_chevron_assembly.cpp)
ADD_EXE(templates_chevron_5_shifted_assembly examples/templates_chevron_5_shifted_assembly.cpp)
ADD_EXE(templates_chevron_6_max2_assembly examples/templates_chevron_6_max2_assembly.cpp)
ADD_EXE(templates_reciprocal_1_rotation    examples/templates_reciprocal_1_rotation.cpp)
ADD_EXE(templates_reciprocal_2_move        examples/templates_reciprocal_2_move.cpp)
ADD_EXE(templates_folding_2_diamond_mesh           examples/templates_folding_2_diamond_mesh.cpp)
ADD_EXE(templates_folding_3_prismatic_fold         examples/templates_folding_3_prismatic_fold.cpp)
ADD_EXE(templates_folding_4_folded_barrel          examples/templates_folding_4_folded_barrel.cpp)
ADD_EXE(templates_folding_5_counter_fold           examples/templates_folding_5_counter_fold.cpp)
ADD_EXE(templates_folding_6_elevated_fold          examples/templates_folding_6_elevated_fold.cpp)
ADD_EXE(templates_folding_7_conical_fold           examples/templates_folding_7_conical_fold.cpp)
ADD_EXE(templates_folding_8_two_hinged_frame       examples/templates_folding_8_two_hinged_frame.cpp)
ADD_EXE(templates_folding_10_three_hinged_arch     examples/templates_folding_10_three_hinged_arch.cpp)
ADD_EXE(templates_folding_12_square_fold           examples/templates_folding_12_square_fold.cpp)
ADD_EXE(templates_folding_14_pyramid               examples/templates_folding_14_pyramid.cpp)
ADD_EXE(templates_folding_15_truncated_pyramid     examples/templates_folding_15_truncated_pyramid.cpp)
ADD_EXE(templates_folding_16_cross_fold            examples/templates_folding_16_cross_fold.cpp)
ADD_EXE(templates_folding_19_fold_composition      examples/templates_folding_19_fold_composition.cpp)
ADD_EXE(templates_folding_20_triangle_square       examples/templates_folding_20_triangle_square.cpp)
ADD_EXE(templates_folding_34_a_frame               examples/templates_folding_34_a_frame.cpp)
ADD_EXE(templates_folding_36_folded_truncated_pyramid examples/templates_folding_36_folded_truncated_pyramid.cpp)
ADD_EXE(templates_cylindrical_folding_1_reflection                     examples/templates_cylindrical_folding_1_reflection.cpp)
ADD_EXE(templates_cylindrical_folding_2_curved_folded_plate            examples/templates_cylindrical_folding_2_curved_folded_plate.cpp)
ADD_EXE(templates_cylindrical_folding_3_mendrisio_pavilion             examples/templates_cylindrical_folding_3_mendrisio_pavilion.cpp)
ADD_EXE(templates_cylindrical_folding_5_two_hinged_arch                examples/templates_cylindrical_folding_5_two_hinged_arch.cpp)
ADD_EXE(templates_cylindrical_folding_7_a_frame                        examples/templates_cylindrical_folding_7_a_frame.cpp)
ADD_EXE(templates_cylindrical_folding_8_groin_vault                    examples/templates_cylindrical_folding_8_groin_vault.cpp)
ADD_EXE(templates_cylindrical_folding_9_pavilion_vault                 examples/templates_cylindrical_folding_9_pavilion_vault.cpp)
ADD_EXE(templates_cylindrical_folding_12_octagon_vault                 examples/templates_cylindrical_folding_12_octagon_vault.cpp)
ADD_EXE(templates_cylindrical_folding_13_curved_folded_beam            examples/templates_cylindrical_folding_13_curved_folded_beam.cpp)
ADD_EXE(templates_cylindrical_folding_14_corner_fan                    examples/templates_cylindrical_folding_14_corner_fan.cpp)
ADD_EXE(templates_cylindrical_folding_16_cylinder_carving              examples/templates_cylindrical_folding_16_cylinder_carving.cpp)
ADD_EXE(templates_cylindrical_folding_17_cylinder_carving_rings        examples/templates_cylindrical_folding_17_cylinder_carving_rings.cpp)
ADD_EXE(templates_developable_folding_1_curved_fold                    examples/templates_developable_folding_1_curved_fold.cpp)
ADD_EXE(templates_developable_folding_2_curved_crease_unfolding        examples/templates_developable_folding_2_curved_crease_unfolding.cpp)
ADD_EXE(templates_developable_folding_3_unfolding_sequence             examples/templates_developable_folding_3_unfolding_sequence.cpp)
ADD_EXE(templates_developable_folding_4_crease_quadrants               examples/templates_developable_folding_4_crease_quadrants.cpp)
ADD_EXE(templates_developable_folding_5_synclastic_unfolding           examples/templates_developable_folding_5_synclastic_unfolding.cpp)
ADD_EXE(templates_developable_folding_6_cellular_tube_vault            examples/templates_developable_folding_6_cellular_tube_vault.cpp)
ADD_EXE(templates_developable_folding_9_alternating_unfolding          examples/templates_developable_folding_9_alternating_unfolding.cpp)
ADD_EXE(templates_developable_folding_11_corrugated_dome               examples/templates_developable_folding_11_corrugated_dome.cpp)
ADD_EXE(templates_developable_folding_12_corrugated_funnel             examples/templates_developable_folding_12_corrugated_funnel.cpp)
ADD_EXE(templates_developable_folding_13_space_curve_fold             examples/templates_developable_folding_13_space_curve_fold.cpp)
ADD_EXE(templates_developable_folding_14_curved_miura                 examples/templates_developable_folding_14_curved_miura.cpp)
ADD_EXE(templates_developable_folding_15_smooth_space_curve_fold      examples/templates_developable_folding_15_smooth_space_curve_fold.cpp)
ADD_EXE(templates_cross_1_vda_mesh               examples/templates_cross_1_vda_mesh.cpp)
ADD_EXE(templates_cross_2_assembly               examples/templates_cross_2_assembly.cpp)
ADD_EXE(templates_cross_3_cardboard_shell        examples/templates_cross_3_cardboard_shell.cpp)
ADD_EXE(templates_module_1_wall                  examples/templates_module_1_wall.cpp)
ADD_EXE(templates_module_2_cassette_shell         examples/templates_module_2_cassette_shell.cpp)
ADD_EXE(templates_module_3_cassette_house         examples/templates_module_3_cassette_house.cpp)
ADD_EXE(templates_module_4_room_module            examples/templates_module_4_room_module.cpp)
ADD_EXE(templates_module_5_module_block           examples/templates_module_5_module_block.cpp)
ADD_EXE(templates_module_6_bank_pavilion          examples/templates_module_6_bank_pavilion.cpp)
ADD_EXE(templates_module_7_module_types           examples/templates_module_7_module_types.cpp)
ADD_EXE(templates_module_8_open_module            examples/templates_module_8_open_module.cpp)
ADD_EXE(templates_module_9_stacked_modules        examples/templates_module_9_stacked_modules.cpp)
ADD_EXE(templates_module_10_module_rack           examples/templates_module_10_module_rack.cpp)
ADD_EXE(templates_module_11_module_frame          examples/templates_module_11_module_frame.cpp)
ADD_EXE(templates_module_12_module_levels         examples/templates_module_12_module_levels.cpp)
ADD_EXE(templates_module_13_module_corridor       examples/templates_module_13_module_corridor.cpp)
ADD_EXE(templates_module_14_wet_room              examples/templates_module_14_wet_room.cpp)
ADD_EXE(templates_timber_floor_1_structures          examples/templates_timber_floor_1_structures.cpp)
ADD_EXE(templates_timber_floor_2_spans               examples/templates_timber_floor_2_spans.cpp)
ADD_EXE(templates_timber_floor_3_joints              examples/templates_timber_floor_3_joints.cpp)
ADD_EXE(templates_timber_floor_4_earth               examples/templates_timber_floor_4_earth.cpp)
ADD_EXE(templates_grid_1_bay_framing       examples/templates_grid_1_bay_framing.cpp)
ADD_EXE(templates_grid_2_footprints        examples/templates_grid_2_footprints.cpp)
ADD_EXE(templates_grid_3_facades           examples/templates_grid_3_facades.cpp)
ADD_EXE(templates_grid_4_developed_facade  examples/templates_grid_4_developed_facade.cpp)
ADD_EXE(templates_grid_5_multistorey       examples/templates_grid_5_multistorey.cpp)
ADD_EXE(templates_grid_6_beam_grids        examples/templates_grid_6_beam_grids.cpp)
ADD_EXE(templates_grid_7_slabs             examples/templates_grid_7_slabs.cpp)
ADD_EXE(templates_frame_1_portal_frames    examples/templates_frame_1_portal_frames.cpp)
ADD_EXE(templates_frame_2_tiered_frames    examples/templates_frame_2_tiered_frames.cpp)
ADD_EXE(templates_frame_3_vierendeel_frames examples/templates_frame_3_vierendeel_frames.cpp)
ADD_EXE(templates_frame_4_box_frames       examples/templates_frame_4_box_frames.cpp)
ADD_EXE(templates_truss_1_pratt               examples/templates_truss_1_pratt.cpp)
ADD_EXE(templates_truss_5_carpentry_assembly examples/templates_truss_5_carpentry_assembly.cpp)
ADD_EXE(templates_truss_2_library             examples/templates_truss_2_library.cpp)
ADD_EXE(templates_truss_3_bow                 examples/templates_truss_3_bow.cpp)
ADD_EXE(templates_truss_4_custom_wireframe          examples/templates_truss_4_custom_wireframe.cpp)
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
ADD_EXE(element_edge_straight_column_session           examples/elements/element_edge_straight_column_session.cpp)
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
ADD_EXE(element_edge_straight_sections                      examples/elements/element_edge_straight_sections.cpp)
ADD_EXE(templates_floor_1_floorguide     examples/templates_floor_1_floorguide.cpp)
ADD_EXE(templates_loft_panels_1_datasets examples/templates_loft_panels_1_datasets.cpp)
ADD_EXE(templates_floor_2_column_model   examples/templates_floor_2_column_model.cpp)
ADD_EXE(templates_floor_3_contacts       examples/templates_floor_3_contacts.cpp)
ADD_EXE(templates_floor_7_contacts_cantilevers examples/templates_floor_7_contacts_cantilevers.cpp)
ADD_EXE(templates_floor_8_rectangle      examples/templates_floor_8_rectangle.cpp)
ADD_EXE(templates_floor_9_orientation    examples/templates_floor_9_orientation.cpp)


ADD_EXE(templates_vault_1_arch           examples/templates_vault_1_arch.cpp)
ADD_EXE(templates_vault_2_barrel         examples/templates_vault_2_barrel.cpp)
ADD_EXE(templates_vault_4_dome           examples/templates_vault_4_dome.cpp)
ADD_EXE(templates_vault_5_wall           examples/templates_vault_5_wall.cpp)
ADD_EXE(templates_vault_6_cross_vault    examples/templates_vault_6_cross_vault.cpp)
ADD_EXE(templates_vault_7_cloister_vault examples/templates_vault_7_cloister_vault.cpp)
ADD_EXE(templates_vault_9_gothic_ribbed_vault examples/templates_vault_9_gothic_ribbed_vault.cpp)
ADD_EXE(templates_vault_10_surface_subdivisions examples/templates_vault_10_surface_subdivisions.cpp)
ADD_EXE(templates_vault_11_shifted_facets examples/templates_vault_11_shifted_facets.cpp)
ADD_EXE(templates_vault_13_calgary_dual_shell examples/templates_vault_13_calgary_dual_shell.cpp)

ADD_EXE(templates_tiling_1_oculus_vault  examples/templates_tiling_1_oculus_vault.cpp)

ADD_EXE(templates_plaited_1_flat_floor   examples/templates_plaited_1_flat_floor.cpp)
ADD_EXE(templates_plaited_2_arch         examples/templates_plaited_2_arch.cpp)
ADD_EXE(templates_plaited_3_dome         examples/templates_plaited_3_dome.cpp)
ADD_EXE(templates_plaited_4_hotwire_blocks examples/templates_plaited_4_hotwire_blocks.cpp)
ADD_EXE(templates_plaited_5_reciprocal_arch examples/templates_plaited_5_reciprocal_arch.cpp)

ADD_EXE(templates_vidy_1_main_mesh       examples/templates_vidy_1_main_mesh.cpp)
ADD_EXE(templates_vidy_2_offset_mesh     examples/templates_vidy_2_offset_mesh.cpp)
ADD_EXE(templates_vidy_3_panels          examples/templates_vidy_3_panels.cpp)
ADD_EXE(templates_vidy_4_section_joints  examples/templates_vidy_4_section_joints.cpp)
ADD_EXE(templates_vidy_5_parametric      examples/templates_vidy_5_parametric.cpp)
ADD_EXE(templates_vidy_6_origami_shapes  examples/templates_vidy_6_origami_shapes.cpp)

ADD_EXE(templates_delorme_1_arch_detail  examples/templates_delorme_1_arch_detail.cpp)
ADD_EXE(templates_delorme_2_barrel_vault examples/templates_delorme_2_barrel_vault.cpp)
ADD_EXE(templates_delorme_3_dome         examples/templates_delorme_3_dome.cpp)
ADD_EXE(templates_delorme_4_crossed_vault examples/templates_delorme_4_crossed_vault.cpp)

# Documentation: `cmake --build build --target docs` writes build/docs/html from the headers'
# docstrings, src/docs.md as the main page (its Mermaid fences rendered by the footer) and
# docs/examples.md, docs/elements.md with a page per element under docs/elements, docs/templates.md and a page per
# template family under docs/templates (their pictures under docs/images, the floor's beside its page in docs/templates/floor); Doxygen only.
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
    set(DOXYGEN_HTML_EXTRA_FILES
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/app.js
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/icons.svg
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/hero.mp4
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/hero_2x.mp4
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/hero_small.mp4
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/doxygen/hero.webp
        ${WOOD_DOC_EXTRA_IMAGES}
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
    doxygen_add_docs(docs
        ${CMAKE_CURRENT_SOURCE_DIR}/src/docs.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/wood_kernel.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/elements.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/elements
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/joint_library_todo.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/templates.md
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/templates
        ${CMAKE_CURRENT_SOURCE_DIR}/docs/examples.md
        ${CMAKE_CURRENT_SOURCE_DIR}/src/joinery_solver
        ${CMAKE_CURRENT_SOURCE_DIR}/src/templates
        COMMENT "Doxygen: build/docs/html"
    )
    add_custom_target(wood_doc_examples
        COMMAND ${CMAKE_COMMAND} -DWOOD_EXAMPLES_DIR=${CMAKE_CURRENT_SOURCE_DIR}/examples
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
