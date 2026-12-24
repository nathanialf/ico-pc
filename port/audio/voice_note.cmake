# voice_note.cmake: the voices cut short and called again (voice_note.h),
# included by port/audio/CMakeLists.txt.
target_sources(ico_sndn2 PRIVATE voice_note.c)

# voice_note_test: the real sequencer, driver and SPU2 over a synthetic bank:
# a voice stopped before its end, one played out, a restart, a loop's voice
# taken, an effect's not noted, the lines word for word (CPU only)
add_executable(voice_note_test test/voice_note_test.c)
target_include_directories(voice_note_test PRIVATE "${CMAKE_SOURCE_DIR}/sce/libsndn2"
                           "${ICO_COMPAT_DIR}" "${CMAKE_SOURCE_DIR}/port/platform")
target_compile_options(voice_note_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(voice_note_test PRIVATE ico_sndn2)
if(ICO_RUN_TESTS)
    add_test(NAME voice_note COMMAND voice_note_test)
endif()
