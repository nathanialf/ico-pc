# further_held.cmake: which rule kept play under the rate its times allow
# (further_held.c, further_held.h), and its test: a block under the rate, one
# at it, one with the allowance dropped, no times, a short buffer, the line
# word for word
target_sources(ico_platform PRIVATE further_held.c)
add_executable(further_held_test test/further_held_test.c)
target_include_directories(further_held_test PRIVATE "${ICO_COMPAT_DIR}")
target_compile_options(further_held_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(further_held_test PRIVATE ico_platform)
# the present allowance's try after a drop (pace_policy.c), as the line's reasons name it
add_executable(pace_retry_test test/pace_retry_test.c)
target_include_directories(pace_retry_test PRIVATE "${ICO_COMPAT_DIR}")
target_compile_options(pace_retry_test PRIVATE ${ICO_SEMANTIC_OPTIONS} ${ICO_PORT_WARNINGS})
target_link_libraries(pace_retry_test PRIVATE ico_platform)
if(ICO_RUN_TESTS)
    add_test(NAME further_held COMMAND further_held_test)
    add_test(NAME pace_retry COMMAND pace_retry_test)
    # that try over a grid of causes, against the doubled waits: pace_rate_test's model
    add_test(NAME pace_sweep COMMAND pace_rate_test sweep)
endif()
