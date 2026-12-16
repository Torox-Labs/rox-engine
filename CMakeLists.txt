cmake_minimum_required(VERSION 3.21)
project(rox_engine VERSION 0.1 LANGUAGES C CXX)

# ====== Set C++ Standard ======
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ====== Detect Platforms ======
if(WIN32)
    # Windows-specific settings
    message(STATUS "Configuring for Windows")
elseif(APPLE)
    # macOS-specific settings
    message(STATUS "Configuring for macOS")
    # Set default configuration to Release for generated schemes
    set(CMAKE_XCODE_ATTRIBUTE_ONLY_ACTIVE_ARCH "NO")
    set(CMAKE_XCODE_SCHEME_BUILD_CONFIGURATION "Release")
    set(CMAKE_CONFIGURATION_TYPES "Release;Debug" CACHE STRING "Available configurations" FORCE)
elseif(UNIX)
    # Linux-specific settings
    message(STATUS "Configuring for Linux")
elseif(ANDROID)
    # Android-specific configuration here
    message(STATUS "Configuring for Android")
    add_definitions(-DANDROID_BUILD)
    target_link_libraries(${CMAKE_PROJECT_NAME} android_specific_library)
    set(ANDROID 1)
endif()

# ====== Include Directories ======
include_directories("${CMAKE_CURRENT_SOURCE_DIR}/Engine")
include_directories("${CMAKE_CURRENT_SOURCE_DIR}/Engine/RoxCore")
include_directories("${CMAKE_CURRENT_SOURCE_DIR}/Engine/RoxGraphics")

# Set default build type if not specified (single-config generators only)
get_property(_rox_is_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT _rox_is_multi_config AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug" CACHE STRING "Choose the type of build (Debug, Release, RelWithDebInfo, MinSizeRel)." FORCE)
    set_property(CACHE CMAKE_BUILD_TYPE PROPERTY STRINGS "Debug" "Release" "RelWithDebInfo" "MinSizeRel")
endif()

# ====== Sanitizers ======
option(ROX_ENABLE_ASAN_UBSAN "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(ROX_ENABLE_TSAN "Enable ThreadSanitizer" OFF)

if(ROX_ENABLE_ASAN_UBSAN AND ROX_ENABLE_TSAN)
    message(FATAL_ERROR "ROX_ENABLE_ASAN_UBSAN and ROX_ENABLE_TSAN are mutually exclusive.")
endif()

add_library(rox_sanitizer_options INTERFACE)
if(ROX_ENABLE_ASAN_UBSAN)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(rox_sanitizer_options INTERFACE
            -fsanitize=address,undefined
            -fno-omit-frame-pointer
            -fno-sanitize-recover=undefined
        )
        target_link_options(rox_sanitizer_options INTERFACE
            -fsanitize=address,undefined
        )
    elseif(MSVC)
        message(STATUS "MSVC: Enabling AddressSanitizer only (UBSan is not supported on MSVC).")
        target_compile_options(rox_sanitizer_options INTERFACE /fsanitize=address)
    else()
        message(WARNING "ROX_ENABLE_ASAN_UBSAN is not configured for compiler '${CMAKE_CXX_COMPILER_ID}'.")
    endif()
elseif(ROX_ENABLE_TSAN)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(rox_sanitizer_options INTERFACE
            -fsanitize=thread
            -fno-omit-frame-pointer
        )
        target_link_options(rox_sanitizer_options INTERFACE
            -fsanitize=thread
        )
    elseif(MSVC)
        message(FATAL_ERROR "ROX_ENABLE_TSAN is not supported on MSVC.")
    else()
        message(WARNING "ROX_ENABLE_TSAN is not configured for compiler '${CMAKE_CXX_COMPILER_ID}'.")
    endif()
endif()

# ====== Engine Warnings & Release Hardening ======
add_library(rox_engine_warnings INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(rox_engine_warnings INTERFACE
        -Wall
        -Wextra
        -Wundef
        -Wformat=2
        $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:-fstack-protector-strong>
    )
    if(UNIX AND NOT APPLE AND NOT ANDROID AND NOT EMSCRIPTEN)
        target_compile_options(rox_engine_warnings INTERFACE
            "$<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:SHELL:-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2>"
        )
        target_link_options(rox_engine_warnings INTERFACE
            $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:-Wl,-z,relro,-z,now>
            $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:-Wl,-z,noexecstack>
        )
    endif()
elseif(MSVC)
    target_compile_options(rox_engine_warnings INTERFACE
        /W4
        $<$<COMPILE_LANGUAGE:CXX>:/permissive->
        $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:/GS>
        $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:/guard:cf>
    )
    target_link_options(rox_engine_warnings INTERFACE
        $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:/DYNAMICBASE>
        $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:/NXCOMPAT>
        $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:/GUARD:CF>
    )
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        target_link_options(rox_engine_warnings INTERFACE
            $<$<CONFIG:Release,RelWithDebInfo,MinSizeRel>:/HIGHENTROPYVA>
        )
    endif()
endif()

# ====== Add Subdirectories ======
add_subdirectory(Dependencies)

# ====== Add Subdirectories ======
add_subdirectory(Engine)
add_subdirectory(Engine/RoxCore)
add_subdirectory(Engine/RoxGraphics)

# ====== Platform-Specific Configurations ======
if(EMSCRIPTEN)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -msse2")
    set_target_properties(${PROJECT_NAME} PROPERTIES LINK_FLAGS "--bind")
    set_target_properties(${PROJECT_NAME} PROPERTIES SUFFIX ".wasm")
endif()

# ====== Handle Android Specifics ======
if(ANDROID)
    set(ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android")
    set_property(TARGET ${PROJECT_NAME} PROPERTY QT_ANDROID_PACKAGE_SOURCE_DIR ${ANDROID_PACKAGE_SOURCE_DIR})
    add_custom_target(cmake_android_package
        SOURCES
        ${ANDROID_PACKAGE_SOURCE_DIR}/AndroidManifest.xml
        ${ANDROID_PACKAGE_SOURCE_DIR}/build.gradle
        ${ANDROID_PACKAGE_SOURCE_DIR}/grable.properties
        ${ANDROID_PACKAGE_SOURCE_DIR}/res/values/libs.xml
    )

    # Include OpenSSL or other dependencies as needed
    include(FetchContent)
    FetchContent_Declare(
        android_openssl
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        URL https://github.com/KDAB/android_openssl/archive/refs/heads/master.zip
    )
    FetchContent_MakeAvailable(android_openssl)
    include(${android_openssl_SOURCE_DIR}/android_openssl.cmake)
endif()

# ====== Handle macOS Specifics ======
if(APPLE)
    set_target_properties(${PROJECT_NAME} PROPERTIES MACOSX_BUNDLE TRUE)
endif()

# 
include_directories(${CMAKE_CURRENT_SOURCE_DIR})

# ====== Set Output Directories ======
set_target_properties(${PROJECT_NAME} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/$<CONFIG>
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/$<CONFIG>
        ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/$<CONFIG>
)

# ====== Organize Folders in IDE ======
set_property(GLOBAL PROPERTY USE_FOLDERS ON)

# ====== Unit Tests ======
option(ROX_BUILD_TESTS "Build Rox-Engine unit tests" ON)
if(ROX_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()