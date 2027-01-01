add_library(raven_cgb_sdk STATIC src/cgb.cpp)
target_include_directories(raven_cgb_sdk PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>")
target_link_libraries(raven_cgb_sdk PRIVATE raven_cgb)
