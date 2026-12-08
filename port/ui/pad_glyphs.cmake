# port/ui/pad_glyphs.cmake (included by port/ui/CMakeLists.txt): the
# button pictures of other controllers (issue 187, pad_glyphs.c), the 30
# files of port/assets/buttons embedded as C arrays at build time by
# embed_font.cmake, generated in the build directory (not tracked):
#   the 28 set pictures <set>/<button>.svg: ui_pad_<set>_<button>_svg[] and
#   _size.  Every set has the eight buttons; the sets whose controllers have
#   stick buttons (xbox, nintendo) also have l3 and r3 (the Wii Classic
#   Controller has none: pad_glyphs.c lists the same sets).
#   the 2 source pictures (_ui_pad_glyph_source_pictures, one entry a line:
#   <dir>/<file>:<controller source>, the source's name as the bindings name
#   it): a trigger pulled all the way (its full-pull stage), on any
#   controller and in any set: ui_pad_<dir>_<file>_svg[] and _size.
#   pad_glyphs.c lists the same pictures (PAD_GLYPHS_SRC_*).
# Configure stops when a listed file is missing: a set the program was
# built without could not be complete.
#
#   _ui_pad_glyph_data   the 30 generated sources (every program that
#                        compiles pad_glyphs.c compiles them too)
set(_ui_pad_glyph_sets xbox nintendo wii_classic)
set(_ui_pad_glyph_buttons cross circle square triangle l1 r1 l2 r2)
set(_ui_pad_glyph_stick_sets xbox nintendo)
set(_ui_pad_glyph_data "")
foreach(_set ${_ui_pad_glyph_sets})
    set(_btns ${_ui_pad_glyph_buttons})
    if(_set IN_LIST _ui_pad_glyph_stick_sets)
        list(APPEND _btns l3 r3)
    endif()
    foreach(_btn ${_btns})
        set(_svg "${CMAKE_SOURCE_DIR}/port/assets/buttons/${_set}/${_btn}.svg")
        if(NOT EXISTS "${_svg}")
            message(FATAL_ERROR
                    "port/ui/pad_glyphs.cmake: the button picture port/assets/buttons/${_set}/"
                    "${_btn}.svg is missing (each set has the eight cross, circle, square, "
                    "triangle, l1, r1, l2, r2, xbox and nintendo also l3 and r3: "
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
