# Sonde locale de validation, aucune ROM incluse.
add_executable(cgb_rom_probe rom_probe.cpp)
target_link_libraries(cgb_rom_probe PRIVATE corvus_cgb)

find_package(Python3 QUIET COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME cgb_rom_probe_protocol
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/tests/cgb/rom_probe_test.py" "$<TARGET_FILE:cgb_rom_probe>")
endif()
