add_executable(cgb_cpu_test cpu_test.cpp)
target_link_libraries(cgb_cpu_test PRIVATE raven_cgb)
add_test(NAME cgb_cpu COMMAND cgb_cpu_test)

add_executable(cgb_memory_test memory_test.cpp)
target_link_libraries(cgb_memory_test PRIVATE raven_cgb)
add_test(NAME cgb_memory COMMAND cgb_memory_test)

add_executable(cgb_timer_test timer_test.cpp)
target_link_libraries(cgb_timer_test PRIVATE raven_cgb)
add_test(NAME cgb_timer COMMAND cgb_timer_test)
