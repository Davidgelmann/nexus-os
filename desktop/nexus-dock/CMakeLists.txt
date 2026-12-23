nexus_add_shell_component(NAME dock MODULE Dock
    SOURCES
        src/dockmenu.cpp
        src/dockmenu.h
        src/dockmodel.cpp
        src/dockmodel.h
        src/dockshortcuts.cpp
        src/dockshortcuts.h
        src/pinnedapps.cpp
        src/pinnedapps.h
        src/taskicon.cpp
        src/taskicon.h
    QML_FILES
        qml/DockBar.qml
        qml/DockEntry.qml
        qml/DockMenu.qml
        qml/DockMenuItem.qml
        qml/DockTooltip.qml
        qml/DockWindow.qml
        qml/LauncherMark.qml
        qml/Main.qml
        qml/RunningIndicator.qml
    LIBRARIES KF6::GlobalAccel KF6::Service KF6::WindowSystem PW::LibTaskManager
)
