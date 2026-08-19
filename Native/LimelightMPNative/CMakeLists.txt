cmake_minimum_required(VERSION 3.18)

set(TARGET LimelightMPNative)
project(${TARGET})

add_library(${TARGET} SHARED xinput_harness.cpp)
target_include_directories(${TARGET} PRIVATE . ../../Relay)
target_link_libraries(${TARGET} PUBLIC UE4SS)

# UE4SS requires the installed C++ mod entry point to be named main.dll.
set_target_properties(${TARGET} PROPERTIES
    OUTPUT_NAME main
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Output/${CMAKE_BUILD_TYPE}/LimelightMPNative/bin"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Output/${CMAKE_BUILD_TYPE}/LimelightMPNative/bin"
    ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/Output/${CMAKE_BUILD_TYPE}/LimelightMPNative/lib"
)
