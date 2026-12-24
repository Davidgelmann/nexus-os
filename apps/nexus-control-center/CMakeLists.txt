find_package(Qt6 REQUIRED COMPONENTS Concurrent DBus)
find_package(KF6 REQUIRED COMPONENTS KIO)

set_source_files_properties(qml/Format.qml qml/GamingChecks.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

nexus_add_application(NAME control-center MODULE ControlCenter
    SOURCES
        src/computerinfo.cpp
        src/computerinfo.h
        src/exposurewatch.cpp
        src/exposurewatch.h
        src/filesystems.cpp
        src/filesystems.h
        src/foldercleaner.cpp
        src/foldercleaner.h
        src/processcontrol.cpp
        src/processcontrol.h
        src/processmodel.cpp
        src/processmodel.h
        src/processreader.cpp
        src/processreader.h
        src/processrole.cpp
        src/processrole.h
        src/procparser.cpp
        src/procparser.h
        src/storagemonitor.cpp
        src/storagemonitor.h
        src/systemmonitor.cpp
        src/systemmonitor.h
        src/systemsample.cpp
        src/systemsample.h
    QML_FILES
        qml/CardHeader.qml
        qml/CopyField.qml
        qml/Format.qml
        qml/GamingChecks.qml
        qml/GamingPage.qml
        qml/HardwarePage.qml
        qml/HistoryPlot.qml
        qml/InfoRow.qml
        qml/Main.qml
        qml/MeterTile.qml
        qml/OverviewPage.qml
        qml/PerformancePage.qml
        qml/PlotTile.qml
        qml/ProcessesPage.qml
        qml/ProcessHeader.qml
        qml/ProcessRow.qml
        qml/RecoveryPage.qml
        qml/StoragePage.qml
        qml/UsageBar.qml
    IMPORTS Nexus.System QtQuick.Shapes
    LIBRARIES nexus-system Qt6::Concurrent Qt6::DBus KF6::KIOCore
    PLUGINS nexus-systemplugin
)
