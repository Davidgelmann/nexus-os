# Nexus.ShellKit: what every shell component shares. It connects the design
# module to KWin, KDE's application database and the user's settings.
qt_add_library(nexus-shellkit STATIC)
qt_add_qml_module(nexus-shellkit
    URI Nexus.ShellKit
    VERSION 1.0
    DEPENDENCIES QtQuick
    IMPORTS Nexus.UI
    SOURCES
        src/applauncher.cpp
        src/applauncher.h
        src/componentservice.cpp
        src/componentservice.h
        src/iconprovider.cpp
        src/iconprovider.h
        src/remotecomponent.cpp
        src/remotecomponent.h
        src/shellcomponent.cpp
        src/shellcomponent.h
        src/shellsettings.cpp
        src/shellsettings.h
        src/surfaceregion.cpp
        src/surfaceregion.h
    QML_FILES
        qml/NexusIcon.qml
        qml/NexusMark.qml
        qml/OverlayWindow.qml
        qml/ShellSurface.qml
        qml/ThemeSync.qml
)
target_include_directories(nexus-shellkit PUBLIC src)
target_compile_definitions(nexus-shellkit PRIVATE NEXUS_VERSION="${NEXUS_VERSION_FULL}")
target_link_libraries(nexus-shellkit
    PUBLIC Qt6::Core Qt6::Gui Qt6::DBus Qt6::Qml Qt6::Quick
    PRIVATE nexus-ui nexus-warnings KF6::KIOGui KF6::Service KF6::WindowSystem
)

# Adds one shell component: a program nexus-NAME with the QML module
# Nexus.MODULE, which must contain Main.qml. The module is a library, so tests
# load the same interface as the program.
#
#   nexus_add_shell_component(NAME dock MODULE Dock
#       SOURCES ... QML_FILES ... LIBRARIES ...)
function(nexus_add_shell_component)
    cmake_parse_arguments(PARSE_ARGV 0 arg "" "NAME;MODULE" "SOURCES;QML_FILES;LIBRARIES")
    set(program "nexus-${arg_NAME}")

    qt_add_library(${program}-module STATIC)
    qt_add_qml_module(${program}-module
        URI "Nexus.${arg_MODULE}"
        VERSION 1.0
        DEPENDENCIES QtQuick
        IMPORTS Nexus.UI Nexus.ShellKit
        SOURCES ${arg_SOURCES}
        QML_FILES ${arg_QML_FILES}
    )
    target_include_directories(${program}-module PUBLIC src)
    target_link_libraries(${program}-module
        PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick nexus-shellkit ${arg_LIBRARIES}
        PRIVATE nexus-ui
    )

    qt_add_executable(${program} src/main.cpp)
    target_link_libraries(${program} PRIVATE ${program}-module nexus-warnings)
    nexus_link_qml_plugins(${program} ${program}-moduleplugin nexus-shellkitplugin nexus-uiplugin)
    install(TARGETS ${program} RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")

    # KWin grants window management only to a program whose desktop file asks
    # for it, and finds that file by the absolute path in Exec.
    set(desktop_file "io.github.davidgelmann.Nexus${arg_MODULE}.desktop")
    configure_file("${desktop_file}.in" "${desktop_file}" @ONLY)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${desktop_file}"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
endfunction()
