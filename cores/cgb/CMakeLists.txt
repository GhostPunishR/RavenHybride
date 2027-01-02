add_library(corvus_cgb STATIC
    src/cartridge/cartridge.cpp
    src/cpu/cpu.cpp
    src/machine/machine.cpp
    src/memory/bus.cpp
    src/ppu/scanline_renderer.cpp
    src/ppu/bg_fetcher.cpp
    src/ppu/obj_fetcher.cpp
    src/apu/apu.cpp
    src/apu/pulse_channel.cpp
    src/apu/wave_channel.cpp
    src/apu/noise_channel.cpp
)
target_include_directories(corvus_cgb PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>")
