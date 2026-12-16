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