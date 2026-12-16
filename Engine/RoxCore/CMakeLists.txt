# ====== Define Source Subdirectories ======
set(SOURCE_SUBDIRS
    RoxSystem
    RoxApp
    RoxInput
    RoxLogger
    RoxMemory
    RoxMath # This will be deleted on the future and send to RoxMath
    RoxFormats
    RoxResources
)

foreach(subdir IN LISTS SOURCE_SUBDIRS)
    # Add the subdirectory
    add_subdirectory(${subdir})
endforeach()

# ====== Define the Main Library ======
# Choose STATIC or SHARED based on your needs

# ====== Link Libraries ======
target_link_libraries(${PROJECT_NAME}
    PRIVATE
    RoxSystem
    RoxApp
    RoxInput
    RoxLogger
    RoxMemory
    RoxMath # This will be deleted on the future and send to RoxMath
    RoxFormats
    RoxResources
    # External Libraries
)
