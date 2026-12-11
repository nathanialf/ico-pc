# rd_try_rows.cmake: the rc bench's experiment rows (rd_try_rows.c, rd_try_rows.h;
# docs/port/RENDER_PERF_3.md "Experiments priced by rows"), included from rd_post_lean.cmake.
#
# rd_try_rows_test (rd_try_rows, CPU): every row's name begins "try:", "tryrev:" or "v124:" and
# says it is priced (the fog by the depth test's pair: exact), the offers on a frame without a
# device, the scale rows' factors under the tests' word, the tint's test and the one-draw passes'
# rule.
target_sources(ico_render PRIVATE rd_try_rows.c rd_try_fog_half.c)

add_executable(rd_try_rows_test test/rd_try_rows_test.c)
target_compile_options(rd_try_rows_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_try_rows_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                 "${CMAKE_SOURCE_DIR}/port/rhi"
                                                 "${CMAKE_SOURCE_DIR}/port/shaders"
                                                 "${CMAKE_SOURCE_DIR}/port/platform")
target_link_libraries(rd_try_rows_test PRIVATE ico_render)
if(NOT WIN32)
    target_link_libraries(rd_try_rows_test PRIVATE m)
endif()
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_try_rows_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_try_rows COMMAND rd_try_rows_test)
endif()

# rd_price_env.c, rd_tween_price.c: a release candidate's pricing switches (rd_price_env.h: OpenGL's
# textures first, the shadow window skipped between ticks), read only under ICO_RC_TOOLS.
# rd_price_env_test (rd_price_env, CPU): the words, the tween forms' picture rule, nothing in force
# outside a release candidate's build.
target_sources(ico_render PRIVATE rd_price_env.c rd_tween_price.c)
# rd_tween_hold.c, rd_tween_warp.c, rd_tween_math.c: the pictures between ticks made cheaper, two
# pricing units off by default (rd_tween.h: the shadow levels held, the stub warp), in every build
# and dormant: a release candidate's environment or the replay tool's words alone turn them on.
# Their tests: rd_tween.cmake (included from rd_replay_tool_fixtures.cmake).
target_sources(ico_render PRIVATE rd_tween_hold.c rd_tween_warp.c rd_tween_math.c)
# rd_blind.c: the blind test's rows on the renderer's side (rd_blind.h: pairsall, tweenholdany,
# v124pic and tweenhold's arm), the arms' word taken at a tick's first picture; in every build and
# dormant, the rows' switches a release candidate's alone.
# rd_blind (rd_blind_test, no device): every row of port/platform/blind_rows.h but glowhold on the
# renderer's side; each row's arm B, once taken, the form its environment switch gives, arm A the
# picture as it is, -1 nothing; nothing taken before the latch; in an rc build through the rows'
# own switches.  The rows on frames: rd_blind_ab.cmake (from rd_tween.cmake).
target_sources(ico_render PRIVATE rd_blind.c)
add_executable(rd_blind_test test/rd_blind_test.c)
target_compile_options(rd_blind_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_blind_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                 "${CMAKE_SOURCE_DIR}/port/platform"
                                                 "${CMAKE_SOURCE_DIR}/port/rhi"
                                                 "${CMAKE_SOURCE_DIR}/port/shaders")
target_link_libraries(rd_blind_test PRIVATE ico_render)
if(COMMAND ico_copy_sdl3_dll)
    ico_copy_sdl3_dll(rd_blind_test)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME rd_blind COMMAND rd_blind_test)
    # rd_blind_frames (a device, 77 without): pairsall and v124pic on a synthetic shadow scene
    # (rd_blind_test.c says which); the validation layer where present, as rd_volume_bounds.cmake
    add_test(NAME rd_blind_frames COMMAND rd_blind_test frames)
    set(_bl_env "")
    if(NOT WIN32 AND EXISTS "${ICO_DEPS_DIR}/vulkan-validation/VkLayer_khronos_validation.json")
        set(_bl_env "VK_ADD_LAYER_PATH=${ICO_DEPS_DIR}/vulkan-validation" "ICO_VK_VALIDATION=1")
    endif()
    if(ICO_SANITIZE MATCHES "address")
        list(APPEND _bl_env "ASAN_OPTIONS=detect_leaks=0")
    endif()
    set_tests_properties(rd_blind_frames PROPERTIES SKIP_RETURN_CODE 77)
    if(_bl_env)
        set_tests_properties(rd_blind_frames PROPERTIES ENVIRONMENT "${_bl_env}")
    endif()
endif()

add_executable(rd_price_env_test test/rd_price_env_test.c rd_price_env.c)
target_compile_options(rd_price_env_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_include_directories(rd_price_env_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
if(ICO_RUN_TESTS)
    add_test(NAME rd_price_env COMMAND rd_price_env_test)
endif()
