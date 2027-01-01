cmake_minimum_required(VERSION 3.16)

# Derive version string automatically from Git tag (or -DEUIMAGE_VERSION=...)
if(NOT DEFINED EUIMAGE_VERSION OR EUIMAGE_VERSION STREQUAL "")
    find_package(Git QUIET)
    if(GIT_FOUND)
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" describe --tags --always --dirty
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
            OUTPUT_VARIABLE EUIMAGE_GIT_VERSION
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
        )
    endif()
    if(EUIMAGE_GIT_VERSION)
        string(REGEX REPLACE "^v" "" EUIMAGE_VERSION "${EUIMAGE_GIT_VERSION}")
    else()
        set(EUIMAGE_VERSION "0.1.1-dev")
    endif()
endif()

if(EUIMAGE_VERSION MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)")
    set(EUIMAGE_SEMVER "${CMAKE_MATCH_1}")
else()
    set(EUIMAGE_SEMVER "0.1.1")
endif()

project(euimage
    VERSION "${EUIMAGE_SEMVER}"
    LANGUAGES C
)
message(STATUS "eu-image version: ${EUIMAGE_VERSION} (semver ${EUIMAGE_SEMVER})")

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

# Pinned upstream libwebp release (BSD-3-Clause)
# https://github.com/webmproject/libwebp/releases/tag/v1.6.0
set(EUIMAGE_WEBP_VERSION "1.6.0")
set(EUIMAGE_WEBP_URL "https://github.com/webmproject/libwebp/archive/refs/tags/v1.6.0.tar.gz")
set(EUIMAGE_WEBP_SHA256 "93a852c2b3efafee3723efd4636de855b46f9fe1efddd607e1f42f60fc8f2136")
set(EUIMAGE_WEBP_DIR "" CACHE PATH "Optional local path to an unpacked libwebp source directory for offline builds")

option(EUIMAGE_BUILD_TESTS "Build C smoke tests" ON)
option(EUIMAGE_ENABLE_ASAN "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(EUIMAGE_ENABLE_TSAN "Enable ThreadSanitizer" OFF)

if(EUIMAGE_ENABLE_ASAN AND EUIMAGE_ENABLE_TSAN)
    message(FATAL_ERROR "EUIMAGE_ENABLE_ASAN and EUIMAGE_ENABLE_TSAN cannot be enabled simultaneously.")
endif()

set(EUIMAGE_SAN_FLAGS "")
if(EUIMAGE_ENABLE_ASAN)
    list(APPEND EUIMAGE_SAN_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer -g -O1)
elseif(EUIMAGE_ENABLE_TSAN)
    list(APPEND EUIMAGE_SAN_FLAGS -fsanitize=thread -fno-omit-frame-pointer -g -O1)
endif()

# ============================================================================
# Static libwebp (no CLI binaries, hidden visibility, -fPIC)
# ============================================================================
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(WEBP_LINK_STATIC ON CACHE BOOL "" FORCE)
set(WEBP_ENABLE_SIMD ON CACHE BOOL "" FORCE)
set(WEBP_BUILD_ANIM_UTILS OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_CWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_DWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_GIF2WEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_IMG2WEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_VWEBP OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBPINFO OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_LIBWEBPMUX OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBPMUX OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_EXTRAS OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_WEBP_JS OFF CACHE BOOL "" FORCE)
set(WEBP_BUILD_FUZZTEST OFF CACHE BOOL "" FORCE)
if(WIN32)
    # Avoid FindThreads picking libwinpthread on MinGW posix toolchains (RISK-070)
    set(WEBP_USE_THREAD OFF CACHE BOOL "" FORCE)
else()
    set(WEBP_USE_THREAD ON CACHE BOOL "" FORCE)
endif()

if(EUIMAGE_WEBP_DIR)
    if(NOT EXISTS "${EUIMAGE_WEBP_DIR}/CMakeLists.txt")
        message(FATAL_ERROR "EUIMAGE_WEBP_DIR must contain CMakeLists.txt: ${EUIMAGE_WEBP_DIR}")
    endif()
    add_subdirectory("${EUIMAGE_WEBP_DIR}" "${CMAKE_BINARY_DIR}/libwebp-build" EXCLUDE_FROM_ALL)
    set(EUIMAGE_WEBP_INCLUDE_DIR "${EUIMAGE_WEBP_DIR}/src")
else()
    include(FetchContent)
    FetchContent_Declare(
        libwebp
        URL "${EUIMAGE_WEBP_URL}"
        URL_HASH "SHA256=${EUIMAGE_WEBP_SHA256}"
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    FetchContent_MakeAvailable(libwebp)
    set(EUIMAGE_WEBP_INCLUDE_DIR "${libwebp_SOURCE_DIR}/src")
endif()

foreach(_webp_tgt IN ITEMS webp sharpyuv webpdecode webpdspdecode webputilsdecode webpencode webpdsp webputils webpdemux)
    if(TARGET ${_webp_tgt})
        set_target_properties(${_webp_tgt} PROPERTIES
            POSITION_INDEPENDENT_CODE ON
            C_VISIBILITY_PRESET hidden
            VISIBILITY_INLINES_HIDDEN ON
        )
        if(EUIMAGE_SAN_FLAGS)
            target_compile_options(${_webp_tgt} PRIVATE ${EUIMAGE_SAN_FLAGS})
        endif()
    endif()
endforeach()

# ============================================================================
# Internal static stb translation unit (all symbols hidden, zero warnings)
# ============================================================================
add_library(euimage_stb STATIC
    euimage_stb.c
)
target_include_directories(euimage_stb
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb"
)
set_target_properties(euimage_stb PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON
    C_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
)
if(NOT MSVC)
    target_compile_options(euimage_stb PRIVATE -w)
endif()
if(MINGW)
    target_compile_definitions(euimage_stb PRIVATE _WIN32_WINNT=0x0600)
endif()
if(EUIMAGE_SAN_FLAGS)
    target_compile_options(euimage_stb PRIVATE ${EUIMAGE_SAN_FLAGS})
    if(EUIMAGE_ENABLE_ASAN AND NOT MSVC)
        # Avoid GCC 14 -fsanitize=object-size false positive on ternary array decay in stb_image_resize2.h:7679
        target_compile_options(euimage_stb PRIVATE -fno-sanitize=object-size)
    endif()
endif()

# ============================================================================
# Self-contained shared library: libeuimage.so (Linux) / euimage.dll (Windows)
# ============================================================================
add_library(euimage SHARED
    euimage.c
    euimage_exif.c
)
target_include_directories(euimage
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb"
    PRIVATE "${EUIMAGE_WEBP_INCLUDE_DIR}"
)
target_compile_definitions(euimage PRIVATE
    EUIMAGE_EXPORTS
    EUIMAGE_VERSION_STR="${EUIMAGE_VERSION}"
)
target_link_libraries(euimage PRIVATE
    euimage_stb
    webp
)

set_target_properties(euimage PROPERTIES
    OUTPUT_NAME "euimage"
    PREFIX "${CMAKE_SHARED_LIBRARY_PREFIX}"
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON
    C_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    VERSION "${PROJECT_VERSION}"
    SOVERSION "${PROJECT_VERSION_MAJOR}"
)

if(MSVC)
    target_compile_options(euimage PRIVATE /W4)
else()
    target_compile_options(euimage PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(WIN32)
    # Canonical bundle name is euimage.dll (no lib prefix on MinGW)
    set_target_properties(euimage PROPERTIES PREFIX "")
    if(MINGW)
        target_compile_definitions(euimage PRIVATE _WIN32_WINNT=0x0600)
        target_link_options(euimage PRIVATE -static-libgcc -Wl,--kill-at -Wl,--exclude-libs,ALL)
    endif()
else()
    target_compile_options(euimage PRIVATE -pthread)
    target_link_options(euimage PRIVATE
        -pthread
        "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/euimage.map"
        -Wl,--exclude-libs,ALL
    )
    target_link_libraries(euimage PRIVATE m)
endif()

if(EUIMAGE_SAN_FLAGS)
    target_compile_options(euimage PRIVATE ${EUIMAGE_SAN_FLAGS})
    target_link_options(euimage PRIVATE ${EUIMAGE_SAN_FLAGS})
endif()

# ============================================================================
# C smoke tests
# ============================================================================
if(EUIMAGE_BUILD_TESTS)
    enable_testing()
    add_executable(test_euimage test_euimage.c)
    target_include_directories(test_euimage PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(test_euimage PRIVATE euimage)
    if(NOT MSVC)
        target_compile_options(test_euimage PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(WIN32 AND MINGW)
        target_link_options(test_euimage PRIVATE -static-libgcc)
    elseif(NOT WIN32)
        target_compile_options(test_euimage PRIVATE -pthread)
        target_link_options(test_euimage PRIVATE -pthread)
        target_link_libraries(test_euimage PRIVATE m)
    endif()
    if(EUIMAGE_SAN_FLAGS)
        target_compile_options(test_euimage PRIVATE ${EUIMAGE_SAN_FLAGS})
        target_link_options(test_euimage PRIVATE ${EUIMAGE_SAN_FLAGS})
    endif()
    add_test(NAME test_euimage COMMAND test_euimage)
endif()
