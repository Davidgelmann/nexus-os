import QtQuick
import Nexus.UI

// Applies the user's appearance settings to this process. Every component has
// one of these in its Main.qml.
QtObject {
    readonly property Binding modeBinding: Binding {
        target: Theme
        property: "mode"
        value: ShellSettings.colorMode
    }
    readonly property Binding motionBinding: Binding {
        target: Theme
        property: "reducedMotion"
        value: ShellSettings.reducedMotion
    }
    readonly property Binding transparencyBinding: Binding {
        target: Theme
        property: "reducedTransparency"
        value: ShellSettings.reducedTransparency
    }
}
