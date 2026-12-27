# Sonde locale de validation, aucune ROM incluse.
add_executable(cgb_rom_probe rom_probe.cpp)
target_link_libraries(cgb_rom_probe PRIVATE raven_cgb)
