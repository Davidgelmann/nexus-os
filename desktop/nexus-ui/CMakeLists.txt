# Nexus.UI: the shared design system. It must not depend on any other NEXUS
# module, so every shell component and application can use it.
set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_library(nexus-ui STATIC)
qt_add_qml_module(nexus-ui
    URI Nexus.UI
    VERSION 1.0
    SOURCES
        src/focustrap.cpp
        src/focustrap.h
        src/nexussymbol.cpp
        src/nexussymbol.h
    QML_FILES
        Theme.qml
        ThemePalette.qml
        LiquidSpan.qml
        SelectionPill.qml
        LightPalette.qml
        DarkPalette.qml
        FocusRing.qml
        GlassScene.qml
        GlassSurface.qml
        NexusCard.qml
        NexusLabel.qml
        NexusPage.qml
        NexusPageStack.qml
        NexusSwitch.qml
        NexusWallpaper.qml
        NavigationItem.qml
        NavigationBar.qml
        SegmentedControl.qml
        NexusButton.qml
        NexusDialog.qml
        NexusIconButton.qml
        NexusListItem.qml
        NexusMenu.qml
        NexusProgressBar.qml
        NexusScrollBar.qml
        NexusSelect.qml
        NexusSlider.qml
        NexusTextField.qml
        OverlayItem.qml
)
target_include_directories(nexus-ui PUBLIC src)
target_link_libraries(nexus-ui PRIVATE Qt6::Quick)
nexus_warn_sources(src/focustrap.cpp src/nexussymbol.cpp)

# Compiled at build time, so programs need no shader compiler at run time.
qt_add_shaders(nexus-ui nexus-ui-shaders
    BATCHABLE
    PREFIX "/qt/qml/Nexus/UI"
    FILES
        shaders/blur.frag
        shaders/glass.frag
        shaders/glass.vert
        shaders/wallpaper.frag
)
# The same glass for windows whose backdrop only the compositor can see.
qt_add_shaders(nexus-ui nexus-ui-shaders-plain
    PREFIX "/qt/qml/Nexus/UI"
    DEFINES WITHOUT_BACKDROP
    FILES shaders/glass.frag
    OUTPUTS shaders/glass-plain.frag.qsb
)
