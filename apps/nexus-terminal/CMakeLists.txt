find_package(PkgConfig REQUIRED)
# Global, because the tests in another folder link the module too.
pkg_check_modules(VTERM REQUIRED IMPORTED_TARGET GLOBAL vterm)

nexus_add_application(NAME terminal MODULE Terminal
    SOURCES
        src/colorpalette.cpp
        src/colorpalette.h
        src/pastefilter.cpp
        src/pastefilter.h
        src/ptyprocess.cpp
        src/ptyprocess.h
        src/startplan.cpp
        src/startplan.h
        src/terminalpainter.cpp
        src/terminalpainter.h
        src/terminalscreen.cpp
        src/terminalscreen.h
        src/terminalsession.cpp
        src/terminalsession.h
        src/terminalsettings.cpp
        src/terminalsettings.h
        src/terminaltext.cpp
        src/terminaltext.h
        src/terminalview.cpp
        src/terminalview.h
    QML_FILES
        qml/FindBar.qml
        qml/Main.qml
        qml/PreferencesDialog.qml
        qml/TabBar.qml
        qml/TerminalPage.qml
    LIBRARIES
        PkgConfig::VTERM
)
