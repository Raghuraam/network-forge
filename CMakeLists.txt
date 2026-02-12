# CMake minimum version - 3.16 supports modern C++ well
cmake_minimum_required(VERSION 3.16)

# Project name and language
project(echo_server 
    VERSION 1.0.0
    DESCRIPTION "RFC 862 Echo Server - Coding Challenges"
    LANGUAGES CXX
)

# Set C++ standard to C++17
# C++17 gives us std::optional, structured bindings, and better threading
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)  # Use -std=c++17 not -std=gnu++17

# Compiler warnings - help catch bugs early
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang|AppleClang")
    add_compile_options(
        -Wall           # Enable most warnings
        -Wextra         # Extra warnings
        -Wpedantic      # Strict ISO C++ compliance
        -Wshadow        # Warn if variable shadows another
        -Wconversion    # Warn on implicit conversions that may lose data
    )
endif()

# Find required threading library (pthread on Unix)
find_package(Threads REQUIRED)

# Create the executable
add_executable(ccecho
    src/main.cpp
    src/tcp_server.cpp
    src/udp_server.cpp
)

# Include directories for header files
target_include_directories(ccecho PRIVATE ${CMAKE_SOURCE_DIR}/include)

# Link against threading library
target_link_libraries(ccecho PRIVATE Threads::Threads)

# Installation rules (optional but useful)
install(TARGETS ccecho RUNTIME DESTINATION bin)

# Print configuration summary
message(STATUS "")
message(STATUS "=== Echo Server Build Configuration ===")
message(STATUS "  C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "  Build Type: ${CMAKE_BUILD_TYPE}")
message(STATUS "  Compiler: ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "========================================")
message(STATUS "")