# NEXUS_APPS limits the build to some applications, for example
# -DNEXUS_APPS="files;terminal". The default is all of them.
set(all_apps files terminal settings control-center welcome store update-center)
set(NEXUS_APPS "${all_apps}" CACHE STRING "Applications to build")

add_subdirectory(nexus-appkit)
if(NOT TARGET nexus-system)
    add_subdirectory(nexus-system-standin)
endif()
foreach(app IN LISTS NEXUS_APPS)
    if(NOT app IN_LIST all_apps)
        message(FATAL_ERROR "Unknown application in NEXUS_APPS: ${app}")
    endif()
    add_subdirectory(nexus-${app})
endforeach()
