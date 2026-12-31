# ====== Add Library ======
set(GLAD_SRC ${CMAKE_CURRENT_SOURCE_DIR}/glad/src/glad.c)

add_library(GLAD OBJECT 
    ${GLAD_SRC}
)

target_include_directories(GLAD PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/glad/include
)

target_compile_features(GLAD PRIVATE c_std_11)
target_link_libraries(GLAD PRIVATE rox_sanitizer_options)

# ====== Set Folder Properties for Visual Studio ======
set_target_properties(GLAD PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    FOLDER "_Dependencies"
)

# ====== Metal Shader Transpiler (glslang + SPIRV-Cross) ======
if(ROX_ENABLE_METAL)
    include(FetchContent)

    set(ENABLE_GLSLANG_BINARIES OFF CACHE BOOL "" FORCE)
    set(ENABLE_HLSL OFF CACHE BOOL "" FORCE)
    set(ENABLE_OPT OFF CACHE BOOL "" FORCE)
    set(ENABLE_CTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(ALLOW_EXTERNAL_SPIRV_TOOLS OFF CACHE BOOL "" FORCE)
    set(SKIP_GLSLANG_INSTALL ON CACHE BOOL "" FORCE)
    set(BUILD_EXTERNAL OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)

    set(SPIRV_CROSS_CLI OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_HLSL OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_CPP OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_REFLECT OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_UTIL OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_C_API OFF CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_GLSL ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_ENABLE_MSL ON CACHE BOOL "" FORCE)
    set(SPIRV_CROSS_SKIP_INSTALL ON CACHE BOOL "" FORCE)

    FetchContent_Declare(
        glslang
        GIT_REPOSITORY https://github.com/KhronosGroup/glslang.git
        GIT_TAG        15.1.0
        GIT_SHALLOW    TRUE
    )

    FetchContent_Declare(
        spirv_cross
        GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Cross.git
        GIT_TAG        vulkan-sdk-1.4.304.0
        GIT_SHALLOW    TRUE
    )

    FetchContent_MakeAvailable(glslang spirv_cross)

    set(_rox_transpiler_targets
        glslang
        glslang-default-resource-limits
        spirv-cross-msl
    )
    if(TARGET SPIRV)
        list(APPEND _rox_transpiler_targets SPIRV)
    endif()
    if(TARGET spirv-cross-glsl)
        list(APPEND _rox_transpiler_targets spirv-cross-glsl)
    endif()
    if(TARGET spirv-cross-core)
        list(APPEND _rox_transpiler_targets spirv-cross-core)
    endif()
    if(TARGET MachineIndependent)
        list(APPEND _rox_transpiler_targets MachineIndependent)
    endif()
    if(TARGET GenericCodeGen)
        list(APPEND _rox_transpiler_targets GenericCodeGen)
    endif()
    if(TARGET OSDependent)
        list(APPEND _rox_transpiler_targets OSDependent)
    endif()
    if(TARGET OGLCompiler)
        list(APPEND _rox_transpiler_targets OGLCompiler)
    endif()

    set(_rox_static_export_targets "")
    foreach(_tgt IN LISTS _rox_transpiler_targets)
        get_target_property(_tgt_type ${_tgt} TYPE)
        if(_tgt_type STREQUAL "STATIC_LIBRARY")
            set_target_properties(${_tgt} PROPERTIES
                ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib/$<CONFIG>"
                FOLDER "_Dependencies"
            )
            list(APPEND _rox_static_export_targets ${_tgt})
        endif()
    endforeach()

    # Keep glslang / SPIRV-Cross link order clean for static archive consumers
    set_property(GLOBAL PROPERTY ROX_TRANSPILER_STATIC_TARGETS "${_rox_static_export_targets}")

    add_library(RoxShaderTranspilerDeps INTERFACE)
    target_link_libraries(RoxShaderTranspilerDeps INTERFACE
        glslang
        glslang-default-resource-limits
        spirv-cross-msl
    )
    if(TARGET SPIRV)
        target_link_libraries(RoxShaderTranspilerDeps INTERFACE SPIRV)
    endif()

    target_include_directories(RoxShaderTranspilerDeps SYSTEM INTERFACE
        "${glslang_SOURCE_DIR}"
        "${spirv_cross_SOURCE_DIR}"
    )
endif()