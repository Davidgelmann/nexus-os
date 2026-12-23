# Plain C++ without QML types, so it can be unit tested on its own.
add_library(nexus-shell-core STATIC
    src/systemreaders.cpp
    src/systemreaders.h
)
target_include_directories(nexus-shell-core PUBLIC src)
target_link_libraries(nexus-shell-core PUBLIC Qt6::Core PRIVATE nexus-warnings)

# The QML module is a library so tests load the same interface as the program.
qt_add_library(nexus-shell-module STATIC)
qt_add_qml_module(nexus-shell-module
    URI Nexus.Shell
    VERSION 1.0
    DEPENDENCIES QtQuick
    IMPORTS Nexus.UI
    SOURCES
        src/appearancesettings.cpp
        src/appearancesettings.h
        src/systeminfo.cpp
        src/systeminfo.h
    QML_FILES
        qml/Main.qml
        qml/HomePage.qml
        qml/AppearancePage.qml
        qml/SystemPage.qml
        qml/InfoRow.qml
)
target_include_directories(nexus-shell-module PUBLIC src)
target_link_libraries(nexus-shell-module
    PUBLIC Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick nexus-shell-core
    PRIVATE nexus-ui
)

qt_add_executable(nexus-shell src/main.cpp)
target_compile_definitions(nexus-shell PRIVATE NEXUS_VERSION="${NEXUS_VERSION_FULL}")
target_link_libraries(nexus-shell PRIVATE nexus-shell-module nexus-warnings)
nexus_link_qml_plugins(nexus-shell nexus-shell-moduleplugin nexus-uiplugin)

install(TARGETS nexus-shell RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(FILES io.github.davidgelmann.NexusShell.desktop
    DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
