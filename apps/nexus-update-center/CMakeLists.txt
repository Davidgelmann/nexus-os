find_package(KF6 REQUIRED COMPONENTS Archive)
find_package(Qt6 REQUIRED COMPONENTS Concurrent)

set_source_files_properties(qml/Phrases.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

nexus_add_application(NAME update-center MODULE UpdateCenter
    SOURCES
        src/appupdates.cpp
        src/appupdates.h
        src/aptlog.cpp
        src/aptlog.h
        src/historymodel.cpp
        src/historymodel.h
        src/jobtracker.cpp
        src/jobtracker.h
        src/servicestate.cpp
        src/servicestate.h
        src/systemstatus.cpp
        src/systemstatus.h
        src/systemupdates.cpp
        src/systemupdates.h
        src/updateoptions.cpp
        src/updateoptions.h
    QML_FILES
        qml/AppsCard.qml
        qml/Backend.qml
        qml/ExpandButton.qml
        qml/FadingLabel.qml
        qml/FailureDetails.qml
        qml/HistoryPage.qml
        qml/HistoryRow.qml
        qml/Main.qml
        qml/OptionsPage.qml
        qml/PackageGroup.qml
        qml/PackageRows.qml
        qml/Phrases.qml
        qml/RecoveryCard.qml
        qml/SmoothCard.qml
        qml/StatusAction.qml
        qml/StatusBadge.qml
        qml/StatusCard.qml
        qml/SwitchRow.qml
        qml/UpdatesPage.qml
    IMPORTS Nexus.System
    LIBRARIES nexus-system KF6::Archive Qt6::Concurrent
    PLUGINS nexus-systemplugin
)
