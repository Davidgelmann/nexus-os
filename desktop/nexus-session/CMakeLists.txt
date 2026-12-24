# The login session "NEXUS": KWin and the Plasma services with the NEXUS
# components in place of plasmashell. See README.md.
find_package(KF6 REQUIRED COMPONENTS Config)

set(NEXUS_SYSTEMD_USER_UNIT_DIR "lib/systemd/user" CACHE STRING
    "Folder for systemd user units, relative to the install prefix or absolute")
set(NEXUS_STARTPLASMA "/usr/bin/startplasma-wayland" CACHE FILEPATH
    "Plasma's start program")
set(NEXUS_PLASMA_DBUS_RUNNER
    "/usr/lib/${CMAKE_LIBRARY_ARCHITECTURE}/libexec/plasma-dbus-run-session-if-needed" CACHE FILEPATH
    "Plasma's helper that starts a session bus if there is none")

set(session_data_dir "${CMAKE_INSTALL_DATADIR}/nexus-os")
set(NEXUS_SESSION_CONFIG_FULL_DIR "${CMAKE_INSTALL_FULL_DATADIR}/nexus-os/config")

# Colours and shortcuts, which NEXUS and Plasma keep in the same user files.
qt_add_library(nexus-session-core STATIC
    src/shortcutparking.cpp
    src/shortcutparking.h
    src/themesync.cpp
    src/themesync.h
)
target_include_directories(nexus-session-core PUBLIC src)
target_link_libraries(nexus-session-core PUBLIC Qt6::Core PRIVATE Qt6::Gui KF6::ConfigCore nexus-warnings)

qt_add_executable(nexus-session-sync src/main.cpp)
target_compile_definitions(nexus-session-sync PRIVATE NEXUS_VERSION="${NEXUS_VERSION_FULL}")
target_link_libraries(nexus-session-sync PRIVATE nexus-session-core nexus-shellkit nexus-warnings)
install(TARGETS nexus-session-sync RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

configure_file(nexus-session.in nexus-session @ONLY)
install(PROGRAMS "${CMAKE_CURRENT_BINARY_DIR}/nexus-session" DESTINATION "${CMAKE_INSTALL_BINDIR}")
configure_file(nexus.desktop.in nexus.desktop @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/nexus.desktop"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/wayland-sessions")

# One unit for each component, so one crash does not touch the others.
function(nexus_add_component_unit name bus_name description)
    set(NEXUS_UNIT_NAME "${name}")
    set(NEXUS_UNIT_BUS_NAME "${bus_name}")
    set(NEXUS_UNIT_DESCRIPTION "${description}")
    configure_file(systemd/nexus-component.service.in "nexus-${name}.service" @ONLY)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/nexus-${name}.service"
        DESTINATION "${NEXUS_SYSTEMD_USER_UNIT_DIR}")
endfunction()
nexus_add_component_unit(background Background "NEXUS desktop background")
nexus_add_component_unit(panel Panel "NEXUS panel")
nexus_add_component_unit(dock Dock "NEXUS dock")
nexus_add_component_unit(launcher Launcher "NEXUS launcher")
nexus_add_component_unit(notifications Notifications "NEXUS notifications")

# These start only plasma-apply-colorscheme, so they can be locked down.
set(NEXUS_UNIT_HARDENING "NoNewPrivileges=yes
LockPersonality=yes
MemoryDenyWriteExecute=yes
RestrictRealtime=yes
RestrictSUIDSGID=yes
RestrictNamespaces=yes
RestrictAddressFamilies=AF_UNIX
SystemCallArchitectures=native")
configure_file(systemd/nexus-session-state.service.in nexus-session-state.service @ONLY)
configure_file(systemd/nexus-session-recover.service.in nexus-session-recover.service @ONLY)
configure_file(systemd/nexus-theme-sync.service.in nexus-theme-sync.service @ONLY)
install(FILES
    systemd/nexus-shell.target
    "${CMAKE_CURRENT_BINARY_DIR}/nexus-session-state.service"
    "${CMAKE_CURRENT_BINARY_DIR}/nexus-session-recover.service"
    "${CMAKE_CURRENT_BINARY_DIR}/nexus-theme-sync.service"
    DESTINATION "${NEXUS_SYSTEMD_USER_UNIT_DIR}")
install(FILES systemd/plasmashell-dropin.conf RENAME nexus.conf
    DESTINATION "${NEXUS_SYSTEMD_USER_UNIT_DIR}/plasma-plasmashell.service.d")
install(FILES systemd/workspace-dropin.conf RENAME nexus.conf
    DESTINATION "${NEXUS_SYSTEMD_USER_UNIT_DIR}/plasma-workspace.target.d")

install(DIRECTORY config/ DESTINATION "${session_data_dir}/config")
install(FILES color-schemes/NexusLight.colors color-schemes/NexusDark.colors
    DESTINATION "${CMAKE_INSTALL_DATADIR}/color-schemes")
