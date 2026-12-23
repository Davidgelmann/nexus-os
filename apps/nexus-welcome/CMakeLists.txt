nexus_add_application(NAME welcome MODULE Welcome
    QML_FILES
        qml/Main.qml
    IMPORTS Nexus.System
    LIBRARIES nexus-system
    PLUGINS nexus-systemplugin
)
