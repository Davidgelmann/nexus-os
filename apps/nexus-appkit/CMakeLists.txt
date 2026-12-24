# Nexus.AppKit: what every NEXUS application shares, on top of Nexus.UI and
# Nexus.ShellKit: the window, the main function and common rows and messages.
find_package(KF6 REQUIRED COMPONENTS DBusAddons)

qt_add_library(nexus-appkit STATIC)
qt_add_qml_module(nexus-appkit
    URI Nexus.AppKit
    VERSION 1.0
    DEPENDENCIES QtQuick
    IMPORTS Nexus.UI Nexus.ShellKit
    SOURCES
        src/application.cpp
        src/application.h
        src/launchrequest.cpp
        src/launchrequest.h
    QML_FILES
        qml/AppWindow.qml
        qml/EmptyState.qml
        qml/MessageBanner.qml
        qml/SettingRow.qml
        qml/SidebarWindow.qml
)
target_include_directories(nexus-appkit PUBLIC src)
target_compile_definitions(nexus-appkit PRIVATE NEXUS_VERSION="${NEXUS_VERSION_FULL}")
target_link_libraries(nexus-appkit
    PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick nexus-shellkit
    PRIVATE nexus-ui KF6::DBusAddons
)
nexus_warn_sources(src/application.cpp src/launchrequest.cpp)

# Adds one application: a program nexus-NAME with the QML module Nexus.MODULE,
# which must contain Main.qml. The module is a library, so tests load the same
# interface as the program. PLUGINS are static QML plugins of further NEXUS
# modules, for example nexus-systemplugin.
#
#   nexus_add_application(NAME files MODULE Files
#       SOURCES ... QML_FILES ... LIBRARIES ... IMPORTS ... PLUGINS ...)
function(nexus_add_application)
    cmake_parse_arguments(PARSE_ARGV 0 arg "" "NAME;MODULE" "SOURCES;QML_FILES;LIBRARIES;IMPORTS;PLUGINS")
    set(program "nexus-${arg_NAME}")

    qt_add_library(${program}-module STATIC)
    qt_add_qml_module(${program}-module
        URI "Nexus.${arg_MODULE}"
        VERSION 1.0
        DEPENDENCIES QtQuick
        IMPORTS Nexus.UI Nexus.ShellKit Nexus.AppKit ${arg_IMPORTS}
        SOURCES ${arg_SOURCES}
        QML_FILES ${arg_QML_FILES}
    )
    if(arg_SOURCES)
        nexus_warn_sources(${arg_SOURCES})
    endif()
    target_include_directories(${program}-module PUBLIC src)
    target_link_libraries(${program}-module
        PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick nexus-appkit ${arg_LIBRARIES}
        PRIVATE nexus-ui
    )
    set_property(TARGET ${program}-module PROPERTY NEXUS_APP_PLUGINS
        ${program}-moduleplugin nexus-appkitplugin nexus-shellkitplugin nexus-uiplugin ${arg_PLUGINS})

    qt_add_executable(${program} src/main.cpp)
    target_link_libraries(${program} PRIVATE ${program}-module nexus-warnings)
    nexus_link_qml_plugins(${program}
        ${program}-moduleplugin nexus-appkitplugin nexus-shellkitplugin nexus-uiplugin ${arg_PLUGINS})
    install(TARGETS ${program} RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
    install(FILES "io.github.davidgelmann.Nexus${arg_MODULE}.desktop"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
endfunction()
