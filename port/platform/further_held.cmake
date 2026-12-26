# further_held.cmake: which rule kept play under the rate its times allow
# (further_held.c, further_held.h), and its test: a block under the rate, one
# at it, one with the allowance dropped, no times, a short buffer, the line
# word for word
target_sources(ico_platform PRIVATE further_held.c)
add_executable(further_held_test test/further_held_test.c)
target_include_directories(further_held_test PRIVATE "${ICO_COMPAT_DIR}")
target_compile_options(further_held_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(further_held_test PRIVATE ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME further_held COMMAND further_held_test)
endif()
