add_library(raven_cgb STATIC
    src/cpu/cpu.cpp
    src/memory/bus.cpp
)
target_include_directories(raven_cgb PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>")
