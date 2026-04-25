cmake_minimum_required(VERSION 3.16)
project(FileIndexer VERSION 1.0 LANGUAGES CXX)

# ── Standard & Flags ────────────────────────────
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Optimization & warnings
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(
    -Wall -Wextra -Wpedantic
    -Wno-unused-parameter
)

# ── Include dirs ────────────────────────────────
include_directories(include)

# ── Core library ────────────────────────────────
add_library(indexer_lib STATIC
    src/indexer.cpp
)
target_include_directories(indexer_lib PUBLIC include)

# Link pthread (required for std::thread)
find_package(Threads REQUIRED)
target_link_libraries(indexer_lib PUBLIC Threads::Threads)

# On Linux, link stdc++fs for filesystem (GCC < 9)
if(UNIX AND NOT APPLE)
    target_link_libraries(indexer_lib PUBLIC stdc++fs)
endif()

# ── Main executable ─────────────────────────────
add_executable(file_indexer src/main.cpp)
target_link_libraries(file_indexer PRIVATE indexer_lib)

# ── Tests executable ────────────────────────────
add_executable(test_indexer tests/test_indexer.cpp)
target_link_libraries(test_indexer PRIVATE indexer_lib)

# Enable CTest
enable_testing()
add_test(NAME UnitTests COMMAND test_indexer)

# ── Install ─────────────────────────────────────
install(TARGETS file_indexer DESTINATION bin)
