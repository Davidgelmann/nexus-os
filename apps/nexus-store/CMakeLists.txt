find_package(AppStreamQt 1.0 REQUIRED)
find_package(packagekitqt6 REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS Concurrent Network)

nexus_add_application(NAME store MODULE Store
    SOURCES
        src/applicationdetails.cpp
        src/applicationdetails.h
        src/applicationid.cpp
        src/applicationid.h
        src/applicationmodel.cpp
        src/applicationmodel.h
        src/aptsource.cpp
        src/aptsource.h
        src/catalogue.cpp
        src/catalogue.h
        src/entry.h
        src/essentialpackages.cpp
        src/essentialpackages.h
        src/flatpaksource.cpp
        src/flatpaksource.h
        src/jobqueue.cpp
        src/jobqueue.h
        src/markup.cpp
        src/markup.h
        src/remoteimage.cpp
        src/remoteimage.h
        src/sourcebackend.cpp
        src/sourcebackend.h
        src/store.cpp
        src/store.h
    QML_FILES
        qml/AppIcon.qml
        qml/ApplicationGrid.qml
        qml/ApplicationPage.qml
        qml/ApplicationTile.qml
        qml/CatalogueNotice.qml
        qml/CategoryTile.qml
        qml/DiscoverPage.qml
        qml/Fact.qml
        qml/FlatpakBridge.qml
        qml/IconBadge.qml
        qml/InstalledPage.qml
        qml/JobStrip.qml
        qml/Main.qml
        qml/RemovalDialog.qml
        qml/ScreenshotThumbnail.qml
        qml/ScreenshotViewer.qml
        qml/SearchPage.qml
        qml/SourceHeading.qml
        qml/SourcesPage.qml
        qml/StoreView.qml
        qml/Tile.qml
    IMPORTS Nexus.System
    LIBRARIES nexus-system AppStreamQt PK::packagekitqt6 Qt6::Concurrent Qt6::Network
    PLUGINS nexus-systemplugin
)
