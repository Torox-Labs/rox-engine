# ====== Define Sources ======
if(APPLE)
file(GLOB_RECURSE APP_SRC CONFIGURE_DEPENDS "*.cpp" "*.mm" "*.h")
else()
file(GLOB_RECURSE APP_SRC CONFIGURE_DEPENDS "*.cpp" "*.h")
endif()

# ====== Add Library ======
add_library(RoxApp STATIC ${APP_SRC})

# ====== Include Directories ======
target_include_directories(RoxApp
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

# ====== Link Interface Libraries ======
target_compile_features(RoxApp PUBLIC cxx_std_17)
target_link_libraries(RoxApp PRIVATE GLAD rox_sanitizer_options rox_engine_warnings)

# ====== Linux (X11 + GLX) ======
# Only Xlib is needed at build time. OpenGL/GLX is loaded at runtime from
# libGL.so.1 with dlopen(), so no OpenGL development package is required.
if(UNIX AND NOT APPLE AND NOT ANDROID)
    find_package(X11 REQUIRED)
    target_include_directories(RoxApp PRIVATE ${X11_INCLUDE_DIR})
    target_link_libraries(RoxApp PUBLIC ${X11_LIBRARIES} ${CMAKE_DL_LIBS})
endif()

# ====== Set Output Directories ======
set_target_properties(RoxApp PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin/$<CONFIG>
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/$<CONFIG>
    ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib/$<CONFIG>
)

# ====== Organize Sources in IDE ======
source_group(TREE ${CMAKE_CURRENT_SOURCE_DIR} FILES ${APP_SRC})

# ====== Set Folder Properties for Visual Studio ======
# This nests 'system' under 'Graphics' in the solution
set_target_properties(RoxApp PROPERTIES FOLDER "Core")
