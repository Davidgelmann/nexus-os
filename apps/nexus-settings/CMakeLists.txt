nexus_add_application(NAME settings MODULE Settings
    QML_FILES
        qml/Main.qml
    IMPORTS Nexus.System
    LIBRARIES nexus-system
    PLUGINS nexus-systemplugin
)
