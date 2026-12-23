# Nexus.UI: the shared design system. It must not depend on any other NEXUS
# module, so every shell component and application can use it.
set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_library(nexus-ui STATIC)
qt_add_qml_module(nexus-ui
    URI Nexus.UI
    VERSION 1.0
    QML_FILES
        Theme.qml
        ThemePalette.qml
        LightPalette.qml
        DarkPalette.qml
        FocusRing.qml
        NexusCard.qml
        NexusLabel.qml
        NexusPage.qml
        NexusSwitch.qml
        NavigationItem.qml
        NavigationBar.qml
        SegmentedControl.qml
)
target_link_libraries(nexus-ui PRIVATE Qt6::Quick)
