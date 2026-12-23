nexus_add_application(NAME update-center MODULE UpdateCenter
    QML_FILES
        qml/Main.qml
    IMPORTS Nexus.System
    LIBRARIES nexus-system
    PLUGINS nexus-systemplugin
)
