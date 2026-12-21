# port/ui/pad_glyphs.cmake (included by port/ui/CMakeLists.txt): the
# button pictures of other controllers (issue 187, pad_glyphs.c), the files
# of port/assets/buttons embedded as C arrays at build time by
# embed_font.cmake, generated in the build directory (not tracked):
#   the set pictures <set>/<button>.svg: ui_pad_<set>_<button>_svg[] and
#   _size.  _ui_pad_glyph_sets lists the sets (pad_glyphs.c kSetDir, the
#   same order); each set's list _ui_pad_glyph_set_<set> names the buttons
#   its controller has a picture for, by the PlayStation 2 button whose
#   place each takes (cross circle square triangle l1 r1 l2 r2 l3 r3 select).  A
#   button a set does not list shows the disc's picture or its word
#   (pad_glyphs.h); tools/check_button_pictures_allow.txt says why for each.
#   pad_glyphs.c's s_embedded lists the same files.
#   the 2 source pictures (_ui_pad_glyph_source_pictures, one entry a line:
#   <dir>/<file>:<controller source>, the source's name as the bindings name
#   it): a trigger pulled all the way (its full-pull stage), on any
#   controller and in any set: ui_pad_<dir>_<file>_svg[] and _size.
#   pad_glyphs.c lists the same pictures (PAD_GLYPHS_SRC_*).
# Configure stops when a listed file is missing: a set the program was
# built without could not be complete.
#
#   _ui_pad_glyph_data   the generated sources (every program that
#                        compiles pad_glyphs.c compiles them too)
set(_ui_pad_glyph_sets xbox nintendo wii_classic gamecube joycon ouya dreamcast first_xbox psp_vita
                       wii_remote wii_classic_pro n64 xbox_one stadia luna fire ps4 shield)
set(_ui_pad_glyph_set_xbox cross circle square triangle l1 r1 l2 r2 l3 r3 select)
set(_ui_pad_glyph_set_nintendo cross circle square triangle l1 r1 l2 r2 l3 r3 select)
set(_ui_pad_glyph_set_wii_classic cross circle square triangle l1 r1 l2 r2 select)
set(_ui_pad_glyph_set_gamecube cross circle square triangle r1 l2 r2)
set(_ui_pad_glyph_set_joycon cross circle square triangle l1 r1 l3)
set(_ui_pad_glyph_set_ouya cross circle square triangle l1 r1 l2 r2 l3 r3)
set(_ui_pad_glyph_set_dreamcast cross circle square triangle l1 r1 l2 r2 select)
set(_ui_pad_glyph_set_first_xbox cross circle square triangle l1 r1 l2 r2 l3 r3 select)
set(_ui_pad_glyph_set_psp_vita l1 r1)
set(_ui_pad_glyph_set_wii_remote cross circle square triangle l1 l2 select)
set(_ui_pad_glyph_set_wii_classic_pro cross circle square triangle l1 r1 l2 r2 select)
set(_ui_pad_glyph_set_n64 cross circle square triangle l1 r1 l2 r2 select)
set(_ui_pad_glyph_set_xbox_one cross circle square triangle l1 r1 l2 r2 l3 r3 select)
set(_ui_pad_glyph_set_stadia cross circle square triangle select)
set(_ui_pad_glyph_set_luna cross circle square triangle l1 r1 l2 r2 l3 r3 select)
set(_ui_pad_glyph_set_fire cross circle square triangle select)
set(_ui_pad_glyph_set_ps4 select)
set(_ui_pad_glyph_set_shield cross circle square triangle l1 r1 l2 r2 l3 r3 select)
set(_ui_pad_glyph_data "")
foreach(_set ${_ui_pad_glyph_sets})
    if(NOT DEFINED _ui_pad_glyph_set_${_set})
        message(FATAL_ERROR "port/ui/pad_glyphs.cmake: the set ${_set} has no list "
                            "_ui_pad_glyph_set_${_set} of its buttons")
    endif()
    foreach(_btn ${_ui_pad_glyph_set_${_set}})
        set(_svg "${CMAKE_SOURCE_DIR}/port/assets/buttons/${_set}/${_btn}.svg")
        if(NOT EXISTS "${_svg}")
            message(FATAL_ERROR
                    "port/ui/pad_glyphs.cmake: the button picture port/assets/buttons/${_set}/"
                    "${_btn}.svg is missing (_ui_pad_glyph_set_${_set} lists it: "
                    "port/assets/buttons/CREDIT.txt)")
        endif()
        set(_name "ui_pad_${_set}_${_btn}_svg")
        set(_out "${CMAKE_CURRENT_BINARY_DIR}/${_name}.c")
        add_custom_command(
            OUTPUT "${_out}"
            COMMAND "${CMAKE_COMMAND}" "-DIN=${_svg}" "-DOUT=${_out}" -DNAME=${_name} -P
                    "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
            DEPENDS "${_svg}" "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
            COMMENT "Embedding the button picture ${_set}/${_btn}.svg"
            VERBATIM)
        list(APPEND _ui_pad_glyph_data "${_out}")
    endforeach()
endforeach()
set(_ui_pad_glyph_source_pictures
    stages/l_full:lefttrigger_full
    stages/r_full:righttrigger_full
)
foreach(_entry ${_ui_pad_glyph_source_pictures})
    string(REPLACE ":" ";" _parts "${_entry}")
    list(GET _parts 0 _file)
    list(GET _parts 1 _source)
    set(_svg "${CMAKE_SOURCE_DIR}/port/assets/buttons/${_file}.svg")
    if(NOT EXISTS "${_svg}")
        message(FATAL_ERROR
                "port/ui/pad_glyphs.cmake: the button picture port/assets/buttons/${_file}.svg "
                "(the controller source ${_source}) is missing (port/assets/buttons/CREDIT.txt)")
    endif()
    string(REPLACE "/" "_" _stem "${_file}")
    set(_name "ui_pad_${_stem}_svg")
    set(_out "${CMAKE_CURRENT_BINARY_DIR}/${_name}.c")
    add_custom_command(
        OUTPUT "${_out}"
        COMMAND "${CMAKE_COMMAND}" "-DIN=${_svg}" "-DOUT=${_out}" -DNAME=${_name} -P
                "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
        DEPENDS "${_svg}" "${CMAKE_CURRENT_SOURCE_DIR}/embed_font.cmake"
        COMMENT "Embedding the button picture ${_file}.svg (${_source})"
        VERBATIM)
    list(APPEND _ui_pad_glyph_data "${_out}")
endforeach()
