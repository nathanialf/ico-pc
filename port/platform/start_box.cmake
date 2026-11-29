# start_box.cmake: the failed-start box's text (start_box.c, start_box.h) and
# its test, included at the end of port/platform/CMakeLists.txt.
target_sources(ico_platform PRIVATE start_box.c)

# start_box_test: CPU only: the backends' reasons (port/rhi/rhi_start_note.c:
# the first note of a backend kept, the player's names, the window's note for
# Vulkan and for another backend, the order, a cut at the buffer's end) and
# the box's text word for word on a computer and on a phone, with the notes
# and without (no version claimed on a computer; Vulkan 1.1 or 1.0 with its
# maintenance1 extension on a phone), the report file's sentence after it
add_executable(start_box_test test/start_box_test.c)
target_compile_options(start_box_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(start_box_test PRIVATE ico_platform ico_device_table)
if(ICO_RUN_TESTS)
    add_test(NAME start_box COMMAND start_box_test)
endif()
