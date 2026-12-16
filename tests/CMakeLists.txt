find_package(Threads REQUIRED)

function(rox_add_unit_test target_name)
    add_executable(${target_name} ${ARGN})
    target_compile_features(${target_name} PRIVATE cxx_std_17)
    target_link_libraries(${target_name} PRIVATE
        RoxScene
        RoxApp
        RoxRender
        RoxFormats
        RoxSystem
        RoxResources
        RoxMemory
        RoxMath
        RoxLogger
        RoxInput
        Threads::Threads
        rox_sanitizer_options
        rox_engine_warnings
    )
    if(WIN32)
        target_link_libraries(${target_name} PRIVATE opengl32)
    endif()
    target_include_directories(${target_name} PRIVATE
        "${CMAKE_CURRENT_FUNCTION_LIST_DIR}"
    )
    set_target_properties(${target_name} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>"
    )
    add_test(NAME ${target_name} COMMAND ${target_name})
endfunction()

foreach(_track_dir IN ITEMS smoke track_a track_b track_c e2e)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_track_dir}/CMakeLists.txt")
        add_subdirectory("${_track_dir}")
    endif()
endforeach()
