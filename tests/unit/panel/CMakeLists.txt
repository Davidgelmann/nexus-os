# Tests of nexus-panel.
nexus_add_component_test(tst_panellogic panel)
nexus_link_qml_plugins(tst_panellogic nexus-systemplugin)

# Stands in for the NEXUS services, Plasma's logout service and an application
# with a tray item. The bus tests below and tests/integration/panel.sh use it.
qt_add_library(panel-fakebus STATIC fakebus.cpp fakebus.h)
target_link_libraries(panel-fakebus PUBLIC Qt6::Core Qt6::DBus PRIVATE nexus-warnings)
qt_add_executable(panel-fakes panelfakes.cpp)
target_link_libraries(panel-fakes PRIVATE panel-fakebus nexus-warnings)

# These need a session bus of their own.
find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
qt_add_executable(tst_panelbus tst_panelbus.cpp)
target_link_libraries(tst_panelbus PRIVATE Qt6::Test nexus-warnings nexus-panel-module panel-fakebus)
nexus_link_qml_plugins(tst_panelbus nexus-panel-moduleplugin nexus-systemplugin nexus-shellkitplugin nexus-uiplugin)
add_test(NAME tst_panelbus COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:tst_panelbus>)
# The data folder has a service file for the bus.
set_tests_properties(tst_panelbus PROPERTIES
    ENVIRONMENT "XDG_DATA_HOME=${CMAKE_CURRENT_SOURCE_DIR}/data;QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software"
    TIMEOUT 60)
