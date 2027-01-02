add_library(corvus_cgb_sdk STATIC src/cgb.cpp)
target_include_directories(corvus_cgb_sdk PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>")
target_link_libraries(corvus_cgb_sdk PRIVATE corvus_cgb)
