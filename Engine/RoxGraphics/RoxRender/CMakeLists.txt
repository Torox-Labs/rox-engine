# ====== Define Sources ======
file(GLOB_RECURSE RENDER_SRC CONFIGURE_DEPENDS "*.cpp" "*.h")

if(ROX_ENABLE_METAL)
    file(GLOB_RECURSE RENDER_METAL_SRC CONFIGURE_DEPENDS "*.mm")
    list(APPEND RENDER_SRC ${RENDER_METAL_SRC})
else()
    list(FILTER RENDER_SRC EXCLUDE REGEX "RoxShaderTranspiler\\.cpp$")
endif()

# ====== Add Library ======
add_library(RoxRender STATIC ${RENDER_SRC})

# ====== Include Directories ======
target_include_directories(RoxRender
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# ====== Link Interface Libraries ======
target_compile_features(RoxRender PUBLIC cxx_std_17)
target_link_libraries(RoxRender PRIVATE GLAD rox_sanitizer_options rox_engine_warnings)

# ====== Metal Backend (macOS) ======
if(ROX_ENABLE_METAL)
    target_compile_definitions(RoxRender PUBLIC ROX_ENABLE_METAL=1)
    set_source_files_properties(${RENDER_METAL_SRC} PROPERTIES
        COMPILE_OPTIONS "-fobjc-arc"
    )
    find_library(METAL_FRAMEWORK Metal REQUIRED)
    find_library(QUARTZCORE_FRAMEWORK QuartzCore REQUIRED)
    find_library(FOUNDATION_FRAMEWORK Foundation REQUIRED)
    target_link_libraries(RoxRender PUBLIC
        RoxShaderTranspilerDeps
        ${METAL_FRAMEWORK}
        ${QUARTZCORE_FRAMEWORK}
        ${FOUNDATION_FRAMEWORK}
    )
endif()

# ====== Set Output Directories ======
set_target_properties(RoxRender PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/$<CONFIG>
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/$<CONFIG>
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/$<CONFIG>
)

# ====== Set Folder Properties for Visual Studio ======
# This nests 'render' under 'Graphics' in the solution
set_target_properties(RoxRender PROPERTIES FOLDER "Graphics")

