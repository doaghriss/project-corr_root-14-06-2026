cmake_minimum_required(VERSION 3.14)
project(CrashAnalyzer VERSION 3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ─── Output directories ───────────────────────────────────────────────────────
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ─── 1. Crash Analyzer (intelligent module) ──────────────────────────────────
set(ANALYZER_SOURCES
    analyzer/src/main.cpp
    analyzer/src/CoreAnalyzer.cpp
    analyzer/src/CSVExporter.cpp
    analyzer/src/DatabaseManager.cpp
    analyzer/src/PatternMatcher.cpp
    analyzer/src/SolutionProposer.cpp
    analyzer/src/CoreFileParser.cpp
)

add_executable(crash_analyzer ${ANALYZER_SOURCES})

target_include_directories(crash_analyzer PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/analyzer/include
)

if(MSVC)
    target_compile_options(crash_analyzer PRIVATE /W4)
else()
    target_compile_options(crash_analyzer PRIVATE
        -Wall -Wextra
        $<$<CONFIG:Debug>:-g -O0>
        $<$<CONFIG:Release>:-O2>
    )
endif()

if(NOT MSVC)
    target_compile_definitions(crash_analyzer PRIVATE PLATFORM_LINUX)
endif()

find_package(SQLite3 QUIET)
if(SQLite3_FOUND)
    target_compile_definitions(crash_analyzer PRIVATE HAVE_SQLITE3)
    target_include_directories(crash_analyzer PRIVATE ${SQLite3_INCLUDE_DIRS})
    if(MSVC)
        target_link_libraries(crash_analyzer PRIVATE ${SQLite3_LIBRARIES})
        # Link dbghelp on Windows for optional minidump parsing
        target_link_libraries(crash_analyzer PRIVATE Dbghelp)
    else()
        target_link_libraries(crash_analyzer PRIVATE ${SQLite3_LIBRARIES} stdc++fs)
    endif()
else()
    target_compile_definitions(crash_analyzer PRIVATE NO_SQLITE3)
    if(NOT MSVC)
        target_link_libraries(crash_analyzer PRIVATE sqlite3 stdc++fs)
    endif()
endif()

# ─── 2. Automated Test Suite ──────────────────────────────────────────────────
add_executable(test_suite test/test_suite.cpp)

target_include_directories(test_suite PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/analyzer/include
)

if(MSVC)
    target_compile_options(test_suite PRIVATE /W4)
else()
    target_compile_options(test_suite PRIVATE -Wall -g)
    target_link_libraries(test_suite PRIVATE pthread)
endif()

# ─── 3. Core Dump Handler (OS kernel integration) ─────────────────────────────
# set(COREDUMP_SOURCES
#     coredump_handler/src/CoreDump.cpp
#     coredump_handler/src/SystemMetrics.cpp
#     coredump_handler/src/BacktraceCollector.cpp
#     coredump_handler/src/CoreDumpConfig.cpp
#     coredump_handler/src/main.cpp
# )

# add_executable(coredump_handler ${COREDUMP_SOURCES})

# target_include_directories(coredump_handler PRIVATE
#     ${CMAKE_CURRENT_SOURCE_DIR}/coredump_handler/inc
# )

# target_compile_options(coredump_handler PRIVATE
#     -Wall -Wextra -g -rdynamic
# )

# target_link_libraries(coredump_handler PRIVATE pthread dl)
# target_compile_definitions(coredump_handler PRIVATE PLATFORM_LINUX)

# # ─── Install targets ──────────────────────────────────────────────────────────
# install(TARGETS crash_analyzer coredump_handler
#     RUNTIME DESTINATION bin
# )
