cmake_minimum_required(VERSION 3.28)

set(ROOT_DIR ..)
include(include/Util)

add_subdirectory_with_folder("tools" AssetBuilder)
add_subdirectory_with_folder("tools" BinToText)

if (USE_EDITOR OR CMAKE_CONFIGURATION_TYPES)
    add_subdirectory_with_folder("tools" Profiler)
endif()
