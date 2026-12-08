# cmake/IcoShaders.cmake: the build-time shader toolchain.
#
# One HLSL source per shader family, one DXC invocation per entry and target:
# SPIR-V for Vulkan, signed DXIL for D3D12. The blobs are embedded as C
# arrays in a generated shaders_gen.c/.h (table g_icoShaders). No runtime
# compiler. DXC is a build tool: it runs on the build host whatever the
# target preset is, and nothing links against it.
#
#   ico_add_shader(<name> <file.hlsl> <entry> <stage>)
#       stage: vertex | fragment | compute (vs | ps | cs accepted; compute:
#       the VU record's compute builds alone). <file> is relative to
#       the calling directory. <name> is the lookup key in the table.
#   ico_add_shader(<name> <file.hlsl> <entry> <stage> DEFINES <D=V>... SUFFIX <s>)
#       the same entry compiled with the macros given (DXC -D); the table key
#       is <name><s> (the *_nodual entries of the two-pass blend fallback,
#       ICO_NO_DUAL=1).
#   ico_add_shader(<name> ... NO_GLSL_ES <reason>)
#       no OpenGL ES text for the entry (an empty file, the reason printed by
#       tools/spirv_to_glsl.py --es-none): the Vulkan-only builds.
#   ico_add_shader(<name> <file.hlsl> <entry> <stage> HLSL2018)
#       compiled as HLSL 2018 (DXC -HV 2018) for SPIR-V and DXIL: the
#       vendored AMD FidelityFX headers (port/third_party/fsr1, fsr1.hlsl)
#       use the vector ?: that HLSL 2021, DXC's default, refuses.
#   ico_shaders_library(<target>)
#       after the last ico_add_shader: builds the static library <target>
#       holding shaders_gen.c, with shaders_gen.h on its public include path.
#
# ICO_SHADERS_DXIL=OFF (the android-arm64 preset) compiles SPIR-V only: the
# table's dxil is NULL with dxil_len 0, for a target without the D3D12
# backend.
#
# The table has four more columns for the other backends (the manifest
# line is name|stage|entry|spv|dxil|glsl|hlslfile|defines|glsl_es):
#   glsl      the GLSL translated from the SPIR-V for the OpenGL backend
#             (ICO_SHADERS_GLSL, tools/spirv_to_glsl.py: SPIRV-Cross, GLSL
#             4.30; deflated by embed_shaders.py, inflated by the backend).
#             The file of an entry GLSL cannot express (an input-attachment
#             build) is empty and embeds as none (glsl NULL, glsl_len 0); "-"
#             everywhere with the option off. The option defaults ON when
#             ICO_RHI_OPENGL is ON and SPIRV-Cross is there
#             (tools/fetch_deps.sh section 9; ICO_SPIRV_CROSS overrides the
#             path); a build tool like DXC, never linked or shipped
#   glsl_es   the OpenGL ES text, ESSL 3.20 (ICO_SHADERS_GLSL_ES,
#             tools/spirv_to_glsl.py --es: highp throughout, the storage
#             blocks at port/rhi/gl/gl_es_bind.h's points), in <name>.es.glsl
#             beside the GLSL, deflated the same way with the noperspective
#             varyings' locations (IcoShaderBlob.glsl_es_noperspective). An
#             entry with no ES text (no GLSL, NO_GLSL_ES, the interlock builds,
#             a vertex storage write) has an empty file and embeds as none.
#             Independent of ICO_SHADERS_GLSL (each column on or off alone);
#             the same default
#   hlslfile  the HLSL file's name and defines the entry's -D macros
#             ("A=1,B=2", "" for none): what the Direct3D 11 backend compiles
#             at run time from the embedded sources (ICO_SHADERS_HLSL_SOURCE:
#             g_icoShaderSources holds every file of port/shaders; off, the
#             table is empty)
#
# shaders_d3d11_check (ICO_SHADERS_D3D11_CHECK, default ON; a target outside
# `all`, which the CI's linux job builds): every entry compiled again by DXC to
# a discarded DXIL blob with -D ICO_D3D11=1 -HV 2018, the macro the Direct3D 11
# backend's run-time FXC compile defines (reg.hlsli's flat registers) and the
# language version nearest FXC's. It proves the D3D11 preprocessing compiles
# on the build hosts; FXC itself (shader model 5.0) runs only on Windows, at
# run time (docs/port/SHADERS.md, "Direct3D 11: run-time compile").
#
# DXC comes from tools/fetch_deps.sh (tools/toolchain/deps/dxc); ICO_DXC
# overrides the path. Without a compiler the shaders are left out
# (ICO_SHADERS_AVAILABLE is false), as the other fetched dependencies are.

set(ICO_DXC "" CACHE FILEPATH "DXC executable (default: tools/toolchain/deps/dxc/bin/dxc)")
option(ICO_SHADERS_DXIL "Also compile the shaders to DXIL for the D3D12 backend" ON)
set(ICO_SPIRV_CROSS "" CACHE FILEPATH
    "SPIRV-Cross executable (default: tools/toolchain/deps/spirv-cross/bin/spirv-cross)")
set(_ico_spirv_cross "${ICO_SPIRV_CROSS}")
if(NOT _ico_spirv_cross)
    set(_ico_spirv_cross "${ICO_DEPS_DIR}/spirv-cross/bin/spirv-cross")
endif()
set(ICO_SPIRV_CROSS_EXE "${_ico_spirv_cross}")
set(_ico_glsl_default OFF)
if(ICO_RHI_OPENGL AND EXISTS "${ICO_SPIRV_CROSS_EXE}")
    set(_ico_glsl_default ON)
endif()
option(ICO_SHADERS_GLSL "Also translate the shaders to GLSL for the OpenGL backend" ${_ico_glsl_default})
option(ICO_SHADERS_GLSL_ES "Also translate the shaders to ESSL for the OpenGL ES backend"
       ${_ico_glsl_default})
foreach(_col ICO_SHADERS_GLSL ICO_SHADERS_GLSL_ES)
    if(${_col} AND NOT EXISTS "${ICO_SPIRV_CROSS_EXE}")
        message(FATAL_ERROR "${_col} is ON but there is no SPIRV-Cross at ${ICO_SPIRV_CROSS_EXE} "
                            "(run tools/fetch_deps.sh, or set ICO_SPIRV_CROSS)")
    endif()
endforeach()
if(ICO_RHI_OPENGL AND NOT ICO_SHADERS_GLSL AND NOT ICO_SHADERS_GLSL_ES)
    # the OpenGL backend links, but every shader it would load is missing:
    # the Graphics API row and Automatic's fallback still offer it
    message(WARNING "ICO_RHI_OPENGL is ON without GLSL shaders (no SPIRV-Cross at "
                    "${ICO_SPIRV_CROSS_EXE}, or ICO_SHADERS_GLSL OFF): the OpenGL backend is "
                    "built but cannot draw. Run tools/fetch_deps.sh, set ICO_SPIRV_CROSS, or set "
                    "ICO_RHI_OPENGL=OFF")
endif()
option(ICO_SHADERS_HLSL_SOURCE "Embed the HLSL sources for the Direct3D 11 backend's run-time compile"
       ${ICO_RHI_D3D11})
option(ICO_SHADERS_D3D11_CHECK "Add the shaders_d3d11_check target (DXC with ICO_D3D11=1)" ON)

set(ICO_SHADERS_AVAILABLE FALSE)
set(_ico_dxc "${ICO_DXC}")
if(NOT _ico_dxc)
    set(_ico_dxc "${ICO_DEPS_DIR}/dxc/bin/dxc")
endif()
if(EXISTS "${_ico_dxc}" AND Python3_EXECUTABLE)
    set(ICO_SHADERS_AVAILABLE TRUE)
endif()
set(ICO_DXC_EXE "${_ico_dxc}")
set(ICO_SHADER_DIR "${CMAKE_SOURCE_DIR}/port/shaders")
# vendored shader headers, unmodified (docs/THIRD_PARTY.md): included by base
# name from port/shaders (DXC -I; the Direct3D 11 sources embed them too)
set(ICO_SHADER_THIRD_PARTY_DIRS "${CMAKE_SOURCE_DIR}/port/third_party/fsr1")
set(ICO_SHADER_OUT_DIR "${CMAKE_BINARY_DIR}/shaders")

# The flags that map HLSL registers to the Vulkan backend's bindings: b0.. at
# 0, t at 16, s at 32, u at 48 (the register number is the RHI slot).
# Target vulkan1.0 (SPIR-V 1.0): the blobs then load on Vulkan 1.0 devices
# (Android 8, issue 158). The shaders use only Vulkan 1.0 capabilities
# (Shader, InputAttachment, SampleRateShading, ImageQuery; the interlock ones
# through SPV_EXT_fragment_shader_interlock), so DXC emits the same
# instruction stream at 1.0 as at 1.1; only the header's version word differs
# (tools/spirv_header_diff.py compares two sets with it masked; the
# spirv_check test holds every module to version 1.0).
set(ICO_DXC_SPIRV_FLAGS -spirv -fspv-target-env=vulkan1.0
    -fvk-b-shift 0 all -fvk-t-shift 16 all -fvk-s-shift 32 all -fvk-u-shift 48 all)
# -WX: a shader warning fails the build. -Zi is not used: no debug info in the
# embedded blobs.
set(ICO_DXC_COMMON_FLAGS -O3 -WX -I "${ICO_SHADER_DIR}")
foreach(_d IN LISTS ICO_SHADER_THIRD_PARTY_DIRS)
    list(APPEND ICO_DXC_COMMON_FLAGS -I "${_d}")
endforeach()

set_property(GLOBAL PROPERTY ICO_SHADER_MANIFEST "")
set_property(GLOBAL PROPERTY ICO_SHADER_BLOBS "")
set_property(GLOBAL PROPERTY ICO_SHADER_D3D11_CHECKS "")

function(ico_add_shader name file entry stage)
    if(NOT ICO_SHADERS_AVAILABLE)
        return()
    endif()
    cmake_parse_arguments(PARSE_ARGV 4 _ico_sh "HLSL2018" "SUFFIX;NO_GLSL_ES" "DEFINES")
    set(name "${name}${_ico_sh_SUFFIX}")
    set(_ico_sh_d "")
    foreach(_d IN LISTS _ico_sh_DEFINES)
        list(APPEND _ico_sh_d -D "${_d}")
    endforeach()
    if(_ico_sh_HLSL2018)
        list(APPEND _ico_sh_d -HV 2018)
    endif()
    # the manifest's defines column: "A=1,B=2" (a comma, not the list's
    # semicolon, so the manifest line stays one string)
    list(JOIN _ico_sh_DEFINES "," _ico_sh_defines)
    get_filename_component(_ico_sh_hlslfile "${file}" NAME)
    string(TOLOWER "${stage}" stage_l)
    if(stage_l STREQUAL "vertex" OR stage_l STREQUAL "vs")
        set(stage_n vertex)
        set(profile vs_6_0)
    elseif(stage_l STREQUAL "fragment" OR stage_l STREQUAL "ps" OR stage_l STREQUAL "pixel")
        set(stage_n fragment)
        set(profile ps_6_0)
    elseif(stage_l STREQUAL "compute" OR stage_l STREQUAL "cs")
        # the VU record's compute builds alone (port/rhi/rhi.h RHI_STAGE_COMPUTE)
        set(stage_n compute)
        set(profile cs_6_0)
    else()
        message(FATAL_ERROR "ico_add_shader(${name}): stage must be vertex, fragment or compute")
    endif()
    get_filename_component(src "${file}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    set(spv "${ICO_SHADER_OUT_DIR}/${name}.spv")
    # The headers a shader includes come from DXC itself (-MF: a Makefile
    # dependency file whose target is the -Fo path, the SPIR-V output and the
    # command's first OUTPUT), so a header edit rebuilds only the shaders that
    # include it. Other generators (no DEPFILE for custom commands) depend on
    # every header.
    if(CMAKE_GENERATOR MATCHES "Ninja|Makefiles")
        set(_ico_sh_dep "${ICO_SHADER_OUT_DIR}/${name}.d")
        set(_ico_sh_depfile DEPFILE "${_ico_sh_dep}")
        # -MF with -Fo writes only the dependency file (no output blob), so it
        # is a command of its own, after the compile
        set(_ico_sh_depcmd COMMAND "${ICO_DXC_EXE}" ${ICO_DXC_SPIRV_FLAGS} ${ICO_DXC_COMMON_FLAGS}
            ${_ico_sh_d} -T ${profile} -E ${entry} "${src}" -Fo "${spv}" -MF "${_ico_sh_dep}")
        set(_hlsli "")
    else()
        set(_ico_sh_depfile "")
        set(_ico_sh_depcmd "")
        file(GLOB _hlsli CONFIGURE_DEPENDS "${ICO_SHADER_DIR}/*.hlsli")
        foreach(_d IN LISTS ICO_SHADER_THIRD_PARTY_DIRS)
            file(GLOB _g CONFIGURE_DEPENDS "${_d}/*.h")
            list(APPEND _hlsli ${_g})
        endforeach()
    endif()
    if(ICO_SHADERS_DXIL)
        set(dxil "${ICO_SHADER_OUT_DIR}/${name}.dxil")
        add_custom_command(
            OUTPUT "${spv}" "${dxil}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${ICO_SHADER_OUT_DIR}"
            COMMAND "${ICO_DXC_EXE}" ${ICO_DXC_SPIRV_FLAGS} ${ICO_DXC_COMMON_FLAGS}
                    ${_ico_sh_d} -T ${profile} -E ${entry} "${src}" -Fo "${spv}"
            COMMAND "${ICO_DXC_EXE}" ${ICO_DXC_COMMON_FLAGS}
                    ${_ico_sh_d} -T ${profile} -E ${entry} "${src}" -Fo "${dxil}"
            ${_ico_sh_depcmd}
            DEPENDS "${src}" ${_hlsli} "${ICO_DXC_EXE}"
            ${_ico_sh_depfile}
            COMMENT "DXC ${name} (${entry}, ${profile}): SPIR-V and DXIL"
            VERBATIM)
        set_property(GLOBAL APPEND PROPERTY ICO_SHADER_BLOBS "${spv}" "${dxil}")
    else()
        # "-": no DXIL for this shader (embed_shaders.py)
        set(dxil "-")
        add_custom_command(
            OUTPUT "${spv}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${ICO_SHADER_OUT_DIR}"
            COMMAND "${ICO_DXC_EXE}" ${ICO_DXC_SPIRV_FLAGS} ${ICO_DXC_COMMON_FLAGS}
                    ${_ico_sh_d} -T ${profile} -E ${entry} "${src}" -Fo "${spv}"
            ${_ico_sh_depcmd}
            DEPENDS "${src}" ${_hlsli} "${ICO_DXC_EXE}"
            ${_ico_sh_depfile}
            COMMENT "DXC ${name} (${entry}, ${profile}): SPIR-V"
            VERBATIM)
        set_property(GLOBAL APPEND PROPERTY ICO_SHADER_BLOBS "${spv}")
    endif()
    # the GLSL column: the translation of the SPIR-V (ICO_SHADERS_GLSL,
    # tools/spirv_to_glsl.py; an empty file for a module GLSL cannot express),
    # else "-"
    set(glsl "-")
    if(ICO_SHADERS_GLSL)
        set(glsl "${ICO_SHADER_OUT_DIR}/${name}.glsl")
        add_custom_command(
            OUTPUT "${glsl}"
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/spirv_to_glsl.py"
                    --spirv-cross "${ICO_SPIRV_CROSS_EXE}" --in "${spv}" --out "${glsl}"
            DEPENDS "${spv}" "${CMAKE_SOURCE_DIR}/tools/spirv_to_glsl.py" "${ICO_SPIRV_CROSS_EXE}"
            COMMENT "SPIRV-Cross ${name}: GLSL"
            VERBATIM)
        set_property(GLOBAL APPEND PROPERTY ICO_SHADER_BLOBS "${glsl}")
    endif()
    # the OpenGL ES column (ICO_SHADERS_GLSL_ES, tools/spirv_to_glsl.py --es;
    # an empty file for an entry with no ES text), else "-"
    set(glsl_es "-")
    if(ICO_SHADERS_GLSL_ES)
        set(glsl_es "${ICO_SHADER_OUT_DIR}/${name}.es.glsl")
        set(_ico_sh_esnone "")
        if(_ico_sh_NO_GLSL_ES)
            set(_ico_sh_esnone --es-none "${_ico_sh_NO_GLSL_ES}")
        endif()
        add_custom_command(
            OUTPUT "${glsl_es}"
            COMMAND "${Python3_EXECUTABLE}" -I "${CMAKE_SOURCE_DIR}/tools/spirv_to_glsl.py"
                    --spirv-cross "${ICO_SPIRV_CROSS_EXE}" --es ${_ico_sh_esnone}
                    --es-bind "${CMAKE_SOURCE_DIR}/port/rhi/gl/gl_es_bind.h"
                    --in "${spv}" --out "${glsl_es}"
            DEPENDS "${spv}" "${CMAKE_SOURCE_DIR}/tools/spirv_to_glsl.py" "${ICO_SPIRV_CROSS_EXE}"
                    "${CMAKE_SOURCE_DIR}/port/rhi/gl/gl_es_bind.h"
            COMMENT "SPIRV-Cross ${name}: OpenGL ES"
            VERBATIM)
        set_property(GLOBAL APPEND PROPERTY ICO_SHADER_BLOBS "${glsl_es}")
    endif()
    set_property(GLOBAL APPEND PROPERTY ICO_SHADER_MANIFEST
                 "${name}|${stage_n}|${entry}|${spv}|${dxil}|${glsl}|${_ico_sh_hlslfile}|${_ico_sh_defines}|${glsl_es}")
    # shaders_d3d11_check's line for the entry (ico_shaders_library)
    set_property(GLOBAL APPEND PROPERTY ICO_SHADER_D3D11_CHECKS
                 "${name}|${profile}|${entry}|${src}|${_ico_sh_defines}")
endfunction()

function(ico_shaders_library target)
    if(NOT ICO_SHADERS_AVAILABLE)
        message(STATUS "ico: shaders not built: no DXC at ${ICO_DXC_EXE} (run tools/fetch_deps.sh)")
        return()
    endif()
    get_property(manifest GLOBAL PROPERTY ICO_SHADER_MANIFEST)
    get_property(blobs GLOBAL PROPERTY ICO_SHADER_BLOBS)
    list(JOIN manifest "\n" manifest_text)
    file(WRITE "${ICO_SHADER_OUT_DIR}/manifest.txt.tmp" "${manifest_text}\n")
    file(COPY_FILE "${ICO_SHADER_OUT_DIR}/manifest.txt.tmp" "${ICO_SHADER_OUT_DIR}/manifest.txt"
         ONLY_IF_DIFFERENT)
    file(REMOVE "${ICO_SHADER_OUT_DIR}/manifest.txt.tmp")
    execute_process(COMMAND "${ICO_DXC_EXE}" --version OUTPUT_VARIABLE _ver ERROR_VARIABLE _ver
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    string(REGEX MATCH "[^\n]*" _ver_line "${_ver}")
    set(ICO_DXC_VERSION "${_ver_line}" CACHE INTERNAL "")
    # the embedded HLSL sources (ICO_SHADERS_HLSL_SOURCE): every file of
    # port/shaders the entries include, by name
    set(_ico_sh_sources "")
    set(_ico_sh_sources_arg "")
    if(ICO_SHADERS_HLSL_SOURCE)
        file(GLOB _ico_sh_sources CONFIGURE_DEPENDS "${ICO_SHADER_DIR}/*.hlsl"
             "${ICO_SHADER_DIR}/*.hlsli" "${ICO_SHADER_DIR}/*.h")
        # the vendored headers the entries include, by base name too
        foreach(_d IN LISTS ICO_SHADER_THIRD_PARTY_DIRS)
            file(GLOB _g CONFIGURE_DEPENDS "${_d}/*.h")
            list(APPEND _ico_sh_sources ${_g})
        endforeach()
        list(SORT _ico_sh_sources)
        set(_ico_sh_sources_arg --sources ${_ico_sh_sources})
    endif()
    add_custom_command(
        OUTPUT "${ICO_SHADER_OUT_DIR}/shaders_gen.c" "${ICO_SHADER_OUT_DIR}/shaders_gen.h"
        COMMAND "${Python3_EXECUTABLE}" "${ICO_SHADER_DIR}/embed_shaders.py"
                "${ICO_SHADER_OUT_DIR}/manifest.txt" "${ICO_SHADER_OUT_DIR}" "DXC ${ICO_DXC_VERSION}"
                ${_ico_sh_sources_arg}
        DEPENDS ${blobs} "${ICO_SHADER_OUT_DIR}/manifest.txt" "${ICO_SHADER_DIR}/embed_shaders.py"
                ${_ico_sh_sources}
        COMMENT "Embedding shaders into shaders_gen.c"
        VERBATIM)
    add_library(${target} STATIC "${ICO_SHADER_OUT_DIR}/shaders_gen.c")
    target_include_directories(${target} PUBLIC "${ICO_SHADER_OUT_DIR}")
    target_compile_options(${target} PRIVATE ${ICO_SEMANTIC_OPTIONS})
    if(NOT ICO_SHADERS_DXIL)
        # the table's users that check the DXIL (shaders_table_test)
        target_compile_definitions(${target} INTERFACE ICO_SHADERS_NO_DXIL=1)
    endif()
    if(NOT ICO_SHADERS_GLSL)
        target_compile_definitions(${target} INTERFACE ICO_SHADERS_NO_GLSL=1)
    endif()
    if(NOT ICO_SHADERS_GLSL_ES)
        target_compile_definitions(${target} INTERFACE ICO_SHADERS_NO_GLSL_ES=1)
    endif()
    if(NOT ICO_SHADERS_HLSL_SOURCE)
        target_compile_definitions(${target} INTERFACE ICO_SHADERS_NO_HLSL_SOURCE=1)
    endif()
    # shaders_d3d11_check: every entry with ICO_D3D11=1, the blobs discarded
    # (written under shaders/d3d11_check, never embedded)
    if(ICO_SHADERS_D3D11_CHECK)
        get_property(_checks GLOBAL PROPERTY ICO_SHADER_D3D11_CHECKS)
        set(_chk_dir "${ICO_SHADER_OUT_DIR}/d3d11_check")
        set(_chk_cmds "")
        foreach(_c IN LISTS _checks)
            if(NOT _c MATCHES "^([^|]*)\\|([^|]*)\\|([^|]*)\\|([^|]*)\\|(.*)$")
                message(FATAL_ERROR "shaders_d3d11_check: malformed line ${_c}")
            endif()
            set(_n "${CMAKE_MATCH_1}")
            set(_p "${CMAKE_MATCH_2}")
            set(_e "${CMAKE_MATCH_3}")
            set(_s "${CMAKE_MATCH_4}")
            set(_defs "${CMAKE_MATCH_5}")
            set(_d "")
            if(_defs)
                string(REPLACE "," ";" _defs "${_defs}")
                foreach(_x IN LISTS _defs)
                    list(APPEND _d -D "${_x}")
                endforeach()
            endif()
            list(APPEND _chk_cmds COMMAND "${ICO_DXC_EXE}" ${ICO_DXC_COMMON_FLAGS} -HV 2018
                 -D ICO_D3D11=1 ${_d} -T ${_p} -E ${_e} "${_s}" -Fo "${_chk_dir}/${_n}.dxil")
        endforeach()
        list(LENGTH _checks _chk_count)
        add_custom_target(shaders_d3d11_check
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${_chk_dir}"
            ${_chk_cmds}
            COMMENT "DXC: ${_chk_count} shader entries with ICO_D3D11=1 (Direct3D 11 preprocessing)"
            VERBATIM)
    endif()
    set(ICO_SHADERS_TARGET ${target} PARENT_SCOPE)
endfunction()
