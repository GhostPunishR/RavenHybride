cmake_minimum_required(VERSION 4.2)
project(RavenHybride LANGUAGES CXX)

include(CTest)
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(raven_phase0 SHARED tests/toolchain/probe.cpp)

find_program(CARGO_EXECUTABLE cargo REQUIRED)
find_program(RUSTC_EXECUTABLE rustc REQUIRED)
set(RAVEN_RUST_TARGET "" CACHE STRING "Triplet Rust explicite pour la compilation croisée")
if(ANDROID AND NOT RAVEN_RUST_TARGET STREQUAL "aarch64-linux-android")
    message(FATAL_ERROR "Android ARM64 exige RAVEN_RUST_TARGET=aarch64-linux-android")
endif()
if(CMAKE_CROSSCOMPILING AND NOT RAVEN_RUST_TARGET)
    message(FATAL_ERROR "Indiquer le triplet Rust pour la compilation croisée")
endif()
if(NOT RAVEN_RUST_TARGET)
    execute_process(COMMAND "${RUSTC_EXECUTABLE}" -vV
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_VARIABLE rust_info COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCH "host: ([^\r\n]+)" rust_host "${rust_info}")
    set(RAVEN_RUST_TARGET "${CMAKE_MATCH_1}")
    if(NOT RAVEN_RUST_TARGET)
        message(FATAL_ERROR "Triplet hôte Rust introuvable")
    endif()
endif()

set(cargo_dir "${CMAKE_BINARY_DIR}/cargo")
set(probe_exe "${cargo_dir}/${RAVEN_RUST_TARGET}/release/ravenhybride_phase0${CMAKE_EXECUTABLE_SUFFIX}")
add_custom_command(OUTPUT "${probe_exe}"
    COMMAND "${CMAKE_COMMAND}" -E env "CARGO_TARGET_DIR=${cargo_dir}"
        "${CARGO_EXECUTABLE}" rustc --locked --release --target "${RAVEN_RUST_TARGET}"
        --manifest-path "${CMAKE_SOURCE_DIR}/tests/toolchain/Cargo.toml"
        -- -L "native=$<TARGET_LINKER_FILE_DIR:raven_phase0>"
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    DEPENDS raven_phase0 tests/toolchain/probe.rs tests/toolchain/Cargo.toml tests/toolchain/Cargo.lock rust-toolchain.toml
    VERBATIM)
add_custom_target(phase0_abi ALL DEPENDS "${probe_exe}")

if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_test(NAME phase0_abi COMMAND "${probe_exe}")
    if(WIN32)
        set(loader_path PATH)
    elseif(APPLE)
        set(loader_path DYLD_LIBRARY_PATH)
    else()
        set(loader_path LD_LIBRARY_PATH)
    endif()
    set_tests_properties(phase0_abi PROPERTIES
        ENVIRONMENT_MODIFICATION "${loader_path}=path_list_prepend:$<TARGET_FILE_DIR:raven_phase0>")
endif()
