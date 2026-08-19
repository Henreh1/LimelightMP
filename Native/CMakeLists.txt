cmake_minimum_required(VERSION 3.18)

project(LimelightMPNativeWorkspace)

# I let a deliberate configure fetch anything missing, then seal routine
# payload builds away from the network so they cannot suddenly fall over.
option(LIMELIGHTMP_OFFLINE_DEPENDENCIES
    "Use only dependencies already present in the native build cache" OFF)

if(LIMELIGHTMP_OFFLINE_DEPENDENCIES)
    set(FETCHCONTENT_FULLY_DISCONNECTED ON CACHE BOOL
        "Use only dependencies that are already present" FORCE)
else()
    set(FETCHCONTENT_FULLY_DISCONNECTED OFF CACHE BOOL
        "Use only dependencies that are already present" FORCE)
    set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL
        "Do not update dependencies that are already present" FORCE)
endif()

# Pin the build to the exact UE4SS revision reported by the game's installed
# UE4SS.dll: c2ac246447a8bcd92541070cb474044e7a2bbbe6.
add_subdirectory(vendor/RE-UE4SS-c2ac2464)
add_subdirectory(LimelightMPNative)
