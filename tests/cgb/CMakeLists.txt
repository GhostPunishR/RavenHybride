add_executable(cgb_cpu_test cpu_test.cpp)
target_link_libraries(cgb_cpu_test PRIVATE raven_cgb)
add_test(NAME cgb_cpu COMMAND cgb_cpu_test)
