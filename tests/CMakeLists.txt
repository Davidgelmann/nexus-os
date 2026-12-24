find_package(Qt6 6.10 REQUIRED COMPONENTS Test QuickTest)

# A Qt Test program without a display server. NAME.cpp is its only source.
function(nexus_add_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE Qt6::Test nexus-warnings ${ARGN})
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
        TIMEOUT 60)
endfunction()

# The same for a program that also loads a shell component's QML module.
function(nexus_add_component_test name component)
    nexus_add_test(${name} nexus-${component}-module)
    nexus_link_qml_plugins(${name} nexus-${component}-moduleplugin nexus-shellkitplugin nexus-uiplugin)
endfunction()

add_subdirectory(integration)
add_subdirectory(unit/desktop)
add_subdirectory(unit/qml)
add_subdirectory(unit/shellkit)
add_subdirectory(unit/panel)
add_subdirectory(unit/dock)
add_subdirectory(unit/launcher)
add_subdirectory(unit/notifications)
add_subdirectory(unit/background)
add_subdirectory(unit/apps)
add_subdirectory(unit/system)
