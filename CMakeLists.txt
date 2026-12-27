cmake_minimum_required(VERSION 4.2)
project(RavenHybride LANGUAGES CXX)

include(CTest)
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(RAVENHYBRIDE_BUILD_TOOLCHAIN_PROBE "Construire la preuve de toolchain" ${BUILD_TESTING})
if(RAVENHYBRIDE_BUILD_TOOLCHAIN_PROBE)
    add_subdirectory(tests/toolchain)
endif()
