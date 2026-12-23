nexus_add_application(NAME control-center MODULE ControlCenter
    QML_FILES
        qml/Main.qml
    IMPORTS Nexus.System
    LIBRARIES nexus-system
    PLUGINS nexus-systemplugin
)
