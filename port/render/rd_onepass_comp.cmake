# rd_onepass_comp.cmake: the shadow composites in one pass (rd_onepass_comp.c,
# rd_onepass_comp.h; docs/port/PIPELINES.md, "The one-pass
# blend"; issue 179), included from rd_onepass.cmake after its sources (a file of
# its own: port/render/CMakeLists.txt is near the 256 KiB cap,
# tools/check_no_rom.sh).
target_sources(ico_render PRIVATE rd_onepass_comp.c)

# rd_onepass_comp_test (test/rd_onepass_comp_test.c, CPU): a composite's pair as
# the planner and rd__expand_no_dual make it without dual-source blending taken
# (rd_opc_why) at As 0..128 and refused alone above it, under FBA, PABE, FIX,
# Z GREATER with Z write, two samples, with the blend not in use, its
# pipelines not made, at the judge's off arm; a pass that is not such a pair
# not counted; the one-pass key (mask RGBA, RD_NODUAL_ONEPASS) of the
# composites' own entry's form with its twin (rd_comp_spec_key_form), the
# sabotage's key without the bit outside it; the reasons' words; without a
# device the take leaves a pair as it is
add_executable(rd_onepass_comp_test test/rd_onepass_comp_test.c)
target_include_directories(rd_onepass_comp_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                        "${CMAKE_SOURCE_DIR}/port/rhi"
                                                        "${CMAKE_SOURCE_DIR}/port/shaders"
                                                        "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(rd_onepass_comp_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rd_onepass_comp_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_onepass_comp_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_onepass_comp COMMAND rd_onepass_comp_test)
endif()

# rd_onepass_comp_ab (test/rd_onepass_comp_ab.cmake): the fixtures of
# test/fixtures/lists/comp_spec.txt (the shadow fixtures, fx-mali-frame among
# them) at the Mali reporter's class (docs/port/TESTING.md's mali fakes: no
# dual-source blending) at 1x presented at 1612x720, the one-pass blend on
# without its check (ICO_RD_ONEPASS=plain) in both arms, the composites' pairs
# taken against left in two passes (ICO_RD_ONEPASS_COMP=0), the
# composites by their own entry (ICO_RD_COMP_SPEC=1) and by sprite_ps
# (ICO_RD_COMP_SPEC=0), each on the whole frame and on the frame cut after
# list 3 (--nop on lists 4 to 12: the fog of list 4 or the effects of lists
# 7 and 8 store SCENE's alpha again, so only the cut frame shows the alpha a
# composite stores): every PNG byte for byte, the same passes and traffic
# (loads, stores, clears), the draws fewer by 1 to the composites taken (the
# run's count holds the self-tests' replays too), arm 0 taking none, and over
# the list at least one composite in one pass at each setting and frame (the
# path ran); rd_onepass_comp_sabotage (ICO_RD_ONEPASS_SABOTAGE=comp in arm 1:
# the taken pair's key without the constant's factor, its alpha f/128), on
# the cut frame alone: some PNG differs on every fixture with a volume where
# a composite was taken (the mutation caught).  No device: SKIP.
include(rd_fixture.cmake)
if(ICO_RUN_TESTS AND TARGET rd_replay_tool)
    set(_opc_env "")
    if(ICO_SANITIZE MATCHES "address")
        list(APPEND _opc_env "ASAN_OPTIONS=detect_leaks=0")
    endif()
    foreach(_opc ab sabotage)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/onepass_comp_${_opc}")
        set(_opc_sab "")
        if(_opc STREQUAL "sabotage")
            set(_opc_sab -DSABOTAGE=1)
        endif()
        add_test(NAME rd_onepass_comp_${_opc}
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rd_replay_tool>
                         -DFIXTURE_TOOL=$<TARGET_FILE:rd_fixture_tool>
                         "-DFIXTURES=${ICO_FIXTURE_DIR}" "-DFIXTURE_HELPERS=${ICO_FIXTURE_HELPERS}"
                         "-DLIST=${ICO_FIXTURE_DIR}/lists/comp_spec.txt"
                         "-DOUT=${CMAKE_CURRENT_BINARY_DIR}/onepass_comp_${_opc}"
                         ${_opc_sab} -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rd_onepass_comp_ab.cmake")
        set_tests_properties(rd_onepass_comp_${_opc} PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             TIMEOUT 7200)
        if(_opc_env)
            set_tests_properties(rd_onepass_comp_${_opc} PROPERTIES ENVIRONMENT "${_opc_env}")
        endif()
    endforeach()
endif()
