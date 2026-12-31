rox_add_unit_test(rox_track_c_opengl_tests
    test_c1_opengl_objects.cpp
)

rox_add_unit_test(rox_track_c_wrappers_tests
    test_c2_wrappers_scene.cpp
)

if(ROX_ENABLE_METAL)
    rox_add_unit_test(rox_track_c_metal_tests
        test_c3_metal_transpiler.cpp
    )
endif()
