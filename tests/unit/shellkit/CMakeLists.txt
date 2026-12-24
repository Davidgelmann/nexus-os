# Tests of the module that all shell components share.

find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)

# Like nexus_add_test, with a session bus of its own, so the test never meets
# the components or services of the desktop it runs on.
function(nexus_add_bus_test name)
    qt_add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE Qt6::Test nexus-warnings ${ARGN})
    add_test(NAME ${name} COMMAND "${DBUS_RUN_SESSION}" -- $<TARGET_FILE:${name}>)
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
        TIMEOUT 60)
endfunction()

nexus_add_test(tst_shellsettings nexus-shellkit)
nexus_add_test(tst_surfaceregion nexus-shellkit)
nexus_add_test(tst_icons nexus-shellkit)
nexus_add_bus_test(tst_components nexus-shellkit)
nexus_add_bus_test(tst_applauncher nexus-shellkit)
