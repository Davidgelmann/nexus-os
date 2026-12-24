cmake_minimum_required(VERSION 3.25)

# VERSION is the single source of truth. CMake only accepts numeric versions,
# so the pre-release suffix is kept separately.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NEXUS_VERSION_FULL LIMIT_COUNT 1)
if(NOT NEXUS_VERSION_FULL MATCHES "^([0-9]+\\.[0-9]+\\.[0-9]+)(-[0-9A-Za-z.]+)?$")
    message(FATAL_ERROR "VERSION must look like 1.2.3 or 1.2.3-dev, got '${NEXUS_VERSION_FULL}'")
endif()
set(NEXUS_VERSION "${CMAKE_MATCH_1}")

project(NexusOS VERSION "${NEXUS_VERSION}" LANGUAGES CXX)

option(NEXUS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)
include(CTest)

find_package(Qt6 6.10 REQUIRED COMPONENTS Core DBus Gui Qml Quick ShaderTools)
# KDE's modules supply the "KF6" package name used below.
find_package(ECM 6.22 REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH "${ECM_MODULE_PATH}")
find_package(KF6 REQUIRED COMPONENTS GlobalAccel KIO Service WindowSystem)
find_package(LayerShellQt REQUIRED)
find_package(LibTaskManager REQUIRED)
find_package(LibNotificationManager REQUIRED)
qt_standard_project_setup(REQUIRES 6.10)
set(QT_QML_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qml")

# Warning flags for NEXUS code only. Link this privately from each target.
add_library(nexus-warnings INTERFACE)
target_compile_options(nexus-warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
if(NEXUS_WARNINGS_AS_ERRORS)
    target_compile_options(nexus-warnings INTERFACE -Werror)
endif()

# The same flags for single files of a QML module, whose generated code does not
# compile without warnings.
function(nexus_warn_sources)
    get_target_property(flags nexus-warnings INTERFACE_COMPILE_OPTIONS)
    set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS "${flags}")
endfunction()

# Links the static NEXUS QML plugins into a program. Qt's import scan is turned
# off because it also looks for Qt's own plugins as static libraries, which do
# not exist in Ubuntu's shared Qt build; those load at run time instead.
function(nexus_link_qml_plugins target)
    target_link_libraries(${target} PRIVATE ${ARGN})
    set_target_properties(${target} PROPERTIES QT_QML_MODULE_NO_IMPORT_SCAN TRUE)
endfunction()

add_subdirectory(desktop)
add_subdirectory(apps)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
