nexus_add_application(NAME welcome MODULE Welcome
    SOURCES
        src/appearancefile.cpp src/appearancefile.h
        src/firstrun.cpp src/firstrun.h
        src/livesession.cpp src/livesession.h
        src/setup.cpp src/setup.h
    QML_FILES
        qml/AppTile.qml
        qml/ApplicationsPage.qml
        qml/ConnectPage.qml
        qml/DesktopPreview.qml
        qml/DonePage.qml
        qml/GreetingPage.qml
        qml/LookPage.qml
        qml/Main.qml
        qml/ModeCard.qml
        qml/ShortcutRow.qml
        qml/StatusRow.qml
        qml/StepIndicator.qml
        qml/StepPage.qml
        qml/TipsPage.qml
        qml/Wordmark.qml
    IMPORTS Nexus.System
    LIBRARIES nexus-system KF6::Service
    PLUGINS nexus-systemplugin
)

# Desktops read autostart entries from /etc/xdg. Packages therefore configure
# with -DCMAKE_INSTALL_SYSCONFDIR=/etc, as Debian's tools do.
configure_file(io.github.davidgelmann.NexusWelcome.autostart.desktop.in
    "${CMAKE_CURRENT_BINARY_DIR}/autostart/io.github.davidgelmann.NexusWelcome.desktop" @ONLY)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/autostart/io.github.davidgelmann.NexusWelcome.desktop"
    DESTINATION "${CMAKE_INSTALL_SYSCONFDIR}/xdg/autostart")
