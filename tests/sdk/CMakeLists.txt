add_executable(cgb_sdk_test cgb_sdk_test.c)
set_target_properties(cgb_sdk_test PROPERTIES
    C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS OFF LINKER_LANGUAGE CXX)
target_link_libraries(cgb_sdk_test PRIVATE corvus_cgb_sdk)
add_test(NAME cgb_sdk COMMAND cgb_sdk_test)
