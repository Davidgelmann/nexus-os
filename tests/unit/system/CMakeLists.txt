find_package(Qt6 6.10 REQUIRED COMPONENTS DBus)
find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)

# Stands in for the services. The private bus starts it on first use, exactly as
# the real bus starts the real services.
qt_add_executable(nexus-system-mock mockservice.cpp)
target_link_libraries(nexus-system-mock PRIVATE Qt6::DBus nexus-warnings)

set(bus_dir "${CMAKE_CURRENT_BINARY_DIR}/bus")
set(MOCK_SERVICE "${CMAKE_CURRENT_BINARY_DIR}/nexus-system-mock")
foreach(BUS_NAME IN ITEMS io.github.davidgelmann.Nexus1 io.github.davidgelmann.NexusRecovery1)
    configure_file(mock.service.in "${bus_dir}/services/${BUS_NAME}.service" @ONLY)
endforeach()
configure_file(bus.conf.in "${bus_dir}/bus.conf" @ONLY)

qt_add_executable(tst_nexussystem tst_nexussystem.cpp)
target_link_libraries(tst_nexussystem PRIVATE
    Qt6::Test Qt6::DBus Qt6::Quick nexus-system nexus-warnings)
nexus_link_qml_plugins(tst_nexussystem nexus-systemplugin)
add_dependencies(tst_nexussystem nexus-system-mock)
add_test(NAME tst_nexussystem
    COMMAND "${DBUS_RUN_SESSION}" "--config-file=${bus_dir}/bus.conf" -- $<TARGET_FILE:tst_nexussystem>)
set_tests_properties(tst_nexussystem PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    TIMEOUT 120)
