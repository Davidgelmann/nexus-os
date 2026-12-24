nexus_add_shell_component(NAME background MODULE Background
    SOURCES
        src/applicationlookup.cpp
        src/applicationlookup.h
        src/picturechooser.cpp
        src/picturechooser.h
        src/picturelimit.cpp
        src/picturelimit.h
    QML_FILES
        qml/BackgroundWindow.qml
        qml/DesktopMenu.qml
        qml/DesktopPicture.qml
        qml/Main.qml
        qml/MenuEntry.qml
        qml/Wallpaper.qml
    LIBRARIES Qt6::DBus KF6::Service
)
