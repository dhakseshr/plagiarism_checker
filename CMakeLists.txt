cmake_minimum_required(VERSION 3.14)
project(plagiarism_checker
    VERSION 1.0.0
    DESCRIPTION "Token-based plagiarism detection using rolling hash and segment trees"
    LANGUAGES CXX
)

# ---------------------------------------------------------------------------
# Global settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default to Release if not specified
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS
        Debug Release RelWithDebInfo MinSizeRel)
endif()

# ---------------------------------------------------------------------------
# Compiler warnings and hardening
# ---------------------------------------------------------------------------
add_compile_options(
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wno-unused-parameter
)

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_options(-g -O0 -fsanitize=address,undefined)
    add_link_options(-fsanitize=address,undefined)
elseif(CMAKE_BUILD_TYPE STREQUAL "Release")
    add_compile_options(-O2 -DNDEBUG)
endif()

# ---------------------------------------------------------------------------
# Sources
# ---------------------------------------------------------------------------
set(SOURCES
    src/rolling_hash.cpp
    src/segment_tree_2d.cpp
    src/phase1_detector.cpp
    src/phase2_detector.cpp
    src/main.cpp
)

set(HEADERS
    include/rolling_hash.hpp
    include/segment_tree_2d.hpp
    include/submission.hpp
    include/phase1_detector.hpp
    include/phase2_detector.hpp
)

# ---------------------------------------------------------------------------
# Executable
# ---------------------------------------------------------------------------
add_executable(plagiarism_checker ${SOURCES} ${HEADERS})

target_include_directories(plagiarism_checker
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# ---------------------------------------------------------------------------
# Threading
# ---------------------------------------------------------------------------
find_package(Threads REQUIRED)
target_link_libraries(plagiarism_checker
    PRIVATE
        Threads::Threads
)

# ---------------------------------------------------------------------------
# Filesystem  (GCC < 9 needs explicit linkage; CMake 3.14 handles it cleanly)
# ---------------------------------------------------------------------------
# With C++17 and a modern toolchain this is typically not needed, but some
# GCC 8 installations require linking libstdc++fs explicitly.
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND CMAKE_CXX_COMPILER_VERSION VERSION_LESS 9.0)
    target_link_libraries(plagiarism_checker PRIVATE stdc++fs)
endif()

# ---------------------------------------------------------------------------
# Install (optional)
# ---------------------------------------------------------------------------
install(TARGETS plagiarism_checker RUNTIME DESTINATION bin)

# ---------------------------------------------------------------------------
# Informational summary
# ---------------------------------------------------------------------------
message(STATUS "Build type       : ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ standard     : ${CMAKE_CXX_STANDARD}")
message(STATUS "Compiler         : ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "Install prefix   : ${CMAKE_INSTALL_PREFIX}")
