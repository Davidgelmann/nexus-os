# Services of the desktop and of KWin that have no NEXUS service in between.
find_package(KF6 REQUIRED COMPONENTS Config CoreAddons Screen Service)

nexus_add_application(NAME settings MODULE Settings
    SOURCES
        src/appearancewriter.cpp
        src/appearancewriter.h
        src/dbuscall.cpp
        src/dbuscall.h
        src/defaultapplications.cpp
        src/defaultapplications.h
        src/desktopcolorscheme.cpp
        src/desktopcolorscheme.h
        src/displaybackend.h
        src/displayconfig.cpp
        src/displayconfig.h
        src/displaysettings.cpp
        src/displaysettings.h
        src/hostsettings.cpp
        src/hostsettings.h
        src/installedapplications.cpp
        src/installedapplications.h
        src/keyboardlayouts.cpp
        src/keyboardlayouts.h
        src/kscreenbackend.cpp
        src/kscreenbackend.h
        src/localesettings.cpp
        src/localesettings.h
        src/pointerdevices.cpp
        src/pointerdevices.h
        src/systeminformation.cpp
        src/systeminformation.h
        src/systemservice.cpp
        src/systemservice.h
        src/timesettings.cpp
        src/timesettings.h
        src/keyedlistmodel.cpp
        src/keyedlistmodel.h
    QML_FILES
        qml/Main.qml
        qml/NetworkPage.qml
        qml/BluetoothPage.qml
        qml/SoundPage.qml
        qml/PowerPage.qml
        qml/DisplayPage.qml
        qml/AppearancePage.qml
        qml/DesktopPage.qml
        qml/NotificationsPage.qml
        qml/InputPage.qml
        qml/ApplicationsPage.qml
        qml/RegionPage.qml
        qml/AboutPage.qml
        qml/parts/ColorModeTile.qml
        qml/parts/DisplayArrangement.qml
        qml/parts/InfoRow.qml
        qml/parts/PickerDialog.qml
        qml/parts/PointerCard.qml
        qml/parts/ToggleRow.qml
        qml/connect/ConnectCard.qml
        qml/connect/ConnectionList.qml
        qml/connect/DeviceDetails.qml
        qml/connect/NetworkWords.qml
        qml/connect/PairingDialog.qml
        qml/connect/PasswordField.qml
        qml/connect/RowList.qml
        qml/connect/ServiceClient.qml
        qml/connect/ServiceNotice.qml
        qml/connect/ServiceSlider.qml
        qml/connect/ServiceSwitch.qml
        qml/connect/SwitchRow.qml
        qml/connect/VolumeRow.qml
        qml/connect/WifiDialog.qml
    IMPORTS Nexus.System
    LIBRARIES nexus-system Qt6::DBus KF6::ConfigCore KF6::CoreAddons KF6::Screen KF6::Service
    PLUGINS nexus-systemplugin
)
