# ====== Define Sources ======
if(APPLE)
file(GLOB_RECURSE INPUT_SRC CONFIGURE_DEPENDS "*.cpp" "*.mm" "*.h")
else()
file(GLOB_RECURSE INPUT_SRC CONFIGURE_DEPENDS "*.cpp" "*.h")
endif()

# ====== Add Library ======
add_library(RoxInput STATIC ${INPUT_SRC})

# ====== Include Directories ======
target_include_directories(RoxInput
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_features(RoxInput PUBLIC cxx_std_17)
target_link_libraries(RoxInput PRIVATE rox_sanitizer_options rox_engine_warnings)

set_target_properties(RoxInput PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/$<CONFIG>
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/$<CONFIG>
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/$<CONFIG>
)

# ====== Set Folder Properties for Visual Studio ======
# This nests 'system' under 'Graphics' in the solution
set_target_properties(RoxInput PROPERTIES FOLDER "Core")
