cmake_minimum_required(VERSION 3.14)
project(CrashSimulator VERSION 3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ─── Output directories ───────────────────────────────────────────────────────
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ─── 1. Crash Simulator (independent application) ────────────────────────────
set(SIMULATOR_SOURCES
    simulator/src/simulator_main.cpp
    simulator/src/Simulator.cpp
    simulator/src/Randomizer.cpp
)

add_executable(crash_simulator ${SIMULATOR_SOURCES})

target_include_directories(crash_simulator PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/simulator/include
)

target_compile_options(crash_simulator PRIVATE
    -Wall -Wextra
    $<$<CONFIG:Debug>:-g -O0 -rdynamic>
    $<$<CONFIG:Release>:-O2>
)

target_link_libraries(crash_simulator PRIVATE pthread)

# ─── Install targets ──────────────────────────────────────────────────────────
install(TARGETS crash_simulator
    RUNTIME DESTINATION bin
)
