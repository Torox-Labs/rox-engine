# ====== Define Sources ======
file(GLOB_RECURSE RESOURCES_SRC CONFIGURE_DEPENDS "*.cpp" "*.h")

# ====== Add Library ======
add_library(RoxResources STATIC ${RESOURCES_SRC})

# ====== Include Directories ======
target_include_directories(RoxResources
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_features(RoxResources PUBLIC cxx_std_17)
target_link_libraries(RoxResources PRIVATE rox_sanitizer_options rox_engine_warnings)

set_target_properties(RoxResources PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/$<CONFIG>
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/$<CONFIG>
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/$<CONFIG>
)

# ====== Set Folder Properties for Visual Studio ======
# This nests 'resources' under 'Graphics' in the solution
set_target_properties(RoxResources PROPERTIES FOLDER "Core")