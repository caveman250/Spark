target_link_libraries(Spark ws2_32 comdlg32 Dbghelp)

find_package(Vulkan REQUIRED)

# The static shaderc library is only built against the release runtime, so use the dll in every configuration.
get_filename_component(VULKAN_LIB_DIR "${Vulkan_LIBRARY}" DIRECTORY)
find_library(SHADERC_LIBRARY NAMES shaderc_shared HINTS "${VULKAN_LIB_DIR}" REQUIRED NO_DEFAULT_PATH)
get_filename_component(VULKAN_LIB_NAME "${VULKAN_LIB_DIR}" NAME)
string(REGEX REPLACE "^[Ll]ib" "Bin" VULKAN_BIN_NAME "${VULKAN_LIB_NAME}")
find_file(SHADERC_DLL NAMES shaderc_shared.dll HINTS "${VULKAN_LIB_DIR}/../${VULKAN_BIN_NAME}" REQUIRED NO_DEFAULT_PATH)
add_library(shaderc_shared SHARED IMPORTED GLOBAL)
set_target_properties(shaderc_shared PROPERTIES
        IMPORTED_IMPLIB "${SHADERC_LIBRARY}"
        IMPORTED_LOCATION "${SHADERC_DLL}")
target_link_libraries(Spark Vulkan::Vulkan shaderc_shared)
