cmake_minimum_required(VERSION 3.28)

if (TARGET_ARCH STREQUAL "ARM64")
    set(ARCH_SUFFIX ARM64)
    set(COMPONENT com.lunarg.vulkan.arm64)
else()
    set(ARCH_SUFFIX X64)
    set(COMPONENT com.lunarg.vulkan.x64)
endif()

if (HOST_ARCH STREQUAL "ARM64")
    set(SDK_PLATFORM warm)
else()
    set(SDK_PLATFORM windows)
endif()

function(download url destination)
    file(DOWNLOAD "${url}" "${destination}" STATUS status INACTIVITY_TIMEOUT 60 TLS_VERIFY ON ${ARGN})
    list(GET status 0 code)
    if (NOT code EQUAL 0)
        file(REMOVE "${destination}")
        message(FATAL_ERROR "Failed to download ${url}: ${status}")
    endif()
endfunction()

file(TO_CMAKE_PATH "$ENV{VULKAN_SDK}" INSTALLED_SDK)
get_filename_component(VERSION "${INSTALLED_SDK}" NAME)
if (NOT VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+\\.[0-9]+$")
    download("https://vulkan.lunarg.com/sdk/latest/${SDK_PLATFORM}.txt" "${ROOT}.latest")
    file(READ "${ROOT}.latest" VERSION)
    string(STRIP "${VERSION}" VERSION)
    file(REMOVE "${ROOT}.latest")
endif()

set(REQUIRED_FILES
        "${ROOT}/Include/vulkan/vulkan.h"
        "${ROOT}/Lib-${ARCH_SUFFIX}/vulkan-1.lib"
        "${ROOT}/Lib-${ARCH_SUFFIX}/shaderc_shared.lib"
        "${ROOT}/Bin-${ARCH_SUFFIX}/shaderc_shared.dll")
set(VERSION_FILE "${ROOT}.version")

set(CACHED_VERSION "")
if (EXISTS "${VERSION_FILE}")
    file(READ "${VERSION_FILE}" CACHED_VERSION)
endif()

set(CACHE_VALID TRUE)
foreach(required IN LISTS REQUIRED_FILES)
    if (NOT EXISTS "${required}")
        set(CACHE_VALID FALSE)
    endif()
endforeach()

if (CACHE_VALID AND CACHED_VERSION STREQUAL VERSION)
    message("Using cached Vulkan ${VERSION} ${TARGET_ARCH} libraries in ${ROOT}")
    return()
endif()

file(REMOVE_RECURSE "${ROOT}")
file(REMOVE "${VERSION_FILE}")

set(INSTALLER "${ROOT}-installer.exe")
set(HASH_FILE "${ROOT}-installer.sha")

download("https://sdk.lunarg.com/sdk/sha/${VERSION}/${SDK_PLATFORM}/vulkan_sdk.exe.txt" "${HASH_FILE}")
file(READ "${HASH_FILE}" HASH)
file(REMOVE "${HASH_FILE}")
string(REGEX MATCH "^[0-9a-fA-F]+" HASH "${HASH}")

message("Downloading Vulkan SDK ${VERSION}...")
download("https://sdk.lunarg.com/sdk/download/${VERSION}/${SDK_PLATFORM}/vulkan_sdk.exe" "${INSTALLER}"
        EXPECTED_HASH SHA256=${HASH} SHOW_PROGRESS)

message("Extracting Vulkan ${TARGET_ARCH} libraries to ${ROOT}...")
execute_process(COMMAND "${INSTALLER}"
        --root "${ROOT}"
        --accept-licenses
        --default-answer
        --confirm-command
        install ${COMPONENT}
        copy_only=1
        RESULT_VARIABLE result)
file(REMOVE "${INSTALLER}")
if (NOT result EQUAL 0)
    message(FATAL_ERROR "Vulkan SDK installer failed: ${result}")
endif()

foreach(required IN LISTS REQUIRED_FILES)
    if (NOT EXISTS "${required}")
        message(FATAL_ERROR "Vulkan SDK installer did not produce ${required}")
    endif()
endforeach()

file(WRITE "${VERSION_FILE}" "${VERSION}")
