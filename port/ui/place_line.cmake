# place_line.cmake: the log's place names (place_line.h), included at the end
# of port/ui/CMakeLists.txt.

# place_line_test: CPU only: every stage's name or none, the line word for word
add_executable(place_line_test test/place_line_test.c place_line.c menu_text.c menu_text_discs.c
               ${_ui_string_srcs})
target_include_directories(place_line_test PRIVATE ${_ico_ui_game_incs})
target_compile_options(place_line_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_GAME_LAYOUT_OPTIONS}
                       ${ICO_PORT_WARNINGS} "SHELL:-iquote ${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(place_line_test PRIVATE ico_region)
if(NOT WIN32)
    target_link_libraries(place_line_test PRIVATE m)
endif()
if(ICO_RUN_TESTS)
    add_test(NAME place_line COMMAND place_line_test)
endif()
