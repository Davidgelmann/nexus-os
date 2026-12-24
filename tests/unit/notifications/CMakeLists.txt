# Tests of nexus-notifications.
nexus_add_component_test(tst_notificationtext notifications)
nexus_add_component_test(tst_quiettimer notifications)
nexus_add_component_test(tst_osdservice notifications)

# This one is the notification service, so it gets a session bus of its own.
nexus_add_component_test(tst_notificationcenter notifications)
find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
set_target_properties(tst_notificationcenter PROPERTIES TEST_LAUNCHER "${DBUS_RUN_SESSION};--")

# For tests/integration/notifications.sh.
qt_add_executable(busclient busclient.cpp)
target_link_libraries(busclient PRIVATE Qt6::DBus nexus-warnings)
