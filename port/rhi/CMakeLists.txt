# port/rhi/CMakeLists.txt: the render hardware interface's backends and
# their tests.
#
# Libraries:
#   ico_rhi_vulkan  the Vulkan backend (option ICO_RHI_VULKAN, default ON)
#   ico_rhi_d3d12   the D3D12 backend (option ICO_RHI_D3D12, default ON for
#                   64-bit Windows: the win-x64 and win-x64-clang presets)
#   ico_rhi_d3d11   the Direct3D 11 backend (option ICO_RHI_D3D11, default ON
#                   for 64-bit Windows; compile-only in v0.8.6: it has not
#                   run on any Windows machine)
#   ico_rhi_opengl  the OpenGL backend (option ICO_RHI_OPENGL, default ON on
#                   the desktop targets other than Apple's; built where SDL3
#                   is found: its context and every entry point come
#                   through SDL, no GL library is linked), and its OpenGL ES
#                   profile (option ICO_RHI_OPENGL_ES: the same library, a
#                   second backend table registered on Linux and Android)
#   ico_rhi         rhi_backend.c, the rhi.h entry points forwarded to the
#                   backend rhi_create_backend selects; links the backends
#   ico_rhi_vk      what port/render and the shader tests link (the name
#                   predates the second backend): ico_rhi
# Each backend is compiled with RHI_BACKEND_PREFIX (rhi_backend_names.h).
# Apple targets link MoltenVK directly, with its bundled Vulkan headers,
# instead of compiling volk. cmake/IcoMoltenVK.cmake selects the SDK slice;
# tools/fetch_moltenvk.sh also builds the target's static SDL3.
#
# Dependencies come from tools/fetch_deps.sh (tools/toolchain/deps/):
# Vulkan-Headers and volk (the backend loads libvulkan / vulkan-1.dll at run
# time, so nothing links against a Vulkan import library) and SDL3 for the
# window surface. Without the Vulkan pieces the Vulkan backend is left out;
# without SDL3 the backends are built headless-only (rhi_init with a window
# fails). The D3D12 backend uses the mingw-w64 toolchain's own d3d12.h,
# dxgi1_6.h and libdxguid.a, and loads d3d12.dll and dxgi.dll at run time;
# the Direct3D 11 backend its d3d11.h, d3d11_1.h, dxgi1_6.h and d3dcompiler.h,
# and loads d3d11.dll, dxgi.dll and d3dcompiler_47.dll at run time.

option(ICO_RHI_VULKAN "Build the Vulkan backend of port/rhi (ico_rhi_vulkan)" ON)
option(ICO_RHI_MOLTENVK "Link the Vulkan backend to MoltenVK on Apple platforms" ${APPLE})
if(ICO_RHI_MOLTENVK)
    include("${CMAKE_SOURCE_DIR}/cmake/IcoMoltenVK.cmake")
endif()
set(_ico_d3d12_default OFF)
if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(_ico_d3d12_default ON)
endif()
option(ICO_RHI_D3D12 "Build the D3D12 backend of port/rhi (ico_rhi_d3d12; Windows only)"
       ${_ico_d3d12_default})
# The Direct3D 11 backend (port/rhi/d3d11, ico_rhi_d3d11, prefix d3d11): on
# by default where D3D12 is (64-bit Windows). It compiles the embedded HLSL
# at run time (d3d11/d3d11_shader.c), so the shader table carries the
# sources with it (cmake/IcoShaders.cmake ICO_SHADERS_HLSL_SOURCE).
option(ICO_RHI_D3D11 "Build the Direct3D 11 backend of port/rhi (ico_rhi_d3d11; Windows only)"
       ${_ico_d3d12_default})
# The OpenGL backend (port/rhi/gl, ico_rhi_opengl, prefix gl): OpenGL 4.3 core
# through SDL3 on Windows and Linux (docs/port/RHI.md, "OpenGL backend"); not
# on Android or Apple targets (their presets also set it OFF), and left out
# where SDL3 is not found.  It also turns the shader table's GLSL column on
# (cmake/IcoShaders.cmake ICO_SHADERS_GLSL).
set(_ico_gl_default ON)
if(ANDROID OR APPLE)
    set(_ico_gl_default OFF)
endif()
option(ICO_RHI_OPENGL "Build the OpenGL backend of port/rhi (ico_rhi_opengl)" ${_ico_gl_default})
# The OpenGL ES profile of the same library (rhi_backend_gles, "opengles"):
# on by default where ICO_RHI_OPENGL is; off by default on Android and Apple,
# where the android-arm64 preset and android/app/build.gradle turn it on (with
# ICO_SHADERS_GLSL_ES; tools/check_android_build.py keeps the two the same).
# Either option builds ico_rhi_opengl.  The dispatcher registers the ES
# table (ICO_RHI_HAVE_GLES) on Linux and Android only: a Windows build
# compiles the library with both tables (its tests keep it buildable) and
# lists no OpenGL ES (docs/port/BACKENDS.md).
option(ICO_RHI_OPENGL_ES "Build the OpenGL ES profile of port/rhi's OpenGL backend"
       ${_ico_gl_default})
set(_ico_have_gl OFF)
set(_ico_have_gl_lib OFF)
set(_ico_have_gles OFF)
set(_ico_have_d3d11 OFF)

# --- The D3D12 plan test (CPU only, every target) ------------------------------
# The D3D12 backend's header-free bookkeeping (d3d12/d3d12_plan.c): state
# transitions, descriptor rings, layouts, the DXBC signature reader; with the
# shader table (ico_shaders, port/shaders) also every game vertex shader's
# DXIL inputs against its SPIR-V locations.
add_executable(rhi_d3d12_plan_test test/rhi_d3d12_plan_test.c d3d12/d3d12_plan.c)
target_include_directories(rhi_d3d12_plan_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                           "${CMAKE_CURRENT_SOURCE_DIR}/test/shaders")
target_compile_options(rhi_d3d12_plan_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(NOT WIN32)
    target_link_libraries(rhi_d3d12_plan_test PRIVATE m)
endif()
# (the table's DXIL: not with ICO_SHADERS_DXIL=OFF, cmake/IcoShaders.cmake)
function(_ico_rhi_plan_test_shaders)
    if(TARGET ico_shaders AND ICO_SHADERS_DXIL)
        target_link_libraries(rhi_d3d12_plan_test PRIVATE ico_shaders)
        target_compile_definitions(rhi_d3d12_plan_test PRIVATE ICO_HAVE_SHADER_TABLE=1)
    endif()
endfunction()
# port/shaders is configured after port/rhi
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _ico_rhi_plan_test_shaders)
if(ICO_RUN_TESTS)
    add_test(NAME rhi_d3d12_plan COMMAND rhi_d3d12_plan_test)
endif()

# --- The Direct3D 11 shader route test (CPU only, every target) ---------------
# d3d11/d3d11_shader.c's portable part: the macros, the include lookup, the
# flat-register rule over the test shaders (rhi_test_hlsl.h, checked against
# rhi_test.hlsl) and the game's sources (the embedded ones with
# ICO_SHADERS_HLSL_SOURCE, else port/shaders' files), the cache key over the
# shader table's entries and the cache file. ico_rhi_d3d11 links the same
# file (its run-time compile).
add_executable(rhi_d3d11_shader_plan_test test/rhi_d3d11_shader_plan_test.c
               d3d11/d3d11_shader.c)
target_include_directories(rhi_d3d11_shader_plan_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                           "${CMAKE_CURRENT_SOURCE_DIR}/test/shaders")
target_compile_definitions(rhi_d3d11_shader_plan_test PRIVATE
    ICO_RHI_TEST_SHADER_DIR="${CMAKE_CURRENT_SOURCE_DIR}/test/shaders"
    ICO_GAME_SHADER_DIR="${CMAKE_SOURCE_DIR}/port/shaders"
    # the vendored shader headers the sources include by base name
    # (cmake/IcoShaders.cmake ICO_SHADER_THIRD_PARTY_DIRS; the Direct3D 11
    # sources embed them too)
    ICO_GAME_SHADER_THIRD_PARTY_DIR="${CMAKE_SOURCE_DIR}/port/third_party/fsr1")
target_compile_options(rhi_d3d11_shader_plan_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_PORT_WARNINGS})
# the table's entries (hlslFile and defines are in every table; the sources
# only with ICO_SHADERS_HLSL_SOURCE, which ico_shaders says through
# ICO_SHADERS_NO_HLSL_SOURCE)
function(_ico_rhi_d3d11_shader_test_shaders)
    if(TARGET ico_shaders)
        target_link_libraries(rhi_d3d11_shader_plan_test PRIVATE ico_shaders)
        target_compile_definitions(rhi_d3d11_shader_plan_test PRIVATE ICO_HAVE_SHADER_TABLE=1)
    endif()
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL _ico_rhi_d3d11_shader_test_shaders)
if(ICO_RUN_TESTS)
    add_test(NAME rhi_d3d11_shader_plan COMMAND rhi_d3d11_shader_plan_test
             WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# --- The OpenGL backend's GLSL inflate (CPU only, every target) ----------------
# gl/gl_glsl.c: the table's deflated GLSL back to text (miniz). Nothing links
# it into a backend yet (the OpenGL backend's own package does).
add_executable(rhi_gl_glsl_test test/rhi_gl_glsl_test.c gl/gl_glsl.c)
target_include_directories(rhi_gl_glsl_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rhi_gl_glsl_test PRIVATE ico_miniz)
target_compile_options(rhi_gl_glsl_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_glsl COMMAND rhi_gl_glsl_test)
endif()

# --- The OpenGL ES column's text (CPU only, every target) --------------------
# gl/gl_glsl.c: the ES text's inflate and its version line on an ES 3.1
# context (#version 320 es to 310 es plus the extensions it then needs), and
# gl/gl_es_bind.h's storage binding points (rhi_gl_glsl_es_test.c)
add_executable(rhi_gl_glsl_es_test test/rhi_gl_glsl_es_test.c gl/gl_glsl.c)
target_include_directories(rhi_gl_glsl_es_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rhi_gl_glsl_es_test PRIVATE ico_miniz)
target_compile_options(rhi_gl_glsl_es_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_glsl_es COMMAND rhi_gl_glsl_es_test)
endif()

# --- The OpenGL ES profile's pure parts (CPU only, every target) --------------
# gl/gl_es_needs.c (the requirements and their lines on made-up devices: a
# full 3.2 device, a 3.1 device with every extension, each hard item missing,
# no vertex storage blocks, GL_OES_gpu_shader5 alone through gl_glsl.c's 3.1
# rewrite), gl/gl_es_pixels.c (each colour format's read-back plan and the
# CPU narrowing) and gl/gl_es_iface.c (the stages' varyings paired)
# (test/rhi_gl_es_needs_test.c)
add_executable(rhi_gl_es_needs_test test/rhi_gl_es_needs_test.c gl/gl_es_needs.c
               gl/gl_es_pixels.c gl/gl_es_iface.c gl/gl_glsl.c)
target_include_directories(rhi_gl_es_needs_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(rhi_gl_es_needs_test PRIVATE ico_miniz)
target_compile_options(rhi_gl_es_needs_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_es_needs COMMAND rhi_gl_es_needs_test)
endif()

# --- How long an OpenGL driver's call may take ---------------------------------
# rhi_patience.c: the time from the GPU hang limit and the run's longest wait
# that came back, one record for the backend's waits and the window's watchdog
# (gl/gl_device.c, port/platform/window_patience.c)
add_library(ico_rhi_patience STATIC rhi_patience.c rhi_checks.c)
target_include_directories(ico_rhi_patience PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(ico_rhi_patience PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
# --- The form of the OpenGL backend's texture uploads (CPU only, every target) --
# gl/gl_upload.h: when the timed uploads move from the unpack buffer to client
# memory, on made-up times (test/rhi_gl_upload_test.c)
add_executable(rhi_gl_upload_test test/rhi_gl_upload_test.c)
target_include_directories(rhi_gl_upload_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_gl_upload_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_upload COMMAND rhi_gl_upload_test)
endif()

# --- The OpenGL backend's fence wait with a limit (CPU only, every target) -----
# gl/gl_sync_wait.c: gl_device.c's gl_wait_sync held to the GPU hang limit
# in slices with the window's pump between them, on a stub fence and a fake
# clock (rhi_gl_sync_wait_test.c).
add_executable(rhi_gl_sync_wait_test test/rhi_gl_sync_wait_test.c gl/gl_sync_wait.c)
target_link_libraries(rhi_gl_sync_wait_test PRIVATE ico_rhi_patience)
target_include_directories(rhi_gl_sync_wait_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_gl_sync_wait_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_sync_wait COMMAND rhi_gl_sync_wait_test)
endif()

# --- What an OpenGL ES window's swaps waited for (CPU only, every target)
# gl/gl_swap_watch.c: the swap interval's check in play
# (rhi_gl_swap_watch_test.c).
add_executable(rhi_gl_swap_watch_test test/rhi_gl_swap_watch_test.c gl/gl_swap_watch.c)
target_include_directories(rhi_gl_swap_watch_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_gl_swap_watch_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_swap_watch COMMAND rhi_gl_swap_watch_test)
endif()

# gl/gl_swap_note.c: the swaps' waits told apart by the frame slots' fences
# (rhi_gl_swap_note_test.c).
add_executable(rhi_gl_swap_note_test test/rhi_gl_swap_note_test.c gl/gl_swap_note.c)
target_include_directories(rhi_gl_swap_note_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_gl_swap_note_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_swap_note COMMAND rhi_gl_swap_note_test)
endif()

# --- How an OpenGL compile thread's context goes current (CPU only, every target)
# gl/gl_current.c: without a surface only for an EGL context whose display
# and OpenGL allow it, decided from the context's own kind and never from
# SDL's refusal, on a fake of SDL's make-current whose GLX driver faults on
# a NULL window once an EGL context was made (rhi_gl_current_test.c).
add_executable(rhi_gl_current_test test/rhi_gl_current_test.c gl/gl_current.c)
target_include_directories(rhi_gl_current_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_gl_current_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_current COMMAND rhi_gl_current_test)
endif()

# --- The OpenGL compile wait's CPU clocks (CPU only, every target) -----------
# gl/gl_cpu_clock.c: the rule that gives up on a compile only after the GPU
# hang limit without progress (the compile thread's CPU clock, else the
# process's other threads; issue 233), on made-up clocks, then the real
# clocks of a spinning and a sleeping thread (rhi_gl_cpu_clock_test.c).
add_executable(rhi_gl_cpu_clock_test test/rhi_gl_cpu_clock_test.c gl/gl_cpu_clock.c)
target_include_directories(rhi_gl_cpu_clock_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_gl_cpu_clock_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rhi_gl_cpu_clock_test PRIVATE Threads::Threads)
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_cpu_clock COMMAND rhi_gl_cpu_clock_test)
endif()

# gl/gl_cache_note.c: the OpenGL start's line on what keeps compiled shaders
# between runs (the driver's program binary formats; Mesa's on-disk cache on
# or off and the variables that turn it off; issue 233), CPU only.
add_executable(rhi_gl_cache_note_test test/rhi_gl_cache_note_test.c gl/gl_cache_note.c)
target_include_directories(rhi_gl_cache_note_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_gl_cache_note_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_cache_note COMMAND rhi_gl_cache_note_test)
endif()

# gl/gl_price.c: the OpenGL backends' pricing switches' words (a release
# candidate's ICO_RHI_GL_SWAP=0 and ICO_RHI_GL_L3_DEPTH=invalidate; none read
# in another build), CPU only.
add_executable(rhi_gl_price_test test/rhi_gl_price_test.c gl/gl_price.c)
target_include_directories(rhi_gl_price_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_gl_price_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_price COMMAND rhi_gl_price_test)
endif()

# gl/gl_bincache.c: the OpenGL program cache's file and rules (the key, the
# file read back whole, corrupt and truncated files dropped under fuzz, a
# driver change, a build change that drops nothing, the format before read
# once, the entries no build uses dropped, the oldest-unused eviction, the
# paths and the files of the name before), CPU only.
add_executable(rhi_gl_bincache_test test/rhi_gl_bincache_test.c gl/gl_bincache.c rhi_cache_seal.c)
target_include_directories(rhi_gl_bincache_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_gl_bincache_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_gl_bincache COMMAND rhi_gl_bincache_test)
endif()

# --- The driver version text (CPU only, every target) -----------------------
# rhi_driver_version.c: a Vulkan driverVersion as the vendor writes it (the
# adapter line of vk_device.c).
add_executable(rhi_driver_version_test test/rhi_driver_version_test.c rhi_driver_version.c)
target_include_directories(rhi_driver_version_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_driver_version_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_driver_version COMMAND rhi_driver_version_test)
endif()

# --- The render pass driver row (CPU only, every target) ---------------------
# rhi_pass_row.c: the drivers whose render passes are VkRenderPass objects
# although they offer dynamic rendering (Intel's Windows driver at Vulkan
# 1.3.215 or older), and the [dev] legacy_passes override's words
# (vk_device.c vkr_pass_row_apply).
add_executable(rhi_vk_pass_row_test test/rhi_vk_pass_row_test.c rhi_pass_row.c)
target_include_directories(rhi_vk_pass_row_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_vk_pass_row_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_vk_pass_row COMMAND rhi_vk_pass_row_test)
endif()

# --- No global queue priority asked (a source scan, every target) ------------
# rhi_vk_qprio_source (test/rhi_qprio_source.cmake): no source or header
# under port/ names the structure that asks a global priority for a queue
# (VkDeviceQueueGlobalPriorityCreateInfo, KHR and EXT): v0.11.7 asked high on
# Qualcomm's own driver under Android, v0.11.8 took it off (issues 215 and
# 123).  The lavapipe twin, rhi_vk_qprio_none, is with the Vulkan tests.
if(ICO_RUN_TESTS)
    add_test(NAME rhi_vk_qprio_source
             COMMAND "${CMAKE_COMMAND}" "-DSRC=${CMAKE_SOURCE_DIR}"
                     -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_qprio_source.cmake")
endif()

# --- The subpass read's decision and verdict (CPU only, every target) --------
# rhi_subpass_verdict.h: what a Vulkan start on VkRenderPass objects decides
# for the subpass read (the [dev] key, the route, the file, the timestamps,
# the verdict an earlier start's probe kept), the verdict file's line, its
# path beside the pipeline cache file, and a write, read and remove in the
# test's folder (vk_device.c vkr_subpass_read_decide,
# port/render/rd_subpass_probe.c).
add_executable(rhi_subpass_verdict_test test/rhi_subpass_verdict_test.c)
target_include_directories(rhi_subpass_verdict_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_subpass_verdict_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_subpass_verdict COMMAND rhi_subpass_verdict_test)
    set_tests_properties(rhi_subpass_verdict PROPERTIES WORKING_DIRECTORY
                         "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# --- The tile-based phones' rule (CPU only, every target) --------------------
# rhi_tile_rule.c: the barrier scopes and the submission wait a Vulkan start
# runs (a tile-based phone GPU, the lost starts in a row before it, the tests'
# ICO_VK_FAKE_SCOPES; issues 179 and 211), and their lines' words.
add_executable(rhi_vk_tile_rule_test test/rhi_vk_tile_rule_test.c rhi_tile_rule.c)
target_include_directories(rhi_vk_tile_rule_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_vk_tile_rule_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_vk_tile_rule COMMAND rhi_vk_tile_rule_test)
endif()

# --- The passes' attachment bytes (CPU only, every target) -------------------
# rhi_traffic.c: what each render pass asks a tile-based GPU to load, store
# and clear, from its description and its attachments' formats, and the
# texture copies' bytes (rhi_traffic.h, issue 179's performance lines): the
# bytes a texel by format and aspect, the render area clamped, MSAA, a
# read-only depth, an unknown attachment, the handle table (made, gone, the
# backward shift keeping a run reachable, forget) and the sums in RhiStats.
add_executable(rhi_traffic_test test/rhi_traffic_test.c rhi_traffic.c)
target_include_directories(rhi_traffic_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_traffic_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_traffic COMMAND rhi_traffic_test)
endif()

# rhi_ledger.c: the traffic ledger (rhi_ledger.h, the replay tool's --traffic):
# every load and store with its first later reader over made-up passes (a
# blend, a depth test, a sampler, a carrier, a kill by CLEAR, a partial area,
# a read-only depth sampled in its pass, an untouched stencil, the window).
add_executable(rhi_ledger_test test/rhi_ledger_test.c rhi_ledger.c rhi_traffic.c)
target_include_directories(rhi_ledger_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_ledger_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_ledger COMMAND rhi_ledger_test)
endif()

# --- The SPIR-V scan (CPU only, every target) --------------------------------
# vk/vk_spirv_scan.c: whether a module is a fragment shader that declares a
# storage buffer (the buffer barriers' first scopes, vk_cmd.c), over the RHI
# tests' modules and hand-built ones.
add_executable(rhi_vk_spirv_scan_test test/rhi_vk_spirv_scan_test.c vk/vk_spirv_scan.c)
target_include_directories(rhi_vk_spirv_scan_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                           "${CMAKE_CURRENT_SOURCE_DIR}/test/shaders")
target_compile_options(rhi_vk_spirv_scan_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_vk_spirv_scan COMMAND rhi_vk_spirv_scan_test)
endif()

# --- The pipeline cache's seal (CPU only, every target) ----------------------
# rhi_cache_seal.c: the bytes appended after the driver's cache data
# (vk_pipeline.c vkr_cache_write) and checked before the file is handed back
# to the driver (vkr_cache_load): a file cut short, changed or written
# without one starts the cache empty (docs/port/RHI.md).
add_executable(rhi_cache_seal_test test/rhi_cache_seal_test.c rhi_cache_seal.c)
target_include_directories(rhi_cache_seal_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_cache_seal_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_cache_seal COMMAND rhi_cache_seal_test)
endif()

# --- The render pass breadcrumb (CPU only, every target) ---------------------
# rhi_pass_crumb.c: the pass a backend last began, stored before the driver's
# begin call (vk_renderpass.c vkr_pass_begin) and printed by the crash report
# (port/platform/diag_host.c report_crash_block).  A library of its own: the
# Vulkan backend writes it, the platform layer, which links no backend, reads
# it.
add_library(ico_pass_crumb STATIC rhi_pass_crumb.c)
target_include_directories(ico_pass_crumb PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(ico_pass_crumb PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(ico_platform PUBLIC ico_pass_crumb)
add_executable(rhi_vk_pass_crumb_test test/rhi_vk_pass_crumb_test.c)
target_compile_options(rhi_vk_pass_crumb_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(rhi_vk_pass_crumb_test PRIVATE ico_pass_crumb)
if(ICO_RUN_TESTS)
    add_test(NAME rhi_vk_pass_crumb COMMAND rhi_vk_pass_crumb_test)
endif()

# --- The device table (CPU only, every target) --------------------------------
# rhi_device_table.c: the hardware rows that set renderer-internal choices
# (docs/port/DEVICE_TABLE.md), its library and its three tests.
include(rhi_device_table.cmake)

# --- The [video] adapter rules (CPU only, every target) ---------------------
# rhi_adapter.c: the exact-name match the Vulkan and Direct3D backends force
# a pick with, and the device-list line's text. Each of those backends links
# its own copy (a static library member, taken once).
add_executable(rhi_adapter_match_test test/rhi_adapter_match_test.c rhi_adapter.c
               rhi_start_note.c)
target_include_directories(rhi_adapter_match_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(rhi_adapter_match_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                       ${ICO_PORT_WARNINGS})
if(ICO_RUN_TESTS)
    add_test(NAME rhi_adapter_match COMMAND rhi_adapter_match_test)
endif()

# --- The dispatcher's backend selection (CPU only, every target) ---------------
# rhi_backend.c over fake backend tables (test/rhi_backend_select_test.c):
# the names in order, OpenGL ES last, the aliases, the OpenGL library's
# profile, and no automatic path that selects OpenGL ES; once with every
# backend's table, once with OpenGL ES alone.
set(_ico_rhi_select_sources test/rhi_backend_select_test.c rhi_backend.c rhi_traffic.c
    rhi_ledger.c rhi_fold.c rhi_start_note.c)
add_executable(rhi_backend_select_test ${_ico_rhi_select_sources})
target_compile_definitions(rhi_backend_select_test PRIVATE ICO_RHI_HAVE_VK=1 ICO_RHI_HAVE_D3D12=1
                           ICO_RHI_HAVE_GL=1 ICO_RHI_HAVE_D3D11=1 ICO_RHI_HAVE_GLES=1)
add_executable(rhi_backend_select_es_only_test ${_ico_rhi_select_sources})
target_compile_definitions(rhi_backend_select_es_only_test PRIVATE ICO_RHI_HAVE_GLES=1)
foreach(_t rhi_backend_select_test rhi_backend_select_es_only_test)
    target_include_directories(${_t} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(${_t} PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
endforeach()
if(ICO_RUN_TESTS)
    add_test(NAME rhi_backend_select COMMAND rhi_backend_select_test)
    add_test(NAME rhi_backend_select_es_only COMMAND rhi_backend_select_es_only_test)
endif()

# --- SDL3 ---------------------------------------------------------------------
# One prefix per target: the source builds for Linux x86-64 and arm64, SDL's
# mingw development release for the two Windows targets, the NDK build for
# Android arm64. SDL3_DIR is set directly
# so the cross toolchains' CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY does not
# hide the user-local prefix.
set(_ico_sdl3_prefix "")
if(ICO_RHI_MOLTENVK)
    set(_ico_sdl3_prefix "${ICO_DEPS_DIR}/sdl3/${_ico_mvk_platform}-arm64")
elseif(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(_ico_sdl3_prefix "${ICO_DEPS_DIR}/sdl3/mingw/x86_64-w64-mingw32")
elseif(ANDROID AND CMAKE_ANDROID_ARCH_ABI STREQUAL "arm64-v8a")
    # tools/fetch_android.sh's NDK build
    set(_ico_sdl3_prefix "${ICO_DEPS_DIR}/sdl3/android-arm64")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|AARCH64|arm64)$")
    set(_ico_sdl3_prefix "${ICO_DEPS_DIR}/sdl3/linux-arm64")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(_ico_sdl3_prefix "${ICO_DEPS_DIR}/sdl3/linux-x64")
endif()
if(NOT SDL3_DIR AND _ico_sdl3_prefix AND EXISTS "${_ico_sdl3_prefix}/lib/cmake/SDL3/SDL3Config.cmake")
    set(SDL3_DIR "${_ico_sdl3_prefix}/lib/cmake/SDL3" CACHE PATH "SDL3 CMake package directory")
endif()
if(ICO_RHI_MOLTENVK)
    find_package(SDL3 CONFIG REQUIRED GLOBAL COMPONENTS SDL3-static)
else()
    find_package(SDL3 CONFIG QUIET GLOBAL COMPONENTS SDL3-shared)
endif()
if(SDL3_FOUND)
    message(STATUS "ico: SDL3 ${SDL3_VERSION} from ${SDL3_DIR}")
else()
    message(STATUS "ico: SDL3 not found for this target (run tools/fetch_deps.sh); the RHI "
                   "backends are built headless-only")
endif()

# --- Vulkan headers and volk --------------------------------------------------
# Plain paths, not find_path: the cross toolchains re-root find_* searches
# into the mingw sysroot.
set(_ico_have_vk OFF)
if(ICO_RHI_VULKAN)
    if(ICO_RHI_MOLTENVK)
        set(ICO_VULKAN_INCLUDE_DIR "${ICO_MOLTENVK_ROOT}/MoltenVK/include")
    else()
        set(ICO_VULKAN_INCLUDE_DIR "${ICO_DEPS_DIR}/vulkan-headers/include" CACHE PATH
            "Vulkan-Headers include directory")
    endif()
    set(ICO_VOLK_DIR "${ICO_DEPS_DIR}/volk" CACHE PATH "volk source directory")
    if(NOT EXISTS "${ICO_VULKAN_INCLUDE_DIR}/vulkan/vulkan_core.h")
        set(ICO_VULKAN_INCLUDE_DIR "")
    endif()
    if(NOT EXISTS "${ICO_VOLK_DIR}/volk.c")
        set(ICO_VOLK_DIR "")
    endif()
    if(ICO_VULKAN_INCLUDE_DIR AND (ICO_VOLK_DIR OR ICO_RHI_MOLTENVK))
        set(_ico_have_vk ON)
    else()
        message(STATUS "ico: Vulkan RHI not built: Vulkan-Headers or volk missing under "
                       "${ICO_DEPS_DIR} (run tools/fetch_deps.sh)")
    endif()
else()
    message(STATUS "ico: Vulkan RHI disabled (ICO_RHI_VULKAN=OFF)")
endif()

# --- D3D12 headers ------------------------------------------------------------
set(_ico_have_d3d12 OFF)
if(ICO_RHI_D3D12)
    if(NOT WIN32)
        message(STATUS "ico: D3D12 RHI is Windows-only; not built for ${CMAKE_SYSTEM_NAME}")
    else()
        include(CheckIncludeFile)
        check_include_file(d3d12.h ICO_HAVE_D3D12_H)
        check_include_file(dxgi1_6.h ICO_HAVE_DXGI1_6_H)
        if(ICO_HAVE_D3D12_H AND ICO_HAVE_DXGI1_6_H)
            set(_ico_have_d3d12 ON)
        else()
            message(STATUS "ico: D3D12 RHI not built: the toolchain lacks d3d12.h or dxgi1_6.h")
        endif()
    endif()
endif()

# --- Direct3D 11 headers ------------------------------------------------------
if(ICO_RHI_D3D11)
    if(NOT WIN32)
        message(STATUS "ico: D3D11 RHI is Windows-only; not built for ${CMAKE_SYSTEM_NAME}")
    else()
        include(CheckIncludeFile)
        check_include_file(d3d11.h ICO_HAVE_D3D11_H)
        check_include_file(d3d11_1.h ICO_HAVE_D3D11_1_H)
        check_include_file(dxgi1_6.h ICO_HAVE_DXGI1_6_H)
        check_include_file(d3dcompiler.h ICO_HAVE_D3DCOMPILER_H)
        if(ICO_HAVE_D3D11_H AND ICO_HAVE_D3D11_1_H AND ICO_HAVE_DXGI1_6_H AND
           ICO_HAVE_D3DCOMPILER_H)
            set(_ico_have_d3d11 ON)
        else()
            message(STATUS "ico: D3D11 RHI not built: the toolchain lacks d3d11.h, d3d11_1.h, "
                           "dxgi1_6.h or d3dcompiler.h")
        endif()
    endif()
endif()

# --- OpenGL: SDL3 makes the context and gives the entry points ---------------
if(ICO_RHI_OPENGL OR ICO_RHI_OPENGL_ES)
    if(SDL3_FOUND AND NOT ICO_RHI_MOLTENVK)
        set(_ico_have_gl_lib ON)
        set(_ico_have_gl ${ICO_RHI_OPENGL})
        # the ES table is listed on Linux and Android only (the owner's
        # platforms for it)
        if(ICO_RHI_OPENGL_ES AND (ANDROID OR CMAKE_SYSTEM_NAME STREQUAL "Linux"))
            set(_ico_have_gles ON)
        endif()
    else()
        message(STATUS "ico: OpenGL RHI not built: it needs SDL3 for this target (run "
                       "tools/fetch_deps.sh)")
    endif()
endif()

if(NOT _ico_have_vk AND NOT _ico_have_d3d12 AND NOT _ico_have_gl_lib AND NOT _ico_have_d3d11)
    return()
endif()

set(_ico_rhi_debug_default "")
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    # Debug builds ask for the validation / debug layer even when the
    # caller's RhiDeviceDesc.debugLayers is false; ICO_VK_VALIDATION=0/1 and
    # ICO_D3D12_DEBUG=0/1 override.
    set(_ico_rhi_debug_default ICO_RHI_DEBUG_DEFAULT=1)
endif()

# --- ico_rhi_vulkan -------------------------------------------------------------
if(_ico_have_vk)
    set(_ico_vk_sources rhi_adapter.c rhi_bind_cache.c rhi_cache_seal.c rhi_driver_version.c rhi_pass_row.c rhi_tile_rule.c vk/vk_cmd.c vk/vk_device.c vk/vk_memory.c vk/vk_native.c
                        vk/vk_pipeline.c vk/vk_present_mode.c vk/vk_renderpass.c vk/vk_resource.c
                        vk/vk_spirv_scan.c vk/vk_swapchain.c vk/vk_sync.c vk/vk_tsclock.c vk/vk_range.c
                        vk/vk_glass.c vk/vk_device_table.c vk/vk_drv_time.c vk/vk_dclock.c)
    if(ANDROID)
        # the window's surface through the loader in use (a
        # driver the program loaded, or the system's)
        list(APPEND _ico_vk_sources vk/vk_surface_android.c)
    endif()
    if(ICO_DIAG179)
        # issue 179's test build's breadcrumbs (rhi_native.h rhi_vk_crumb_arm)
        list(APPEND _ico_vk_sources vk/vk_crumb.c)
    endif()
    if(NOT ICO_RHI_MOLTENVK)
        set(_ico_vk_loader_sources "${ICO_VOLK_DIR}/volk.c")
    endif()
    add_library(ico_rhi_vulkan STATIC ${_ico_vk_sources} ${_ico_vk_loader_sources})
    target_include_directories(ico_rhi_vulkan
        PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
        PRIVATE "${ICO_VOLK_DIR}" "${ICO_VULKAN_INCLUDE_DIR}")
    target_compile_definitions(ico_rhi_vulkan PRIVATE RHI_BACKEND_PREFIX=vk
                               ${_ico_rhi_debug_default})
    if(ICO_RHI_MOLTENVK)
        target_compile_definitions(ico_rhi_vulkan PRIVATE ICO_RHI_MOLTENVK=1)
        target_link_libraries(ico_rhi_vulkan PUBLIC ico_moltenvk)
    else()
        target_compile_definitions(ico_rhi_vulkan PRIVATE VK_NO_PROTOTYPES)
    endif()
    target_compile_options(ico_rhi_vulkan PRIVATE ${ICO_SEMANTIC_OPTIONS})
    set_source_files_properties(${_ico_vk_sources} PROPERTIES COMPILE_OPTIONS
                                "${ICO_PORT_WARNINGS}")
    target_link_libraries(ico_rhi_vulkan PRIVATE ${CMAKE_DL_LIBS})
    # the crash report's breadcrumb (vk_renderpass.c writes it)
    target_link_libraries(ico_rhi_vulkan PUBLIC ico_pass_crumb)
    target_link_libraries(ico_rhi_vulkan PUBLIC ico_device_table) # the rows and start-up lines
    if(SDL3_FOUND)
        target_compile_definitions(ico_rhi_vulkan PRIVATE ICO_RHI_HAVE_SDL=1)
        target_link_libraries(ico_rhi_vulkan PUBLIC SDL3::SDL3)
    endif()
endif()

# --- ico_rhi_d3d12 --------------------------------------------------------------
if(_ico_have_d3d12)
    add_library(ico_rhi_d3d12 STATIC
        rhi_adapter.c
        rhi_bind_cache.c
        d3d12/d3d12_cmd.c
        d3d12/d3d12_device.c
        d3d12/d3d12_native.c
        d3d12/d3d12_pipeline.c
        d3d12/d3d12_plan.c
        d3d12/d3d12_resource.c
        d3d12/d3d12_swapchain.c)
    target_include_directories(ico_rhi_d3d12 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(ico_rhi_d3d12 PRIVATE RHI_BACKEND_PREFIX=d3d12
                               ${_ico_rhi_debug_default})
    target_compile_options(ico_rhi_d3d12 PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    # the IIDs (IID_ID3D12Device, ...); d3d12.dll and dxgi.dll are loaded at
    # run time (d3d12_device.c)
    target_link_libraries(ico_rhi_d3d12 PRIVATE dxguid)
    target_link_libraries(ico_rhi_d3d12 PUBLIC ico_device_table) # the start-up lines
    if(SDL3_FOUND)
        target_compile_definitions(ico_rhi_d3d12 PRIVATE ICO_RHI_HAVE_SDL=1)
        target_link_libraries(ico_rhi_d3d12 PUBLIC SDL3::SDL3)
    endif()
    message(STATUS "ico: D3D12 RHI built (ico_rhi_d3d12)")
endif()

# --- ico_rhi_d3d11 --------------------------------------------------------------
# The device, the resources, the swapchain, the pipelines (d3d11_pipeline.c)
# and the command path (d3d11_cmd.c); d3d12_plan.c brings the handle pools,
# the bind group layouts and the DXBC input signature reader.
if(_ico_have_d3d11)
    add_library(ico_rhi_d3d11 STATIC
        rhi_adapter.c
        rhi_bind_cache.c
        d3d11/d3d11_cmd.c
        d3d11/d3d11_device.c
        d3d11/d3d11_pipeline.c
        d3d11/d3d11_resource.c
        d3d11/d3d11_shader.c
        d3d11/d3d11_swapchain.c
        d3d12/d3d12_plan.c)
    target_include_directories(ico_rhi_d3d11 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(ico_rhi_d3d11 PRIVATE RHI_BACKEND_PREFIX=d3d11
                               ${_ico_rhi_debug_default})
    target_compile_options(ico_rhi_d3d11 PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    # the IIDs (IID_ID3D11Device1, ...); d3d11.dll, dxgi.dll and
    # d3dcompiler_47.dll are loaded at run time (d3d11_device.c,
    # d3d11_shader.c)
    target_link_libraries(ico_rhi_d3d11 PRIVATE dxguid)
    target_link_libraries(ico_rhi_d3d11 PUBLIC ico_device_table) # the start-up lines
    if(SDL3_FOUND)
        target_compile_definitions(ico_rhi_d3d11 PRIVATE ICO_RHI_HAVE_SDL=1)
        target_link_libraries(ico_rhi_d3d11 PUBLIC SDL3::SDL3)
    endif()
    message(STATUS "ico: D3D11 RHI built (ico_rhi_d3d11)")
endif()

# --- ico_rhi_opengl -------------------------------------------------------------
# gl/gl_glsl.c inflates the shader table's GLSL with miniz (ico_miniz,
# port/data); d3d12/d3d12_plan.c gives the handle pools and the layout rules.
if(_ico_have_gl_lib)
    set(_ico_gl_sources
        rhi_bind_cache.c
        gl/gl_bincache.c
        gl/gl_binprog.c
        gl/gl_cache_note.c
        gl/gl_cmd.c
        gl/gl_compile.c
        gl/gl_read_later.c
        gl/gl_cpu_clock.c
        gl/gl_current.c
        gl/gl_device.c
        gl/gl_es_fall.c
        gl/gl_es_iface.c
        gl/gl_es_local.c
        gl/gl_es_fix.c
        gl/gl_es_needs.c
        gl/gl_es_pixels.c
        gl/gl_es_read.c
        gl/gl_es_readcopy.c
        gl/gl_glsl.c
        gl/gl_loader.c
        gl/gl_pipeline.c
        gl/gl_price.c
        gl/gl_resource.c
        gl/gl_start_screen.c
        gl/gl_swapchain.c
        gl/gl_swap_note.c
        gl/gl_swap_watch.c
        gl/gl_sync_wait.c
        gl/gl_warm.c
        gl/gl_upload.c
        rhi_cache_seal.c
        d3d12/d3d12_plan.c)
    add_library(ico_rhi_opengl STATIC ${_ico_gl_sources})
    # the build's commit (ICO_BUILD_COMMIT, "git describe --always --dirty")
    # in the program cache's file (gl/gl_binprog.c: it counts the builds, it
    # is in no entry's key): written at every build by
    # port/platform/build_commit.cmake, the header changed only with the commit
    set(_ico_gl_commit_dir "${CMAKE_CURRENT_BINARY_DIR}/gl_generated")
    add_custom_target(ico_gl_build_commit
        COMMAND "${CMAKE_COMMAND}" -DSRC=${CMAKE_SOURCE_DIR}
                -DOUT=${_ico_gl_commit_dir}/ico_build_commit.h
                -P "${CMAKE_SOURCE_DIR}/port/platform/build_commit.cmake"
        BYPRODUCTS "${_ico_gl_commit_dir}/ico_build_commit.h"
        COMMENT "Build commit (OpenGL program cache)"
        VERBATIM)
    add_dependencies(ico_rhi_opengl ico_gl_build_commit)
    target_include_directories(ico_rhi_opengl PRIVATE "${_ico_gl_commit_dir}")
    target_include_directories(ico_rhi_opengl PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(ico_rhi_opengl PRIVATE RHI_BACKEND_PREFIX=gl ICO_RHI_HAVE_SDL=1
                               ${_ico_rhi_debug_default})
    target_compile_options(ico_rhi_opengl PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(ico_rhi_opengl PUBLIC SDL3::SDL3 PRIVATE ico_miniz)
    target_link_libraries(ico_rhi_opengl PUBLIC ico_device_table) # the start-up lines
    target_link_libraries(ico_rhi_opengl PUBLIC ico_rhi_patience) # its waits' time
    # the start-up screen's layout and bar its shaderless screen draws
    # (gl/gl_start_screen.c, port/platform/start_screen.h)
    target_link_libraries(ico_rhi_opengl PUBLIC ico_start_screen)
    if(NOT WIN32)
        # d3d12_plan.c's floorf: lld does not take libm from SDL3's link line
        target_link_libraries(ico_rhi_opengl PUBLIC m)
    endif()
    message(STATUS "ico: OpenGL RHI built (ico_rhi_opengl; OpenGL listed: ${_ico_have_gl}, "
                   "OpenGL ES listed: ${_ico_have_gles})")
endif()

# --- ico_rhi: the dispatcher ----------------------------------------------------
add_library(ico_rhi STATIC rhi_backend.c rhi_traffic.c rhi_ledger.c rhi_fold.c)
target_include_directories(ico_rhi PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(ico_rhi PUBLIC ico_device_table) # the renderer's reads
target_link_libraries(ico_rhi PUBLIC ico_rhi_patience) # the window's watchdog
target_compile_options(ico_rhi PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
if(_ico_have_vk)
    target_compile_definitions(ico_rhi PRIVATE ICO_RHI_HAVE_VK=1)
    target_link_libraries(ico_rhi PUBLIC ico_rhi_vulkan)
endif()
if(_ico_have_d3d12)
    target_compile_definitions(ico_rhi PRIVATE ICO_RHI_HAVE_D3D12=1)
    target_link_libraries(ico_rhi PUBLIC ico_rhi_d3d12)
endif()
if(_ico_have_gl)
    target_compile_definitions(ico_rhi PRIVATE ICO_RHI_HAVE_GL=1)
endif()
if(_ico_have_gles)
    target_compile_definitions(ico_rhi PRIVATE ICO_RHI_HAVE_GLES=1)
endif()
if(_ico_have_gl_lib)
    target_link_libraries(ico_rhi PUBLIC ico_rhi_opengl)
endif()
if(_ico_have_d3d11)
    target_compile_definitions(ico_rhi PRIVATE ICO_RHI_HAVE_D3D11=1)
    target_link_libraries(ico_rhi PUBLIC ico_rhi_d3d11)
endif()

# port/render and port/shaders/test link ico_rhi_vk and test for it: keep
# the name, present when the Vulkan backend is (the renderer's tests need it).
if(_ico_have_vk)
    add_library(ico_rhi_vk INTERFACE)
    target_link_libraries(ico_rhi_vk INTERFACE ico_rhi)
endif()

# --- Tests ----------------------------------------------------------------------
# rhi_test_common.c: the exact-texel cells every backend must pass.
set(_ico_rhi_test_common test/rhi_test_common.c test/rhi_test_native.c test/rhi_test_stores.c
    test/rhi_test_compute.c)

if(_ico_have_vk)
    set(_ico_vk_test_env "")
    # Every rhi.h enumeration maps to a Vulkan value (static asserts plus a
    # run over the tables). Needs only the headers.
    # With rhi_backend.c's layer classifiers (no backend linked).
    add_executable(rhi_vk_enum_test test/rhi_vk_enum_test.c rhi_backend.c rhi_traffic.c rhi_ledger.c rhi_fold.c
                   rhi_start_note.c)
    target_include_directories(rhi_vk_enum_test PRIVATE "${ICO_VULKAN_INCLUDE_DIR}")
    target_compile_options(rhi_vk_enum_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})

    # The swapchain's present-mode choice (vk/vk_present_mode.c) over the
    # mode sets drivers offer; no device, no SDL.
    add_executable(rhi_vk_present_mode_test test/rhi_vk_present_mode_test.c
                   vk/vk_present_mode.c)
    target_include_directories(rhi_vk_present_mode_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               "${ICO_VOLK_DIR}" "${ICO_VULKAN_INCLUDE_DIR}")
    if(ICO_RHI_MOLTENVK)
        target_compile_definitions(rhi_vk_present_mode_test PRIVATE ICO_RHI_MOLTENVK=1)
    else()
        target_compile_definitions(rhi_vk_present_mode_test PRIVATE VK_NO_PROTOTYPES)
    endif()
    target_compile_options(rhi_vk_present_mode_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                           ${ICO_PORT_WARNINGS})

    # The memory types each allocation kind tries (vk/vk_memory.c) over
    # hand-built heap tables: the order, the small BAR window rule, the
    # fallback past a full type; no device.
    add_executable(rhi_vk_memory_test test/rhi_vk_memory_test.c vk/vk_memory.c)
    target_include_directories(rhi_vk_memory_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                               "${ICO_VOLK_DIR}" "${ICO_VULKAN_INCLUDE_DIR}")
    if(ICO_RHI_MOLTENVK)
        target_compile_definitions(rhi_vk_memory_test PRIVATE ICO_RHI_MOLTENVK=1)
    else()
        target_compile_definitions(rhi_vk_memory_test PRIVATE VK_NO_PROTOTYPES)
    endif()
    target_compile_options(rhi_vk_memory_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})

    # Headless rendering on whatever device is present (lavapipe in the
    # container); exits 77 (skipped) when there is no Vulkan device.
    add_executable(rhi_vk_test test/rhi_vk_test.c test/rhi_vk_scope.c test/rhi_vk_subpass.c
                               test/rhi_vk_drvtime.c ${_ico_rhi_test_common})
    # the thread submit cell's second thread (rhi_test_common.c threadSubmitCell)
    target_link_libraries(rhi_vk_test PRIVATE ico_thread)
    target_include_directories(rhi_vk_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/test/shaders")
    target_compile_options(rhi_vk_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(rhi_vk_test PRIVATE ico_rhi)

    # rhi_native.h (the handles external compute needs): textures granted
    # storage, the external begin/end bracket and the picture around it,
    # through the Vulkan backend on lavapipe; exits 77 without a device.
    add_executable(rhi_native_test test/rhi_native_test.c)
    target_include_directories(rhi_native_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/test/shaders"
                               "${ICO_VOLK_DIR}" "${ICO_VULKAN_INCLUDE_DIR}")
    target_compile_definitions(rhi_native_test PRIVATE VK_NO_PROTOTYPES)
    target_compile_options(rhi_native_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(rhi_native_test PRIVATE ico_rhi)

    # The window path (surface, swapchain, present, resize) through SDL's
    # offscreen video driver; needs SDL3.
    if(SDL3_FOUND)
        add_executable(rhi_vk_swapchain_test test/rhi_vk_swapchain_test.c)
        target_compile_options(rhi_vk_swapchain_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                               ${ICO_PORT_WARNINGS})
        target_link_libraries(rhi_vk_swapchain_test PRIVATE ico_rhi SDL3::SDL3)
    endif()

    # Windows: SDL3.dll beside the test programs
    if(SDL3_FOUND)
        ico_copy_sdl3_dll(rhi_vk_test rhi_native_test rhi_vk_swapchain_test)
    endif()

    if(ICO_RUN_TESTS)
        add_test(NAME rhi_vk_enum COMMAND rhi_vk_enum_test)
        add_test(NAME rhi_vk_present_mode COMMAND rhi_vk_present_mode_test)
        add_test(NAME rhi_vk_memory COMMAND rhi_vk_memory_test)
        add_test(NAME rhi_vk COMMAND rhi_vk_test)
        set_tests_properties(rhi_vk PROPERTIES SKIP_RETURN_CODE 77)
        # The validation layer tools/fetch_deps.sh unpacks, with
        # synchronisation validation on and its shader access analysis
        # (SYNCVAL_SHADER_ACCESSES_HEURISTIC: without it the checks take no
        # shader's buffer read into account, rhi_vk_scopes* below); the test
        # fails on any validation error.
        set(_ico_vvl "${ICO_DEPS_DIR}/vulkan-validation")
        if(NOT WIN32 AND EXISTS "${_ico_vvl}/VkLayer_khronos_validation.json")
            set(_ico_vk_test_env
                "VK_ADD_LAYER_PATH=${_ico_vvl};VK_KHRONOS_VALIDATION_VALIDATE_SYNC=true"
                "VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC=true")
        endif()
        if(ICO_SANITIZE MATCHES "address")
            # LeakSanitizer reports 112 bytes the Vulkan driver
            # (lavapipe/LLVM) allocates and still references when the loader
            # dlcloses it at vkDestroyInstance; with dlclose made a no-op the
            # report is gone, so the roots live in the unloaded driver, not in
            # the RHI.
            list(APPEND _ico_vk_test_env "ASAN_OPTIONS=detect_leaks=0")
        endif()
        if(_ico_vk_test_env)
            set_tests_properties(rhi_vk PROPERTIES ENVIRONMENT "${_ico_vk_test_env}")
        endif()
        # the vertex shaders' stores alone (rhi_test_stores.c; the VU record's
        # write, port/render/rd_vu_record.h), under synchronisation validation:
        # a point draw stores through a pipeline without rasterization in a
        # pass without attachments, after and before copies of the buffer,
        # read back word for word; _vk11 through VkRenderPass objects (an
        # attachment-less legacy pass, ICO_VK_FAKE_API=1.1), _global with a
        # global barrier before every pass and copy (ICO_VK_GLOBAL_BARRIERS=1:
        # the bracket's barriers recorded at once); rhi_vk_nostores: a device
        # made without vertexPipelineStoresAndAtomics
        # (ICO_VK_FAKE_NO_VERTEX_STORES=1) reports none and the bracket refuses
        add_test(NAME rhi_vk_stores COMMAND rhi_vk_test stores)
        add_test(NAME rhi_vk_stores_vk11 COMMAND rhi_vk_test stores)
        add_test(NAME rhi_vk_stores_global COMMAND rhi_vk_test stores)
        add_test(NAME rhi_vk_nostores COMMAND rhi_vk_test nostores)
        set_tests_properties(rhi_vk_stores PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_test_env}")
        set(_ico_vk_stores11_env ${_ico_vk_test_env} "ICO_VK_FAKE_API=1.1")
        set_tests_properties(rhi_vk_stores_vk11 PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_stores11_env}")
        set(_ico_vk_storesg_env ${_ico_vk_test_env} "ICO_VK_GLOBAL_BARRIERS=1")
        set_tests_properties(rhi_vk_stores_global PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_storesg_env}")
        set(_ico_vk_nostores_env ${_ico_vk_test_env} "ICO_VK_FAKE_NO_VERTEX_STORES=1")
        set_tests_properties(rhi_vk_nostores PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_nostores_env}")
        # the compute shaders' stores (rhi_test_compute.c; the VU record's
        # write where the vertex shaders cannot store), under synchronisation
        # validation: one group stores after and before copies of the
        # buffer, read back word for word, and (with vertex stores too) the
        # bind-point rule: a store draw after a dispatch binds its own group
        # again; _vk11 on a Vulkan 1.1 device (ICO_VK_FAKE_API=1.1: legacy
        # passes around the store draws), _global with every barrier
        # recorded at once (ICO_VK_GLOBAL_BARRIERS=1), _novs on a device
        # without vertexPipelineStoresAndAtomics (the Mali-G52 of issue 179:
        # the dispatches alone); rhi_vk_nocompute: a device under
        # ICO_VK_FAKE_NO_COMPUTE_STORES=1 reports none, the bracket refuses
        # and a dispatch records nothing
        add_test(NAME rhi_vk_compute COMMAND rhi_vk_test compute)
        add_test(NAME rhi_vk_compute_vk11 COMMAND rhi_vk_test compute)
        add_test(NAME rhi_vk_compute_global COMMAND rhi_vk_test compute)
        add_test(NAME rhi_vk_compute_novs COMMAND rhi_vk_test compute)
        add_test(NAME rhi_vk_nocompute COMMAND rhi_vk_test nocompute)
        set_tests_properties(rhi_vk_compute PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_test_env}")
        set_tests_properties(rhi_vk_compute_vk11 PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_stores11_env}")
        set_tests_properties(rhi_vk_compute_global PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_storesg_env}")
        set_tests_properties(rhi_vk_compute_novs PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_nostores_env}")
        set(_ico_vk_nocompute_env ${_ico_vk_test_env} "ICO_VK_FAKE_NO_COMPUTE_STORES=1")
        set_tests_properties(rhi_vk_nocompute PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_nocompute_env}")
        # the buffer barriers' first scopes (rhi_vk_scope.c; issue 179), under
        # synchronisation validation: a picture's uploads, VU record and pass
        # after the picture before's hold no fragment work
        # (RhiStats.fragmentHolds 0), a texture upload over a sampled texture
        # one, and after a fragment shader that declares a storage buffer the
        # copy and the bracket wait for fragment work; _vk11 on VkRenderPass
        # objects and the fence ring (ICO_VK_FAKE_API=1.1), _global with every
        # barrier recorded at once, _novs without vertex stores (the Mali-G52
        # of issue 179: the compute dispatches alone).  The layer's shader
        # access analysis on (SYNCVAL_SHADER_ACCESSES_HEURISTIC): without it
        # the synchronisation checks take no shader's buffer read into
        # account (layer 1.4.309: a copy over a buffer a fragment shader
        # read, with no barrier at all, passes), so they could not see the
        # write after read a fragment stage left out of a copy's first scope
        # would be; with it they report one (checked with the fragment
        # stage taken out)
        set(_ico_vk_scopes_sv "VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC=true")
        set(_ico_vk_scopes_env ${_ico_vk_test_env} ${_ico_vk_scopes_sv})
        set(_ico_vk_scopes11_env ${_ico_vk_stores11_env} ${_ico_vk_scopes_sv})
        set(_ico_vk_scopesg_env ${_ico_vk_storesg_env} ${_ico_vk_scopes_sv})
        set(_ico_vk_scopesn_env ${_ico_vk_nostores_env} ${_ico_vk_scopes_sv})
        add_test(NAME rhi_vk_scopes COMMAND rhi_vk_test scopes)
        add_test(NAME rhi_vk_scopes_vk11 COMMAND rhi_vk_test scopes)
        add_test(NAME rhi_vk_scopes_global COMMAND rhi_vk_test scopes)
        add_test(NAME rhi_vk_scopes_novs COMMAND rhi_vk_test scopes)
        set_tests_properties(rhi_vk_scopes PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopes_env};ICO_TEST_SCOPE_WANT=narrow")
        set_tests_properties(rhi_vk_scopes_vk11 PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopes11_env}")
        get_test_property(rhi_vk_scopes_vk11 LABELS _ico_scopes11_labels)
        set_tests_properties(rhi_vk_scopes_vk11 PROPERTIES LABELS "${_ico_scopes11_labels};vk11")
        set_tests_properties(rhi_vk_scopes_global PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopesg_env}")
        set_tests_properties(rhi_vk_scopes_novs PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopesn_env}")
        # the wide scopes (port/rhi/rhi_tile_rule.h; issues 179 and 211:
        # v0.11.2's, on every tile-based phone GPU by default since v0.11.4):
        # _arm on Arm's phone GPU faked (ICO_VK_FAKE_VENDOR=0x13B5, the rule's
        # alone), _wide the wide scopes faked on lavapipe
        # (ICO_VK_FAKE_SCOPES=wide), _arm_narrow Arm faked with the narrow
        # scopes faked (ICO_VK_FAKE_SCOPES=narrow: the override rules); each
        # under the same synchronisation checks, ICO_TEST_SCOPE_WANT naming
        # the scopes the device must run (rhi_vk_scopes: narrow, lavapipe is
        # not tile-based).  rhi_vk_clock_arm: the recycled slot's clock alone
        # on Arm faked: the single wait, no trace, no calibrated pair
        # (ICO_TEST_POLLED_WANT=0).  rhi_vk_scopes_mac: MoltenVK faked
        # (ICO_VK_FAKE_LIMITS=moltenvk) off iOS is a Mac, not a phone: the
        # narrow scopes (desktops keep v0.11.3's)
        set(_ico_vk_arm "ICO_VK_FAKE_VENDOR=0x13B5")
        set(_ico_vk_scopesmac_env ${_ico_vk_scopes_env} "ICO_VK_FAKE_LIMITS=moltenvk"
                                  "ICO_TEST_SCOPE_WANT=narrow")
        add_test(NAME rhi_vk_scopes_mac COMMAND rhi_vk_test scopes)
        set_tests_properties(rhi_vk_scopes_mac PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopesmac_env}")
        set(_ico_vk_scopesarm_env ${_ico_vk_scopes_env} ${_ico_vk_arm} "ICO_TEST_SCOPE_WANT=wide")
        set(_ico_vk_scopesw_env ${_ico_vk_scopes_env} "ICO_VK_FAKE_SCOPES=wide"
                                "ICO_TEST_SCOPE_WANT=wide")
        set(_ico_vk_scopesan_env ${_ico_vk_scopes_env} ${_ico_vk_arm} "ICO_VK_FAKE_SCOPES=narrow"
                                 "ICO_TEST_SCOPE_WANT=narrow")
        set(_ico_vk_clockarm_env ${_ico_vk_test_env} ${_ico_vk_arm} "ICO_TEST_POLLED_WANT=0")
        add_test(NAME rhi_vk_scopes_arm COMMAND rhi_vk_test scopes)
        add_test(NAME rhi_vk_scopes_wide COMMAND rhi_vk_test scopes)
        add_test(NAME rhi_vk_scopes_arm_narrow COMMAND rhi_vk_test scopes)
        add_test(NAME rhi_vk_clock_arm COMMAND rhi_vk_test clock)
        set_tests_properties(rhi_vk_scopes_arm PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopesarm_env}")
        set_tests_properties(rhi_vk_scopes_wide PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopesw_env}")
        set_tests_properties(rhi_vk_scopes_arm_narrow PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopesan_env}")
        set_tests_properties(rhi_vk_clock_arm PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_clockarm_env}")
        # the device table's NARROW_SCOPES (row powervr-android: v0.11.3's
        # narrow scopes on Imagination's phone GPUs alone, rhi_tile_rule.h):
        # _powervr with Imagination's phone GPU faked (ICO_VK_FAKE_VENDOR=0x1010)
        # runs the narrow scopes and list B holds no fragment work;
        # _powervr_loss the same after a lost start (ICO_LOSS_ROW=1) takes
        # the wide scopes back; _qualcomm with Qualcomm's phone GPU faked
        # keeps the wide ones (as _arm does Arm's)
        set(_ico_vk_scopespvr_env ${_ico_vk_scopes_env} "ICO_VK_FAKE_VENDOR=0x1010"
                                  "ICO_TEST_SCOPE_WANT=narrow")
        set(_ico_vk_scopespvrl_env ${_ico_vk_scopes_env} "ICO_VK_FAKE_VENDOR=0x1010"
                                   "ICO_LOSS_ROW=1" "ICO_TEST_SCOPE_WANT=wide")
        set(_ico_vk_scopesqc_env ${_ico_vk_scopes_env} "ICO_VK_FAKE_VENDOR=0x5143"
                                 "ICO_TEST_SCOPE_WANT=wide")
        add_test(NAME rhi_vk_scopes_powervr COMMAND rhi_vk_test scopes)
        add_test(NAME rhi_vk_scopes_powervr_loss COMMAND rhi_vk_test scopes)
        add_test(NAME rhi_vk_scopes_qualcomm COMMAND rhi_vk_test scopes)
        set_tests_properties(rhi_vk_scopes_powervr PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopespvr_env}")
        set_tests_properties(rhi_vk_scopes_powervr_loss PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopespvrl_env}")
        set_tests_properties(rhi_vk_scopes_qualcomm PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopesqc_env}")
        # rhi_vk_offer: the device start's read-only line of what it offers
        # for the stall diagnostics (vk_device.c vkr_offer_line, issue 123):
        # the calibrated time domains and the global queue priority
        add_test(NAME rhi_vk_offer COMMAND rhi_vk_test clock)
        set_tests_properties(rhi_vk_offer PROPERTIES SKIP_RETURN_CODE 77 PASS_REGULAR_EXPRESSION
                             "rhi_vk: offered \\(read only, nothing enabled for it\\): calibrated time domains [^;]+; global queue priority (KHR and EXT|KHR|EXT|not) offered")
        # rhi_vk_offer_timing: the same line's display timing clause (the
        # evenness line's next design, rd_even.h): whether the device offers
        # the four extensions, nothing enabled for them
        add_test(NAME rhi_vk_offer_timing COMMAND rhi_vk_test clock)
        set_tests_properties(rhi_vk_offer_timing PROPERTIES SKIP_RETURN_CODE 77 PASS_REGULAR_EXPRESSION
                             "rhi_vk: offered \\(read only, nothing enabled for it\\): calibrated time domains [^;]+; global queue priority [^;]+; the game's one queue made at priority [^;]+; display timing: VK_GOOGLE_display_timing (yes|no), VK_EXT_present_timing (yes|no), VK_KHR_present_id (yes|no), VK_KHR_present_wait (yes|no)")
        # rhi_vk_pipeline_stats: the device start's read-only line whether
        # the device offers pipeline statistics queries (vk_device.c, issue
        # 179: list 0's vertex against fragment work; nothing enabled)
        add_test(NAME rhi_vk_pipeline_stats COMMAND rhi_vk_test clock)
        set_tests_properties(rhi_vk_pipeline_stats PROPERTIES SKIP_RETURN_CODE 77 PASS_REGULAR_EXPRESSION
                             "rhi_vk: pipeline statistics: (offered|not offered) \\(read only, nothing enabled")
        # VK_EXT_memory_budget's numbers in rhi_get_stats (videoMem*):
        # rhi_vk_budget on lavapipe (consistent; a budget where offered),
        # rhi_vk_budget_phone with Arm's phone GPU faked: none (not asked)
        add_test(NAME rhi_vk_budget COMMAND rhi_vk_test budget)
        add_test(NAME rhi_vk_budget_phone COMMAND rhi_vk_test budget)
        set(_ico_vk_budget_env ${_ico_vk_test_env} "ICO_TEST_BUDGET_WANT=")
        set(_ico_vk_budgetph_env ${_ico_vk_test_env} ${_ico_vk_arm} "ICO_TEST_BUDGET_WANT=0")
        set_tests_properties(rhi_vk_budget PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_budget_env}")
        set_tests_properties(rhi_vk_budget_phone PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_budgetph_env}")
        # a pass's own colour read in it with a depth target bound
        # (rhi_vk_subpass.c, DATE's stencil setup's shape) under
        # synchronisation validation with the shader access analysis on:
        # rhi_vk_subpass through dynamic rendering's local read; _vk11, _vk10
        # (with all-static pipelines) and _mali_vk11 (the Mali-G52's 1.1
        # limits) through the VkRenderPass path's subpass read, an
        # experiment off by default, turned on by ICO_VK_SUBPASS_READ=1 ([dev]
        # subpass_read = on: the colour also input attachment 0, a by-region
        # self-dependency, GENERAL); _vk11_off the 1.1 profile as shipped (the
        # read off, no local read: the cell not run); _legacy on VkRenderPass
        # objects of a 1.4 device as the Intel row gives them (off, the cell
        # not run), and with ICO_VK_SUBPASS_READ=1 (_legacy_on) the read on
        # them.  ICO_TEST_SUBPASS_WANT: the cell fails unless the read is on
        # (1) or off (0) as named
        set(_ico_vk_subpass_on "ICO_VK_SUBPASS_READ=1" "ICO_TEST_SUBPASS_WANT=1")
        set(_ico_vk_subpass11_env ${_ico_vk_scopes11_env} ${_ico_vk_subpass_on})
        set(_ico_vk_subpass11o_env ${_ico_vk_scopes11_env} "ICO_TEST_SUBPASS_WANT=0")
        set(_ico_vk_subpass10_env ${_ico_vk_scopes_env} "ICO_VK_FAKE_API=1.0"
                                  "ICO_VK_FAKE_NO_DYNAMIC=1" ${_ico_vk_subpass_on})
        set(_ico_vk_subpassm_env ${_ico_vk_scopes11_env} "ICO_VK_FAKE_LIMITS=mali"
                                 ${_ico_vk_subpass_on})
        set(_ico_vk_subpassl_env ${_ico_vk_scopes_env} "ICO_VK_LEGACY_PASSES=1"
                                 "ICO_TEST_SUBPASS_WANT=0")
        set(_ico_vk_subpasslo_env ${_ico_vk_scopes_env} "ICO_VK_LEGACY_PASSES=1"
                                  ${_ico_vk_subpass_on})
        foreach(_sp IN ITEMS "|${_ico_vk_scopes_env}" "_vk11|${_ico_vk_subpass11_env}"
                             "_vk11_off|${_ico_vk_subpass11o_env}"
                             "_vk10|${_ico_vk_subpass10_env}" "_mali_vk11|${_ico_vk_subpassm_env}"
                             "_legacy|${_ico_vk_subpassl_env}"
                             "_legacy_on|${_ico_vk_subpasslo_env}")
            string(FIND "${_sp}" "|" _spi)
            string(SUBSTRING "${_sp}" 0 ${_spi} _spn)
            math(EXPR _spi "${_spi} + 1")
            string(SUBSTRING "${_sp}" ${_spi} -1 _spe)
            add_test(NAME rhi_vk_subpass${_spn} COMMAND rhi_vk_test subpass)
            set_tests_properties(rhi_vk_subpass${_spn} PROPERTIES SKIP_RETURN_CODE 77
                                 ENVIRONMENT "${_spe}")
        endforeach()
        # rhi_vk_subpass_verdict (test/rhi_vk_subpass_verdict.cmake): the
        # read decided by its verdict file on the 1.1 profile with no [dev]
        # key (ICO_VK_SUBPASS_VERDICT names the file the game keeps beside
        # its pipeline cache): none, on for the probe with the mark written
        # and taken away again at a clean shutdown that never probed; kept,
        # on without a probe; the mark of a start that ended inside its
        # probe, off and refused for good in the file; refused, off; another
        # driver's verdict, the probe again
        add_test(NAME rhi_vk_subpass_verdict
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rhi_vk_test>
                         "-DFILE=${CMAKE_CURRENT_BINARY_DIR}/rhi_vk_subpass_verdict.txt"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_vk_subpass_verdict.cmake")
        set_tests_properties(rhi_vk_subpass_verdict PROPERTIES SKIP_REGULAR_EXPRESSION "SKIP:"
                             ENVIRONMENT "${_ico_vk_scopes11_env}")
        foreach(_spn _vk11 _vk11_off _mali_vk11 _verdict)
            get_test_property(rhi_vk_subpass${_spn} LABELS _ico_sp_labels)
            set_tests_properties(rhi_vk_subpass${_spn} PROPERTIES LABELS "${_ico_sp_labels};vk11")
        endforeach()
        get_test_property(rhi_vk_subpass_vk10 LABELS _ico_sp_labels)
        set_tests_properties(rhi_vk_subpass_vk10 PROPERTIES LABELS "${_ico_sp_labels};vk10")
        # the driver's recording time (rhi_vk_drvtime.c; vk/vk_drv_time.h) under
        # the same synchronisation checks: the first picture after the device's
        # start timed and every eighth after it, the calls by kind as the
        # backend's own counts of the picture, the list's end on another thread
        # not counted, the tests' mutation (the draws made, not counted) caught
        # by the check; _mali_vk11 on the Mali-G52's 1.1 limits (VkRenderPass
        # objects: the pass calls vkCmdBeginRenderPass and vkCmdEndRenderPass)
        add_test(NAME rhi_vk_driver_time COMMAND rhi_vk_test drivertime)
        add_test(NAME rhi_vk_driver_time_mali_vk11 COMMAND rhi_vk_test drivertime)
        set(_ico_vk_drvm_env ${_ico_vk_scopes11_env} "ICO_VK_FAKE_LIMITS=mali")
        set_tests_properties(rhi_vk_driver_time PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_scopes_env}")
        set_tests_properties(rhi_vk_driver_time_mali_vk11 PROPERTIES SKIP_RETURN_CODE 77
                             ENVIRONMENT "${_ico_vk_drvm_env}")
        get_test_property(rhi_vk_driver_time_mali_vk11 LABELS _ico_dt_labels)
        set_tests_properties(rhi_vk_driver_time_mali_vk11 PROPERTIES LABELS "${_ico_dt_labels};vk11")
        # rhi_native.h on the same layer setup (a validation message fails it)
        add_test(NAME rhi_native COMMAND rhi_native_test)
        set_tests_properties(rhi_native PROPERTIES SKIP_RETURN_CODE 77)
        if(_ico_vk_test_env)
            set_tests_properties(rhi_native PROPERTIES ENVIRONMENT "${_ico_vk_test_env}")
        endif()
        # the same cells on a device made without dualSrcBlend
        # (the hook clears the feature at device creation); its own directory
        # for the pipeline cache file, which rhi_vk writes beside itself
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/nodual")
        add_test(NAME rhi_vk_nodual COMMAND rhi_vk_test
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/nodual")
        set(_ico_vk_nodual_env ${_ico_vk_test_env} "ICO_VK_FAKE_NO_DUAL=1")
        set_tests_properties(rhi_vk_nodual PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_nodual_env}")
        # the cells under the rule of one compile at a time
        # (ICO_VK_FAKE_SERIAL=1, vk_pipeline.c, issue 188): one compile
        # thread, the lock around module and pipeline creation, a creation on
        # the test's thread beside the background set
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/serial")
        add_test(NAME rhi_vk_serial COMMAND rhi_vk_test
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/serial")
        set(_ico_vk_serial_env ${_ico_vk_test_env} "ICO_VK_FAKE_SERIAL=1")
        set_tests_properties(rhi_vk_serial PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_serial_env}")
        # the cells with the bind cache off (ICO_RHI_BIND_CACHE=0,
        # rhi_bind_cache.c): every bind recorded as given, the same pictures,
        # no skip counted (rhi_test_common.c bindCacheCell, dynamicCell)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/nobindcache")
        add_test(NAME rhi_vk_nobindcache COMMAND rhi_vk_test
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/nobindcache")
        set(_ico_vk_nobindcache_env ${_ico_vk_test_env} "ICO_RHI_BIND_CACHE=0")
        set_tests_properties(rhi_vk_nobindcache PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_nobindcache_env}")
        # the D24S8 depth-stencil fallback (ICO_VK_FAKE_D24S8=1)
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/d24s8")
        add_test(NAME rhi_vk_d24s8 COMMAND rhi_vk_test
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/d24s8")
        set(_ico_vk_d24s8_env ${_ico_vk_test_env} "ICO_VK_FAKE_D24S8=1")
        set_tests_properties(rhi_vk_d24s8 PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_d24s8_env}")
        # the cells on a Mali-G68's limits, as a phone has them
        # (ICO_VK_FAKE_LIMITS=mali), then the limits cell: what goes past
        # them is refused by the limit's name
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mali")
        add_test(NAME rhi_vk_mali COMMAND rhi_vk_test
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/mali")
        set(_ico_vk_mali_env ${_ico_vk_test_env} "ICO_VK_FAKE_LIMITS=mali")
        set_tests_properties(rhi_vk_mali PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_mali_env}")
        # the cells on a Vulkan 1.1 driver's absences (ICO_VK_FAKE_API=1.1,
        # vk_device.c): the submissions tracked by the fence ring instead of
        # the timeline semaphore (vk_sync.c); the sync cell checks the kind.
        # Label vk11 (ctest -L vk11), with port/render's _vk11 twins
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vk11")
        add_test(NAME rhi_vk_vk11 COMMAND rhi_vk_test
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vk11")
        set(_ico_vk_vk11_env ${_ico_vk_test_env} "ICO_VK_FAKE_API=1.1")
        set_tests_properties(rhi_vk_vk11 PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_vk11_env}")
        get_test_property(rhi_vk_vk11 LABELS _ico_vk11_labels)
        set_tests_properties(rhi_vk_vk11 PROPERTIES LABELS "${_ico_vk11_labels};vk11")
        # Qualcomm's driver row (rhi_pass_row.h rhi_vk_pass_row_qualcomm, issue
        # 123): rhi_vk_qcom_passes every cell with lavapipe put on the row alone
        # (ICO_VK_FAKE_PASS_ROW=qualcomm: VkRenderPass objects on a 1.4 device,
        # the store passes still without an attachment), failing if the device
        # line says dynamic rendering; rhi_vk_qcom_passes_off the clock cell with
        # [dev] legacy_passes = false over the row (ICO_VK_LEGACY_PASSES=0),
        # failing if it says VkRenderPass objects
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qcom_passes")
        add_test(NAME rhi_vk_qcom_passes COMMAND rhi_vk_test
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qcom_passes")
        set(_ico_vk_qcom_env ${_ico_vk_test_env} "ICO_VK_FAKE_PASS_ROW=qualcomm")
        set_tests_properties(rhi_vk_qcom_passes PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_qcom_env}" FAIL_REGULAR_EXPRESSION
                             "render passes dynamic;")
        # rhi_vk_draw_clock: every cell on Qualcomm's row (VkRenderPass
        # objects, as on the Adreno 640) with the draw clock at every picture
        # it is free for (ICO_VK_FAKE_DRAW_CLOCK=1; vk_dclock.c, a release
        # candidate's one picture every 10 s): GPU stamps at each pass's
        # begin and end and after each draw, the line with the slowest
        # draws, the sums by fragment shader and the passes' loads and
        # stores; the cells' bytes and the validation layer's count unchanged
        # (test/rhi_gles_fall_run.cmake: exit 0 and the lines, no picture
        # dropped)
        add_test(NAME rhi_vk_draw_clock
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_vk_draw_clock
                         -DCMD=$<TARGET_FILE:rhi_vk_test>
                         "-DWD=${CMAKE_CURRENT_BINARY_DIR}/draw_clock"
                         "-DREGEX=rhi_vk: draw clock \\(one picture every 10 s. GPU stamps after each draw[^\n]*: picture [0-9]+, [1-9][0-9]* draws in [1-9][0-9]* passes, [0-9.]+ ms between the first and the last stamp. the slowest draws: pass [0-9]+ [0-9]+x[0-9]+ draw [0-9]+ [a-z_0-9]+ \\([0-9]+ vertices x [0-9]+, blend (off|on|dual), depth test [01] write [01]\\) [0-9.]+ ms[^\n]*. by fragment shader: [a-z_0-9]+ [1-9][0-9]* draws [0-9.]+ ms[^\n]*. by pass \\([^\n]*\\): pass [0-9]+ [0-9]+x[0-9]+ c [LCXN-][SXN-] d [LCXN-][SXN-] [0-9]+ draws [0-9.]+/[0-9.]+/([0-9.]+|-) ms;render passes legacy"
                         "-DFORBID=draw clock: picture [0-9]+ dropped"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
        set(_ico_vk_dclock_env ${_ico_vk_qcom_env} "ICO_VK_FAKE_DRAW_CLOCK=1")
        set_tests_properties(rhi_vk_draw_clock PROPERTIES ENVIRONMENT "${_ico_vk_dclock_env}"
                             LABELS "rhi")
        add_test(NAME rhi_vk_qcom_passes_off COMMAND rhi_vk_test clock)
        set(_ico_vk_qcomoff_env ${_ico_vk_qcom_env} "ICO_VK_LEGACY_PASSES=0")
        set_tests_properties(rhi_vk_qcom_passes_off PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_qcomoff_env}" FAIL_REGULAR_EXPRESSION
                             "render passes legacy")
        # no global queue priority asked on any device (v0.11.7 asked high
        # on Qualcomm's own driver under Android; taken off in v0.11.8,
        # issues 215 and 123): rhi_vk_qprio_none the clock cell with lavapipe
        # put on Qualcomm's row (ICO_VK_FAKE_PASS_ROW=qualcomm, the devices
        # the priority was asked on), passing on the read-only start line
        # (vk_device.c vkr_offer_line) and failing on any asked priority's
        # words; rhi_vk_qprio_source no source under port/ that chains a
        # global priority onto a queue's creation (rhi_qprio_source.cmake)
        add_test(NAME rhi_vk_qprio_none COMMAND rhi_vk_test clock)
        set_tests_properties(rhi_vk_qprio_none PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_qcom_env}" PASS_REGULAR_EXPRESSION
                             "rhi_vk: queue priority: the driver's default \\(medium\\), not asked: global queue priority (KHR and EXT|KHR|EXT|not) offered \\(the game's queue family [0-9]+'s priorities: .+ the game asks no device for a global priority"
                             FAIL_REGULAR_EXPRESSION
                             "asked and granted|asked and refused|with global priority high")
        # the cells on a Vulkan 1.0 driver (ICO_VK_FAKE_API=1.0, issue 158):
        # a 1.0 instance with VK_KHR_get_physical_device_properties2, the
        # device at 1.0 with VK_KHR_maintenance1/2, the core 1.1 entry points
        # cleared, the fence ring and VkRenderPass objects as under =1.1, every
        # pipeline state static (as on Android).  Label vk10 (ctest -L vk10),
        # with port/render's _vk10 twins
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vk10")
        add_test(NAME rhi_vk_vk10 COMMAND rhi_vk_test
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vk10")
        set(_ico_vk_vk10_env ${_ico_vk_test_env} "ICO_VK_FAKE_API=1.0" "ICO_VK_FAKE_NO_DYNAMIC=1")
        set_tests_properties(rhi_vk_vk10 PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_vk10_env}")
        get_test_property(rhi_vk_vk10 LABELS _ico_vk10_labels)
        set_tests_properties(rhi_vk_vk10 PROPERTIES LABELS "${_ico_vk10_labels};vk10")
        # the 1.0 cells with the D32F attachment bit hidden
        # (ICO_VK_FAKE_NO_D32F_ATTACHMENT, an Adreno 505 on a 1.0.61
        # driver): the device is picked, RhiLimits.depth32Attachment is false
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vk10nod32f")
        add_test(NAME rhi_vk_vk10_nod32f COMMAND rhi_vk_test
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vk10nod32f")
        set_tests_properties(rhi_vk_vk10_nod32f PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_vk10_env};ICO_VK_FAKE_NO_D32F_ATTACHMENT=1")
        get_test_property(rhi_vk_vk10_nod32f LABELS _ico_vk10_labels)
        set_tests_properties(rhi_vk_vk10_nod32f PROPERTIES LABELS "${_ico_vk10_labels};vk10")
        # the same on a Vulkan 1.0 loader without
        # VK_KHR_get_physical_device_properties2 (ICO_VK_FAKE_API=1.0bare,
        # review finding 5): the instance goes on without it and the device
        # is made without the extended queries, every cell as under =1.0
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vk10bare")
        add_test(NAME rhi_vk_vk10bare COMMAND rhi_vk_test
                 WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vk10bare")
        set(_ico_vk_vk10bare_env ${_ico_vk_test_env} "ICO_VK_FAKE_API=1.0bare"
            "ICO_VK_FAKE_NO_DYNAMIC=1")
        set_tests_properties(rhi_vk_vk10bare PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_vk_vk10bare_env}")
        get_test_property(rhi_vk_vk10bare LABELS _ico_vk10bare_labels)
        set_tests_properties(rhi_vk_vk10bare PROPERTIES LABELS "${_ico_vk10bare_labels};vk10")
        if(TARGET rhi_vk_swapchain_test)
            add_test(NAME rhi_vk_swapchain COMMAND rhi_vk_swapchain_test)
            set_tests_properties(rhi_vk_swapchain PROPERTIES SKIP_RETURN_CODE 77)
            if(_ico_vk_test_env)
                set_tests_properties(rhi_vk_swapchain PROPERTIES ENVIRONMENT
                                     "${_ico_vk_test_env}")
            endif()
            # the window path (acquire, the present batch, recreation) on
            # the fence ring
            add_test(NAME rhi_vk_swapchain_vk11 COMMAND rhi_vk_swapchain_test
                     WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vk11")
            set_tests_properties(rhi_vk_swapchain_vk11 PROPERTIES SKIP_RETURN_CODE 77
                                 ENVIRONMENT "${_ico_vk_vk11_env}")
            get_test_property(rhi_vk_swapchain_vk11 LABELS _ico_vk11_labels)
            set_tests_properties(rhi_vk_swapchain_vk11 PROPERTIES LABELS
                                 "${_ico_vk11_labels};vk11")
            # and on the Vulkan 1.0 profile
            add_test(NAME rhi_vk_swapchain_vk10 COMMAND rhi_vk_swapchain_test
                     WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/vk10")
            set_tests_properties(rhi_vk_swapchain_vk10 PROPERTIES SKIP_RETURN_CODE 77
                                 ENVIRONMENT "${_ico_vk_vk10_env}")
            get_test_property(rhi_vk_swapchain_vk10 LABELS _ico_vk10_labels)
            set_tests_properties(rhi_vk_swapchain_vk10 PROPERTIES LABELS
                                 "${_ico_vk10_labels};vk10")
        endif()
    endif()
endif()

# The FidelityFX FSR 3.1 upscaler (option ICO_FFX): the SDK built from the
# fetched source, its shader compiler for the build host and ffx_link_test.
# After the Vulkan tests: the test takes their validation environment.
add_subdirectory(ffx)

# rhi_gl_test: the same cells on OpenGL with the driver's debug output on
# (headless: a hidden window of the backend's own), the copies the cells do
# not make, then the swapchain on an SDL offscreen window; exits 77 (skipped)
# without an OpenGL context. In the container Mesa's llvmpipe
# (LIBGL_ALWAYS_SOFTWARE=1) on SDL's offscreen driver, which makes its
# contexts through EGL without a display.
if(_ico_have_gl)
    add_executable(rhi_gl_test test/rhi_gl_test.c ${_ico_rhi_test_common})
    # the thread submit cell's second thread (rhi_test_common.c threadSubmitCell)
    target_link_libraries(rhi_gl_test PRIVATE ico_thread)
    target_include_directories(rhi_gl_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/test/shaders")
    target_compile_options(rhi_gl_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(rhi_gl_test PRIVATE ico_rhi SDL3::SDL3)
    ico_copy_sdl3_dll(rhi_gl_test)
    add_executable(rhi_gl_compile_hold_test test/rhi_gl_compile_hold_test.c)
    target_compile_options(rhi_gl_compile_hold_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                                                            ${ICO_PORT_WARNINGS})
    target_link_libraries(rhi_gl_compile_hold_test PRIVATE ico_rhi SDL3::SDL3)
    ico_copy_sdl3_dll(rhi_gl_compile_hold_test)
    # a pipeline's first draw made with it (rhi_gl_first_draw below)
    add_executable(rhi_gl_first_draw_test test/rhi_gl_first_draw_test.c)
    target_compile_options(rhi_gl_first_draw_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                                                          ${ICO_PORT_WARNINGS})
    target_link_libraries(rhi_gl_first_draw_test PRIVATE ico_rhi SDL3::SDL3)
    ico_copy_sdl3_dll(rhi_gl_first_draw_test)
    # the swap interval in force on the window (rhi_gl_swap_interval* below)
    add_executable(rhi_gl_swap_interval_test test/rhi_gl_swap_interval_test.c)
    target_compile_options(rhi_gl_swap_interval_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                                                             ${ICO_PORT_WARNINGS})
    target_link_libraries(rhi_gl_swap_interval_test PRIVATE ico_rhi SDL3::SDL3)
    ico_copy_sdl3_dll(rhi_gl_swap_interval_test)
    # the program cache's run test (rhi_gl_bincache_run, rhi_gles_bincache_run below)
    add_executable(rhi_gl_bincache_run_test test/rhi_gl_bincache_run_test.c)
    target_compile_options(rhi_gl_bincache_run_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                                                            ${ICO_PORT_WARNINGS})
    target_link_libraries(rhi_gl_bincache_run_test PRIVATE ico_rhi SDL3::SDL3)
    ico_copy_sdl3_dll(rhi_gl_bincache_run_test)
    if(ICO_RUN_TESTS)
        set(_ico_gl_test_env "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=offscreen")
        if(ICO_SANITIZE MATCHES "address")
            # the OpenGL driver (Mesa, LLVM) keeps allocations past the
            # context's end, as the Vulkan driver does (rhi_vk above)
            list(APPEND _ico_gl_test_env "ASAN_OPTIONS=detect_leaks=0")
        endif()
        add_test(NAME rhi_gl COMMAND rhi_gl_test)
        set_tests_properties(rhi_gl PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_gl_test_env}")
        # on the driver's own version (llvmpipe: 4.5) the 4.2 context's path
        # never runs: its lines fail the test
        set_tests_properties(rhi_gl PROPERTIES FAIL_REGULAR_EXPRESSION
                             "asking for an OpenGL 4\\.2 core context;OpenGL 4\\.2 context: ;GLSL on the OpenGL 4\\.2 context")
        # rhi_gl_gl42: the cells on llvmpipe held to OpenGL 4.2 and GLSL 4.20
        # (Mesa's overrides): the 4.2 core context after the 4.3 request is
        # refused, every 4.3 feature from its extension, the shaders' version
        # line rewritten; ICO_GL_EXPECT_CONTEXT=4.2 ends the run with exit
        # code 3 on any other context, and no skip code is taken (a 77 here
        # fails: rhi_gl had a device)
        set(_ico_gl42_env ${_ico_gl_test_env} "MESA_GL_VERSION_OVERRIDE=4.2"
            "MESA_GLSL_VERSION_OVERRIDE=420")
        add_test(NAME rhi_gl_gl42 COMMAND rhi_gl_test)
        set_tests_properties(rhi_gl_gl42 PROPERTIES ENVIRONMENT
                             "${_ico_gl42_env};ICO_GL_EXPECT_CONTEXT=4.2" LABELS "rhi;gl42")
        # rhi_gl_gl42_refused (test/rhi_gl42_refused.cmake): the same 4.2
        # driver without ARB_shader_storage_buffer_object: the start refused
        # naming it (exit 77 and the lines, or a failure)
        add_test(NAME rhi_gl_gl42_refused
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rhi_gl_test>
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gl42_refused.cmake")
        set_tests_properties(rhi_gl_gl42_refused PROPERTIES ENVIRONMENT
                             "${_ico_gl42_env};MESA_EXTENSION_OVERRIDE=-GL_ARB_shader_storage_buffer_object"
                             LABELS "rhi;gl42")
        # rhi_gl_gl43_buffer_copies (test/rhi_gles_fall_run.cmake): every
        # cell on llvmpipe held to an OpenGL 4.3 context that lists no
        # GL_ARB_buffer_storage: what Mesa's virgl offers a guest whose host
        # runs OpenGL ES and cannot share the buffers' memory (ChromeOS's
        # Linux environment; docs/port/BACKENDS.md "OpenGL 4.3 without buffer
        # storage").  MESA_GL_VERSION_OVERRIDE=4.3 makes the context 4.3
        # (llvmpipe's own 4.5 has the storage in core) and
        # ICO_GL_FAKE_NO_EXT hides the extension from the backend's list; the
        # GLSL stays at the driver's 4.50, which only this program's depth
        # resolve text needs (no module of the game's table is #version 450).
        # The start takes the buffers' CPU copies instead of refusing; the
        # line that says they sent bytes must be there, exit 0, no skip
        add_test(NAME rhi_gl_gl43_buffer_copies
                 COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gl_gl43_buffer_copies
                         -DCMD=$<TARGET_FILE:rhi_gl_test>
                         "-DREGEX=OpenGL replacement: buffer storage: no GL_ARB_buffer_storage$<SEMICOLON>OpenGL replacement ran: the first written range sent from a buffer's copy"
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
        set_tests_properties(rhi_gl_gl43_buffer_copies PROPERTIES ENVIRONMENT
                             "${_ico_gl_test_env};MESA_GL_VERSION_OVERRIDE=4.3;ICO_GL_EXPECT_CONTEXT=4.3;ICO_GL_FAKE_NO_EXT=GL_ARB_buffer_storage"
                             LABELS "rhi;gl43")
        # rhi_gl_gl43_no_clip_control (test/rhi_gl43_refused.cmake): the same
        # 4.3 context without GL_ARB_clip_control: refused naming it (exit 77
        # and the line, or a failure)
        add_test(NAME rhi_gl_gl43_no_clip_control
                 COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rhi_gl_test>
                         -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gl43_refused.cmake")
        set_tests_properties(rhi_gl_gl43_no_clip_control PROPERTIES ENVIRONMENT
                             "${_ico_gl_test_env};MESA_GL_VERSION_OVERRIDE=4.3;ICO_GL_FAKE_NO_EXT=GL_ARB_clip_control"
                             LABELS "rhi;gl43")
        # the cells without dual-source blending (cells 0 and 1 keep the clear)
        add_test(NAME rhi_gl_nodual COMMAND rhi_gl_test)
        set(_ico_gl_nodual_env ${_ico_gl_test_env} "ICO_GL_FAKE_NO_DUAL=1")
        set_tests_properties(rhi_gl_nodual PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_gl_nodual_env}")
        # the cells with the bind cache off (ICO_RHI_BIND_CACHE=0, as
        # rhi_vk_nobindcache)
        add_test(NAME rhi_gl_nobindcache COMMAND rhi_gl_test)
        set(_ico_gl_nobindcache_env ${_ico_gl_test_env} "ICO_RHI_BIND_CACHE=0")
        set_tests_properties(rhi_gl_nobindcache PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_gl_nobindcache_env}")
        # rhi_gl_bincache_run (test/rhi_gl_bincache_run_test.c): the program
        # cache on llvmpipe, eleven devices in one process: no file (every
        # program compiled and kept), the next start (every one loaded, the
        # same bytes drawn), the window's compile threads (loaded there), one
        # binary damaged (refused by the driver, compiled instead) and the
        # start after it, another build's file (every one loaded), a shader's
        # text changed (compiled, the new picture) and back, the format and
        # name before (taken over), a file two builds old (the unused
        # dropped); Mesa's own disk cache in a folder of the test's
        # (it gives the one binary format), so the home folder is not used
        set(_ico_gl_bincache_env ${_ico_gl_test_env}
            "MESA_SHADER_CACHE_DIR=${CMAKE_CURRENT_BINARY_DIR}/rhi_gl_bincache_mesa")
        add_test(NAME rhi_gl_bincache_run
                 COMMAND rhi_gl_bincache_run_test "${CMAKE_CURRENT_BINARY_DIR}/rhi_gl_bincache_run")
        set_tests_properties(rhi_gl_bincache_run PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_gl_bincache_env}" LABELS "rhi;gl" TIMEOUT 120)
        # rhi_gl_first_draw (issue 243, test/rhi_gl_first_draw_test.c): on
        # llvmpipe taken as a virtual device, each first draw held past the GPU
        # hang limit: no loss, the batch's progress a pipeline, the open
        # pass's state kept, a driver that never signals found in bounded time
        add_test(NAME rhi_gl_first_draw COMMAND rhi_gl_first_draw_test)
        set_tests_properties(rhi_gl_first_draw PROPERTIES SKIP_RETURN_CODE 77 LABELS "rhi;gl"
                             ENVIRONMENT "${_ico_gl_test_env}" TIMEOUT 120)
        # rhi_gl_compile_hold_busy, rhi_gl_compile_hold_blocked (issue 233):
        # the compile thread on a real window with the wait hooks set and
        # ICO_GL_COMPILE_TEST_HOLD holding one compile past the 3 s limit
        # (test/rhi_gl_compile_hold_test.c): on the CPU, made; asleep, given
        # up on, then the abandoned compile's return, its thread's reap and
        # OpenGL again. rhi_gl_compile_hold_later: the after-the-start
        # queue's take and abandon paths (a module the thread was left
        # inside is the thread's to free), then a pipeline's wait given up
        # on while another thread keeps a core busy.
        # rhi_gl_compile_hold_others: a start-up compile held asleep is
        # given up on while the after-the-start thread compiles on a core. In an X server of its own (xvfb-run, SDL's x11 driver:
        # GLX, the hidden window a real one) where xvfb-run is found, else on
        # SDL's offscreen driver (EGL).
        find_program(ICO_XVFB_RUN xvfb-run)
        # rhi_gl_compile_hold_read: a texture read by the compile thread's
        # context (rhi.h rhi_read_later), held asleep: the caller goes on
        foreach(_mode busy blocked later others read)
            set(_log "${CMAKE_CURRENT_BINARY_DIR}/rhi_gl_compile_hold_${_mode}.log")
            if(ICO_XVFB_RUN)
                add_test(NAME rhi_gl_compile_hold_${_mode}
                         COMMAND "${ICO_XVFB_RUN}" -a -s "-screen 0 640x480x24"
                                 $<TARGET_FILE:rhi_gl_compile_hold_test> ${_mode} "${_log}")
                set(_env "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=x11")
            else()
                add_test(NAME rhi_gl_compile_hold_${_mode}
                         COMMAND rhi_gl_compile_hold_test ${_mode} "${_log}")
                set(_env ${_ico_gl_test_env})
            endif()
            if(ICO_SANITIZE MATCHES "address")
                list(APPEND _env "ASAN_OPTIONS=detect_leaks=0")
            endif()
            set_tests_properties(rhi_gl_compile_hold_${_mode} PROPERTIES
                                 ENVIRONMENT "${_env}" LABELS "rhi;gl" TIMEOUT 120)
            if(NOT ICO_XVFB_RUN)
                # an X server of its own runs it; without one no OpenGL window
                # is a skip
                set_tests_properties(rhi_gl_compile_hold_${_mode} PROPERTIES SKIP_RETURN_CODE 77)
            endif()
        endforeach()
        # rhi_gl_swap_interval, rhi_gles_swap_interval (issue 243,
        # test/rhi_gl_swap_interval_test.c): the interval vsync asks for in
        # force after every context made beside the window's and after
        # something else changed it, on SDL's offscreen driver (EGL, where
        # SDL sets 0 with every context); ..._x11: in an X server of its own
        # (GLX; OpenGL ES through EGL); ..._wayland: SDL's video driver named
        # Wayland to the backend, vsync on at interval 0 on purpose
        foreach(_api gl gles)
            set(_name opengl)
            if(_api STREQUAL "gles")
                set(_name opengles)
            endif()
            add_test(NAME rhi_${_api}_swap_interval
                     COMMAND rhi_gl_swap_interval_test ${_name}
                             "${CMAKE_CURRENT_BINARY_DIR}/rhi_${_api}_swap_interval.log")
            set_tests_properties(rhi_${_api}_swap_interval PROPERTIES SKIP_RETURN_CODE 77
                                 ENVIRONMENT "${_ico_gl_test_env}" LABELS "rhi;${_api}" TIMEOUT 120)
            add_test(NAME rhi_${_api}_swap_interval_wayland
                     COMMAND rhi_gl_swap_interval_test ${_name}
                             "${CMAKE_CURRENT_BINARY_DIR}/rhi_${_api}_swap_interval_wayland.log"
                             wayland)
            set_tests_properties(rhi_${_api}_swap_interval_wayland PROPERTIES SKIP_RETURN_CODE 77
                                 ENVIRONMENT "${_ico_gl_test_env}" LABELS "rhi;${_api}" TIMEOUT 120)
            if(ICO_XVFB_RUN)
                add_test(NAME rhi_${_api}_swap_interval_x11
                         COMMAND "${ICO_XVFB_RUN}" -a -s "-screen 0 640x480x24"
                                 $<TARGET_FILE:rhi_gl_swap_interval_test> ${_name}
                                 "${CMAKE_CURRENT_BINARY_DIR}/rhi_${_api}_swap_interval_x11.log")
                set(_env "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=x11")
                if(ICO_SANITIZE MATCHES "address")
                    list(APPEND _env "ASAN_OPTIONS=detect_leaks=0")
                endif()
                set_tests_properties(rhi_${_api}_swap_interval_x11 PROPERTIES SKIP_RETURN_CODE 77
                                     ENVIRONMENT "${_env}" LABELS "rhi;${_api}" TIMEOUT 120)
            endif()
        endforeach()
        # rhi_gles_compile_hold_order: OpenGL ES's after-the-start queue held
        # while the start-up shaders compile (gl_compile.c
        # gl_compile_later_held; Qualcomm's driver runs one compile at a
        # time): a module queued during a start-up compile of 2 s begins
        # after it, on SDL's offscreen driver (EGL)
        add_test(NAME rhi_gles_compile_hold_order
                 COMMAND rhi_gl_compile_hold_test order
                         "${CMAKE_CURRENT_BINARY_DIR}/rhi_gles_compile_hold_order.log")
        # rhi_gles_compile_hold_read: the read mode there
        add_test(NAME rhi_gles_compile_hold_read
                 COMMAND rhi_gl_compile_hold_test reades
                         "${CMAKE_CURRENT_BINARY_DIR}/rhi_gles_compile_hold_read.log")
        set_tests_properties(rhi_gles_compile_hold_order rhi_gles_compile_hold_read PROPERTIES
                             ENVIRONMENT "${_ico_gl_test_env}" LABELS "rhi;gles" TIMEOUT 120
                             SKIP_RETURN_CODE 77)
        if(_ico_have_gles)
            # rhi_gles: the same program on the OpenGL ES profile
            # (ICO_RHI_BACKEND=opengles): every cell, the copies, the busy
            # clock, the provoking vertex (the last), the depth read by
            # GL_NV_read_depth, every colour format's read-back, the
            # swapchain; ICO_GL_EXPECT_CONTEXT=es3.2 ends the run with exit
            # code 3 on any other context, and no skip code is taken (llvmpipe
            # offers OpenGL ES 3.2 with every hard requirement)
            set(_ico_gles_env ${_ico_gl_test_env} "ICO_RHI_BACKEND=opengles")
            add_test(NAME rhi_gles COMMAND rhi_gl_test)
            set_tests_properties(rhi_gles PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2" LABELS "rhi;gles")
            # rhi_gles_swap_peek (test/rhi_gles_swap_peek.cmake): the release
            # candidates' swap peek (ICO_RHI_GL_SWAP_PEEK, gl_swapchain.c) over
            # the swapchain cell's six frames: each present's line its frame's
            # colour, one luma over the 64x36 cells, the steps between presents
            add_test(NAME rhi_gles_swap_peek
                     COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rhi_gl_test>
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_swap_peek.cmake")
            set_tests_properties(rhi_gles_swap_peek PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_RHI_GL_SWAP_PEEK=6,0" LABELS "rhi;gles"
                                 TIMEOUT 300)
            # rhi_gles_depth_draw: the depth read by the backend's draw
            # (GL_NV_read_depth read away from the driver's list), the cell
            # checking that the draw path ran
            add_test(NAME rhi_gles_depth_draw COMMAND rhi_gl_test)
            set_tests_properties(rhi_gles_depth_draw PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_NO_EXT=GL_NV_read_depth"
                                 LABELS "rhi;gles")
            # rhi_gles_31: llvmpipe held to OpenGL ES 3.1 (Mesa's override):
            # the 3.2 request refused, the 3.1 context made, every 3.2
            # feature from its extension, the shaders' version line rewritten
            add_test(NAME rhi_gles_31 COMMAND rhi_gl_test)
            set_tests_properties(rhi_gles_31 PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};MESA_GLES_VERSION_OVERRIDE=3.1;ICO_GL_EXPECT_CONTEXT=es3.1"
                                 LABELS "rhi;gles")
            # rhi_gles_refused (test/rhi_gles_refused.cmake): OpenGL ES 3.1
            # with every hard item's extensions read away and the replaced
            # ones too: the start refused naming the six missing, the three
            # replaced not among them (exit 77 and the lines, or a failure)
            add_test(NAME rhi_gles_refused
                     COMMAND "${CMAKE_COMMAND}" -DTOOL=$<TARGET_FILE:rhi_gl_test>
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_refused.cmake")
            set(_ico_gles_away "GL_EXT_gpu_shader5,GL_OES_gpu_shader5,GL_EXT_clip_control")
            string(APPEND _ico_gles_away ",GL_EXT_copy_image,GL_OES_copy_image"
                   ",GL_EXT_draw_elements_base_vertex,GL_OES_draw_elements_base_vertex"
                   ",GL_EXT_draw_buffers_indexed,GL_OES_draw_buffers_indexed"
                   ",GL_EXT_color_buffer_half_float,GL_EXT_color_buffer_float"
                   ",GL_NV_shader_noperspective_interpolation,GL_EXT_buffer_storage")
            set_tests_properties(rhi_gles_refused PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};MESA_GLES_VERSION_OVERRIDE=3.1;ICO_GL_FAKE_VERTEX_SSBO=0;ICO_GL_FAKE_NO_EXT=${_ico_gles_away}"
                                 LABELS "rhi;gles")
            # rhi_gles_buffer_copies (test/rhi_gles_fall_run.cmake): every
            # cell with no GL_EXT_buffer_storage: the buffers' CPU copies
            # (gl_es_fall.c), the line that says they sent bytes, exit 0
            add_test(NAME rhi_gles_buffer_copies
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_buffer_copies
                             -DCMD=$<TARGET_FILE:rhi_gl_test>
                             "-DREGEX=buffer storage replacement: $<SEMICOLON>OpenGL ES replacement ran: the first written range sent from a buffer's copy"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_buffer_copies PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_NO_EXT=GL_EXT_buffer_storage"
                                 LABELS "rhi;gles")
            # rhi_gles_tex_busy (test/rhi_gles_fall_run.cmake): every cell
            # with each texture the frames in flight used taken as busy
            # (ICO_GL_FAKE_TEX_BUSY=1) and an upload kept in place into one
            # made to wait 200 ms (ICO_GL_FAKE_BUSY_WAIT_MS): the uploads go
            # into another storage of the texture (gl_cmd.c gl_tex_rename),
            # the rest of a one-level texture copied on the GPU and the
            # levels a texture with levels still owes copied later (the
            # sampled texture cell's second row alone on its later frames,
            # its texture with levels' level 0 alone), the cells' bytes
            # unchanged, none kept in place; _off: ICO_RHI_GL_TEX_RENAME=0,
            # every busy upload kept in place and its wait in the line
            set(_ico_tb "uploads into a texture an unfinished picture reads, the counts since the last line, at the end: [0-9.]+ uploads into textures, [0-9.]*[1-9][0-9.]* of them busy")
            add_test(NAME rhi_gles_tex_busy
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_tex_busy
                             -DCMD=$<TARGET_FILE:rhi_gl_test>
                             "-DREGEX=${_ico_tb}[^\n]*: [0-9.]*[1-9][0-9.]* into another storage \\([1-9][0-9]* storages made, [0-9.]*[1-9][0-9.]* GPU copies of the rest, [0-9.]+ KB, [1-9][0-9]* levels copied later\\), 0\\.0 kept in place"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_tex_busy PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_TEX_BUSY=1;ICO_GL_FAKE_BUSY_WAIT_MS=200"
                                 LABELS "rhi;gles")
            add_test(NAME rhi_gles_tex_busy_off
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_tex_busy_off
                             -DCMD=$<TARGET_FILE:rhi_gl_test>
                             "-DREGEX=${_ico_tb}[^\n]*: 0\\.0 into another storage[^\n]*, [0-9.]*[1-9][0-9.]* kept in place \\(form 0, levels 0, region 0, no copy 0, pool 0, refused 0, switched off [1-9][^\n]*busy in place [2-9][0-9][0-9]\\.[0-9]+"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_tex_busy_off PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_TEX_BUSY=1;ICO_GL_FAKE_BUSY_WAIT_MS=200;ICO_RHI_GL_TEX_RENAME=0"
                                 LABELS "rhi;gles")
            # rhi_gles_draw_clock (test/rhi_gles_fall_run.cmake): every cell
            # with the draw clock at every frame slot's turn
            # (ICO_GL_FAKE_DRAW_CLOCK=1; gl_cmd.c, a release candidate's one
            # picture every 10 s): a GPU stamp at each pass's start and after
            # each draw, the line with the slowest draws and the sums by
            # fragment shader, the cells' bytes unchanged
            add_test(NAME rhi_gles_draw_clock
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_draw_clock
                             -DCMD=$<TARGET_FILE:rhi_gl_test>
                             "-DREGEX=draw clock \\(one picture every 10 s; GPU stamps after each draw[^\n]*: picture [0-9]+, [1-9][0-9]* draws in [1-9][0-9]* passes, [0-9.]+ ms between the first and the last stamp; the slowest draws: pass [0-9]+ [0-9]+x[0-9]+ draw [0-9]+ [a-z_0-9]+ \\([0-9]+ vertices x [0-9]+, blend (off|on|dual), depth test [01] write [01]\\) [0-9.]+ ms[^\n]*; by fragment shader: [a-z_0-9]+ [1-9][0-9]* draws [0-9.]+ ms"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_draw_clock PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_DRAW_CLOCK=1"
                                 LABELS "rhi;gles")
            # rhi_gles_draw_clock_passes: the same with ICO_RHI_GL_DRAW_CLOCK=
            # flush (a glFlush after each sampled draw): the passes' line, each
            # pass with its load and store ops and its four spans (its start
            # to its first draw, the draws, the last draw to its end, the end
            # to the next pass's start; gl_cmd.c gl_dc_passes_line)
            add_test(NAME rhi_gles_draw_clock_passes
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_draw_clock_passes
                             -DCMD=$<TARGET_FILE:rhi_gl_test>
                             "-DREGEX=draw clock passes: picture [0-9]+ \\(flush after each draw: yes; [0-9]+ stamps out of order taken as the one before\\): pass 1 [0-9]+x[0-9]+ c [LCD-]/[SD-] d [LCD-]/[SDR-] s [LCD-]/[SDR-], [0-9]+ draws: [0-9.]+ \\+ [0-9.]+ \\+ [0-9.]+ \\+ [0-9.]+ ms[^\n]*; the spans summed: start to the first draw [0-9.]+, the draws [0-9.]+, the last draw to the end [0-9.]+, the end to the next pass [0-9.]+ ms"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_draw_clock_passes PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_DRAW_CLOCK=1;ICO_RHI_GL_DRAW_CLOCK=flush"
                                 LABELS "rhi;gles")
            # rhi_gles_stencil_view_refused: every cell with a driver that
            # refuses a view of a depth-stencil storage (the Adreno 640's GL
            # error 0x0502 at the SCENE texture), faked by
            # ICO_GL_FAKE_STENCIL_VIEW=refused: the start's probe turns the
            # stencil view off before any texture asks for it, and the
            # stencil read goes to the texture's own mode (gl_device.c
            # gl_stencil_mode_limit): the stencil view cell finds the limit
            # on from the start and no debug output error; the _mode_off
            # twin (ICO_RHI_GL_STENCIL_MODE=0) finds it off from the start
            add_test(NAME rhi_gles_stencil_view_refused COMMAND rhi_gl_test)
            set_tests_properties(rhi_gles_stencil_view_refused PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_STENCIL_VIEW=refused"
                                 LABELS "rhi;gles")
            add_test(NAME rhi_gles_stencil_view_refused_mode_off COMMAND rhi_gl_test)
            set_tests_properties(rhi_gles_stencil_view_refused_mode_off PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_STENCIL_VIEW=refused;ICO_RHI_GL_STENCIL_MODE=0"
                                 LABELS "rhi;gles")
            # rhi_gles_gl_calls: every cell with the GL calls' line at
            # every picture (ICO_GL_FAKE_CALLS_MS=0, 10 s in a run): the
            # swapchain cell's presents write it (gl_cmd.c gl_calls_picture,
            # the render thread's GL time by class on OpenGL ES).  A second
            # device's counts begin at 0: none less the first's (a count of
            # 5 digits a picture)
            add_test(NAME rhi_gles_gl_calls
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_gl_calls
                             "-DCMD=$<TARGET_FILE:rhi_gl_test>"
                             "-DREGEX=GL calls on the render thread, a picture's mean over [1-9][0-9]* pictures in [0-9.]+ s: draws [0-9.]+ \\([0-9.]+ ms\\), binds .* read-backs [1-9]"
                             "-DFORBID=(fence waits|swap) [0-9][0-9][0-9][0-9][0-9]"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_gl_calls PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_CALLS_MS=0"
                                 LABELS "rhi;gles")
            # rhi_gles_gl_swaps: the swaps' line beside it (gl_swap_note.h), every swap's
            # fences read, and the passes, copies and submits timed in the calls' line
            add_test(NAME rhi_gles_gl_swaps
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_gl_swaps
                             "-DCMD=$<TARGET_FILE:rhi_gl_test>"
                             "-DREGEX=pass begins and ends [1-9][0-9.]* \\([0-9.]+ ms\\), copies [0-9.]+ \\([0-9.]+ ms\\), submits [1-9].*GL swaps, what they waited for: [1-9][0-9]* swaps, [0-9]+ begun with the picture before unfinished on the GPU \\(0 not known\\)"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_gl_swaps PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_CALLS_MS=0"
                                 LABELS "rhi;gles")
            # rhi_gles_gl_binds: the draws' binds line beside it (gl_cmd.c gl_binds_line), and
            # the pipelines of the same programs and vertex layout sharing one program
            # pipeline and one VAO (gl_pipeline.c gl_share_ppo, gl_share_vao)
            add_test(NAME rhi_gles_gl_binds
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_gl_binds
                             "-DCMD=$<TARGET_FILE:rhi_gl_test>"
                             "-DREGEX=GL binds at the draws, a picture's mean: pipeline changes [0-9.]+, program pipelines bound [0-9.]+, VAOs bound [0-9.]+, .*sharing another's program pipeline [1-9][0-9]* of [1-9][0-9]* made .* another's VAO [1-9]"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_gl_binds PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_CALLS_MS=0"
                                 LABELS "rhi;gles")
            # rhi_gles_storage_read: the swapchain cell's first present runs
            # the storage read self-test (gl_es_read.c): its line "the same";
            # rhi_gles_storage_read_stale with its round 3 writes left out
            # (ICO_GL_FAKE_STORAGE_STALE=1): the stale values named
            add_test(NAME rhi_gles_storage_read
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_storage_read
                             "-DCMD=$<TARGET_FILE:rhi_gl_test>"
                             "-DREGEX=storage read self-test \\(at present 1\\): 3 rounds of 4096 values through a vertex-stage storage block on a persistent coherent mapping: the same"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_storage_read PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2" LABELS "rhi;gles")
            add_test(NAME rhi_gles_storage_read_stale
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_storage_read_stale
                             "-DCMD=$<TARGET_FILE:rhi_gl_test>"
                             "-DREGEX=storage read self-test \\(at present 1\\): .*round 3 \\(segment 0 again after a fence\\): 4096 of 4096 differ, the first at slot 0: .*stale"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_storage_read_stale PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_STORAGE_STALE=1"
                                 LABELS "rhi;gles")
            # rhi_gles_record_copy: the first present's record copy self-test
            # (gl_es_read.c) the same in both arms, no barrier taken;
            # rhi_gles_record_copy_stale (ICO_GL_FAKE_RECORD_STALE=1: one
            # picture's copies left out without the barrier) wants the arm
            # named and the barrier taken for the run
            add_test(NAME rhi_gles_record_copy
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_record_copy
                             "-DCMD=$<TARGET_FILE:rhi_gl_test>"
                             "-DREGEX=record copy self-test \\(at present 1\\): .*without a barrier: the same; with glMemoryBarrier\\(GL_ALL_BARRIER_BITS\\) after each copy: the same"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_record_copy PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2" LABELS "rhi;gles")
            add_test(NAME rhi_gles_record_copy_stale
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_record_copy_stale
                             "-DCMD=$<TARGET_FILE:rhi_gl_test>"
                             "-DREGEX=without a barrier: 1 of 8 pictures differ, the first picture 3 slot 0: .*\\(picture 1's value\\); with .*: the same.*record copy: every copy of a texture into a buffer takes glMemoryBarrier"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_record_copy_stale PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_RECORD_STALE=1"
                                 LABELS "rhi;gles")
            # rhi_gles_read_copy: the device's start runs the read copy
            # self-test (gl/gl_es_readcopy.c): its line "the same as the
            # texels written"; the read format cell's RGBA8 copy into a
            # read-back buffer then goes by the compute dispatch (its first
            # copy's line) and must still give every byte (the cell's own
            # check, exit 0); the read-backs by source texture beside the GL
            # calls' line (ICO_GL_FAKE_CALLS_MS=0).  rhi_gles_read_copy_bad,
            # the sabotage (ICO_GL_FAKE_READ_COPY_BAD=1: every word's lowest
            # bit flipped): the self-test names the first differing byte (20,
            # the region's first) and refuses the path; no copy by the
            # dispatch, the cells pass by glReadPixels.  Both self-tests
            # leave the device's pixel store as gl_defaults set it: the read
            # format cell's R8 and R16 rows of 5 and 10 bytes, uploaded
            # after them, come back byte for byte (its line; sheared with
            # GL_UNPACK_ALIGNMENT left at 4).  The dispatch binds storage
            # point 0, the draws' vu_stream point on OpenGL ES: the storage
            # after copy cell's draw after a copy in the same list reads its
            # block's word (its line; zeros while the command code's shadow
            # kept the point as bound)
            add_test(NAME rhi_gles_read_copy
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_read_copy
                             "-DCMD=$<TARGET_FILE:rhi_gl_test>"
                             "-DREGEX=read copy self-test: a 37x23 RGBA8 texture's 29x17 region at \\(3, 2\\) copied by a compute dispatch into a persistently mapped buffer at byte 20, rows 128 bytes apart: the same as the texels written;read copy self-test \\(depth\\): .*: the same as the floats written;read copy: the first RGBA8 colour copy into a read-back buffer by a compute dispatch: [0-9]+x[0-9]+ from texture;GL calls' read-backs by source texture, a picture's mean: ;read format cell: R8 and R16 at 5 texels a row \\(rows of 5 and 10 bytes\\) uploaded and read back byte for byte;storage after copy cell: the draw after a read copy in the same list read its storage block's word"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_read_copy PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_CALLS_MS=0"
                                 LABELS "rhi;gles")
            add_test(NAME rhi_gles_read_copy_bad
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_read_copy_bad
                             "-DCMD=$<TARGET_FILE:rhi_gl_test>"
                             "-DREGEX=read copy self-test: .* bytes differ, the first at byte 20 \\(read 0x[0-9a-f]+ for 0x[0-9a-f]+\\) \\(ICO_GL_FAKE_READ_COPY_BAD=1: every word's lowest bit flipped\\): copies into a read-back buffer keep glReadPixels"
                             "-DFORBID=by a compute dispatch from now;the first RGBA8 colour copy into a read-back buffer by a compute dispatch"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_read_copy_bad PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_READ_COPY_BAD=1"
                                 LABELS "rhi;gles")
            # rhi_gles_read_copy_depth: after the colour's, the depth copies'
            # self-test (gl/gl_es_readcopy.c, the depth copies: a D32F_S8
            # texture's region by the compute dispatch, the floats' bits);
            # the copy cell's whole depth into a read-back buffer then goes
            # by the dispatch (its first copy's line) and must still read
            # 0.375 at every texel (the cell's own check, exit 0).
            # rhi_gles_read_copy_depth_bad, the sabotage
            # (ICO_GL_FAKE_READ_COPY_BAD=depth: every word the depth's shader
            # writes with its lowest bit flipped): the depth's self-test names
            # the first differing byte (20) and refuses, the colour's still
            # passes, no depth copy by the dispatch, the cell passes by the
            # old read
            add_test(NAME rhi_gles_read_copy_depth
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_read_copy_depth
                             "-DCMD=$<TARGET_FILE:rhi_gl_test>"
                             "-DREGEX=read copy self-test \\(depth\\): a 37x23 D32F_S8 texture's 29x17 region at \\(3, 2\\) copied by a compute dispatch into a persistently mapped buffer at byte 20, rows 128 bytes apart: the same as the floats written;read copy: the first depth copy into a read-back buffer by a compute dispatch: 8x4 from texture copy depth, 48 bytes a row at byte 1024;copy cell passed"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_read_copy_depth PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2"
                                 LABELS "rhi;gles")
            add_test(NAME rhi_gles_read_copy_depth_bad
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_read_copy_depth_bad
                             "-DCMD=$<TARGET_FILE:rhi_gl_test>"
                             "-DREGEX=read copy self-test \\(depth\\): .* bytes differ, the first at byte 20 \\(read 0x[0-9a-f]+ for 0x[0-9a-f]+\\) \\(ICO_GL_FAKE_READ_COPY_BAD=depth: every word's lowest bit flipped\\): depth copies into a read-back buffer keep the depth's draw and glReadPixels;RGBA8 colour copies into a read-back buffer by a compute dispatch from now;copy cell passed"
                             "-DFORBID=depth copies into a read-back buffer by a compute dispatch from now;the first depth copy into a read-back buffer by a compute dispatch"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_read_copy_depth_bad PROPERTIES ENVIRONMENT
                                 "${_ico_gles_env};ICO_GL_EXPECT_CONTEXT=es3.2;ICO_GL_FAKE_READ_COPY_BAD=depth"
                                 LABELS "rhi;gles")
            # rhi_gles_bincache_run: rhi_gl_bincache_run on the OpenGL ES
            # profile, where the programs kept include the padded ones the
            # pipelines link for their stages' varyings (six, not four); no
            # skip code (llvmpipe offers OpenGL ES 3.2: a 77 here fails)
            add_test(NAME rhi_gles_bincache_run
                     COMMAND rhi_gl_bincache_run_test
                             "${CMAKE_CURRENT_BINARY_DIR}/rhi_gles_bincache_run")
            set_tests_properties(rhi_gles_bincache_run PROPERTIES ENVIRONMENT
                                 "${_ico_gl_bincache_env};ICO_RHI_BACKEND=opengles" LABELS
                                 "rhi;gles" TIMEOUT 120)
            # rhi_gles_compile_thread_egl: the same with no hidden window
            # for the compile threads (ICO_GL_FAKE_NO_HIDDEN_WINDOW=1, as
            # Android's SDL makes one window): their contexts made through
            # EGL on SDL's display and config (gl_compile.c gl_egl_make; the
            # Pixel 4 XL's first OpenGL ES run had none, "its context could
            # not be made current on the thread"), exit 0 and the line
            add_test(NAME rhi_gles_compile_thread_egl
                     COMMAND "${CMAKE_COMMAND}" -DNAME=rhi_gles_compile_thread_egl
                             "-DCMD=$<TARGET_FILE:rhi_gl_bincache_run_test>$<SEMICOLON>${CMAKE_CURRENT_BINARY_DIR}/rhi_gles_compile_thread_egl"
                             "-DREGEX=shaders: compiled on a thread of their own \\(a context of the same share group, made through EGL on SDL's display and config"
                             -P "${CMAKE_CURRENT_SOURCE_DIR}/test/rhi_gles_fall_run.cmake")
            set_tests_properties(rhi_gles_compile_thread_egl PROPERTIES ENVIRONMENT
                                 "${_ico_gl_bincache_env};ICO_RHI_BACKEND=opengles;ICO_GL_FAKE_NO_HIDDEN_WINDOW=1"
                                 LABELS "rhi;gles" TIMEOUT 120)
        endif()
        # rhi_vk_stores' twin (rhi_test_stores.c): SKIP (77) while the OpenGL
        # backend reports no vertex stores, which also checks that its store
        # bracket refuses
        add_test(NAME rhi_gl_stores COMMAND rhi_gl_test stores)
        set_tests_properties(rhi_gl_stores PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_gl_test_env}")
        # and rhi_vk_compute's (rhi_test_compute.c): SKIP (77) while the
        # OpenGL backend reports no compute stores, after checking that its
        # compute bracket refuses and a dispatch counts nothing (1 if not)
        add_test(NAME rhi_gl_compute COMMAND rhi_gl_test compute)
        set_tests_properties(rhi_gl_compute PROPERTIES SKIP_RETURN_CODE 77 ENVIRONMENT
                             "${_ico_gl_test_env}")
    endif()
endif()

# rhi_gl_profile_test: the OpenGL library's OpenGL ES profile through the
# real dispatcher, without a context: "opengles" listed last, "gles" gives
# RHI_BACKEND_OPENGL_ES, rhi_init on SDL's dummy video driver fails at the
# context's window (not the refusal of the build before the ES device code),
# "opengl" the desktop profile again. Where the build lists OpenGL ES.
if(_ico_have_gles)
    add_executable(rhi_gl_profile_test test/rhi_gl_profile_test.c)
    target_compile_options(rhi_gl_profile_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                                                       ${ICO_PORT_WARNINGS})
    target_link_libraries(rhi_gl_profile_test PRIVATE ico_rhi SDL3::SDL3)
    ico_copy_sdl3_dll(rhi_gl_profile_test)
    if(ICO_RUN_TESTS)
        add_test(NAME rhi_gl_profile COMMAND rhi_gl_profile_test)
    endif()
    # rhi_gl_loader_es_test: the entry points' OpenGL ES column
    # (gl/gl_loader.c gl_loader_load_es) against a resolver that answers any
    # name, as Mesa's EGL does: the 3.2 core names, the extensions' suffixed
    # names on 3.1 (EXT, OES, KHR), nothing fetched of the desktop-only rows;
    # CPU only (SDL's headers and its library for the default resolver)
    add_executable(rhi_gl_loader_es_test test/rhi_gl_loader_es_test.c gl/gl_loader.c)
    target_include_directories(rhi_gl_loader_es_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_options(rhi_gl_loader_es_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                                                         ${ICO_PORT_WARNINGS})
    target_link_libraries(rhi_gl_loader_es_test PRIVATE SDL3::SDL3)
    ico_copy_sdl3_dll(rhi_gl_loader_es_test)
    if(ICO_RUN_TESTS)
        add_test(NAME rhi_gl_loader_es COMMAND rhi_gl_loader_es_test)
    endif()
    # rhi_gl_shaders_es_test (ctest shaders_glsl_es): every embedded entry
    # with an OpenGL ES text compiled and linked on the OpenGL ES profile,
    # the debug output on (the desktop column's twin: shaders_glsl,
    # port/shaders/test); only where the table has the ES column, so no
    # skip code is taken (a 77 here fails)
    if(_ico_have_gl AND ICO_SHADERS_GLSL_ES)
        add_executable(rhi_gl_shaders_es_test test/rhi_gl_shaders_es_test.c)
        target_compile_options(rhi_gl_shaders_es_test PRIVATE ${ICO_SEMANTIC_OPTIONS}
                                                              ${ICO_PORT_WARNINGS})
        target_link_libraries(rhi_gl_shaders_es_test PRIVATE ico_shaders ico_rhi SDL3::SDL3)
        ico_copy_sdl3_dll(rhi_gl_shaders_es_test)
        if(ICO_RUN_TESTS)
            set(_env_glsl_es "LIBGL_ALWAYS_SOFTWARE=1" "SDL_VIDEO_DRIVER=offscreen"
                "ICO_GL_EXPECT_CONTEXT=es3.2")
            if(ICO_SANITIZE MATCHES "address")
                list(APPEND _env_glsl_es "ASAN_OPTIONS=detect_leaks=0")
            endif()
            add_test(NAME shaders_glsl_es COMMAND rhi_gl_shaders_es_test)
            set_tests_properties(shaders_glsl_es PROPERTIES ENVIRONMENT "${_env_glsl_es}"
                                 LABELS "rhi;gles")
            # a pass per replacement (gl_es_fall.c), each under its fake:
            # the texts the rewrite changes compiled and linked alone
            # (--only), the device using the replacement and its count of
            # rewritten texts the test's own (--fall); then every
            # replacement at once on OpenGL ES 3.1, every text
            add_test(NAME shaders_glsl_es_noperspective
                     COMMAND rhi_gl_shaders_es_test --fall noperspective --only)
            set_tests_properties(shaders_glsl_es_noperspective PROPERTIES ENVIRONMENT
                                 "${_env_glsl_es};ICO_GL_FAKE_NO_EXT=GL_NV_shader_noperspective_interpolation"
                                 LABELS "rhi;gles")
            foreach(_n 0 2)
                add_test(NAME shaders_glsl_es_vertex_blocks${_n}
                         COMMAND rhi_gl_shaders_es_test --fall vertex-blocks --only)
                set_tests_properties(shaders_glsl_es_vertex_blocks${_n} PROPERTIES ENVIRONMENT
                                     "${_env_glsl_es};ICO_GL_FAKE_VERTEX_SSBO=${_n}"
                                     LABELS "rhi;gles")
            endforeach()
            set(_env_glsl_es31 "${_env_glsl_es}")
            list(REMOVE_ITEM _env_glsl_es31 "ICO_GL_EXPECT_CONTEXT=es3.2")
            add_test(NAME shaders_glsl_es_fall_all
                     COMMAND rhi_gl_shaders_es_test --fall noperspective,vertex-blocks,buffers)
            set_tests_properties(shaders_glsl_es_fall_all PROPERTIES ENVIRONMENT
                                 "${_env_glsl_es31};ICO_GL_EXPECT_CONTEXT=es3.1;MESA_GLES_VERSION_OVERRIDE=3.1;ICO_GL_FAKE_VERTEX_SSBO=0;ICO_GL_FAKE_NO_EXT=GL_NV_shader_noperspective_interpolation,GL_EXT_buffer_storage"
                                 LABELS "rhi;gles")
        endif()
    endif()
endif()

# rhi_d3d12_test.exe: the same cells on D3D12, first on WARP, then on the
# hardware adapter, then the swapchain on a hidden window. Double-clicked it
# needs no console and no flags: it writes rhi_d3d12_test.log beside itself
# and shows the verdict in a message box. ctest runs it only on a native
# Windows build (ICO_RUN_TESTS).
if(_ico_have_d3d12)
    add_executable(rhi_d3d12_test test/rhi_d3d12_test.c ${_ico_rhi_test_common})
    # the thread submit cell's second thread (rhi_test_common.c threadSubmitCell)
    target_link_libraries(rhi_d3d12_test PRIVATE ico_thread)
    target_include_directories(rhi_d3d12_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/test/shaders")
    target_compile_options(rhi_d3d12_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(rhi_d3d12_test PRIVATE ico_rhi user32)
    target_link_options(rhi_d3d12_test PRIVATE -mwindows -static)
    if(SDL3_FOUND)
        target_compile_definitions(rhi_d3d12_test PRIVATE ICO_RHI_HAVE_SDL=1)
        target_link_libraries(rhi_d3d12_test PRIVATE SDL3::SDL3)
        ico_copy_sdl3_dll(rhi_d3d12_test)
    endif()
    if(ICO_RUN_TESTS)
        add_test(NAME rhi_d3d12 COMMAND rhi_d3d12_test --console)
        set_tests_properties(rhi_d3d12 PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()

# rhi_d3d11_test.exe: the same cells on Direct3D 11 (shaders compiled at run
# time from test/shaders/rhi_test.hlsl), first on WARP, then on the hardware
# adapter, then the swapchain on a hidden window, then Vulkan for comparison.
# Double-clicked it needs no console and no flags: it writes
# rhi_d3d11_test.log beside itself and shows the verdict in a message box.
# The cross builds build it and do not run it; ctest runs it only on a
# native Windows build (ICO_RUN_TESTS).
if(_ico_have_d3d11)
    add_executable(rhi_d3d11_test test/rhi_d3d11_test.c ${_ico_rhi_test_common})
    # the thread submit cell's second thread (rhi_test_common.c threadSubmitCell)
    target_link_libraries(rhi_d3d11_test PRIVATE ico_thread)
    target_include_directories(rhi_d3d11_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/test/shaders")
    target_compile_options(rhi_d3d11_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
    target_link_libraries(rhi_d3d11_test PRIVATE ico_rhi user32)
    target_link_options(rhi_d3d11_test PRIVATE -mwindows -static)
    if(SDL3_FOUND)
        target_compile_definitions(rhi_d3d11_test PRIVATE ICO_RHI_HAVE_SDL=1)
        target_link_libraries(rhi_d3d11_test PRIVATE SDL3::SDL3)
        ico_copy_sdl3_dll(rhi_d3d11_test)
    endif()
    if(ICO_RUN_TESTS)
        add_test(NAME rhi_d3d11 COMMAND rhi_d3d11_test --console)
        set_tests_properties(rhi_d3d11 PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()
