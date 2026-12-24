import QtQuick
import QtQuick.Shapes
import Nexus.UI

// Line symbols of this component on a 24 px grid. Theme icons do not follow
// the text colour, so the controls use these instead.
Item {
    id: root

    property string name
    property int size: 20
    property color color: Theme.colors.textPrimary

    readonly property var paths: ({
            "close": "M7 7 L17 17 M17 7 L7 17",
            "down": "M6 9.5 L12 15.5 L18 9.5",
            "pause": "M9 6 V18 M15 6 V18",
            "play": "M8 5.5 L18 12 L8 18.5 Z",
            "bell": "M6 16.5 V11 A6 6 0 0 1 18 11 V16.5 L19.5 18 H4.5 Z M10 21 H14",
            "bell-off": "M6 16.5 V11 A6 6 0 0 1 18 11 V16.5 L19.5 18 H4.5 Z M10 21 H14 M4 4 L20 20",
            "warning": "M12 4 L21 19.5 H3 Z M12 10 V14 M12 16.7 V16.8",
            "volume": "M4 9.5 H7.5 L12 5.5 V18.5 L7.5 14.5 H4 Z M15 9 A4 4 0 0 1 15 15 M17.5 6.5 A8 8 0 0 1 17.5 17.5",
            "volume-low": "M4 9.5 H7.5 L12 5.5 V18.5 L7.5 14.5 H4 Z M15 9 A4 4 0 0 1 15 15",
            "volume-muted": "M4 9.5 H7.5 L12 5.5 V18.5 L7.5 14.5 H4 Z M15.5 9.5 L20.5 14.5 M20.5 9.5 L15.5 14.5",
            "microphone": "M12 3.5 A2.8 2.8 0 0 1 14.8 6.3 V11 A2.8 2.8 0 0 1 9.2 11 V6.3 A2.8 2.8 0 0 1 12 3.5 Z M6 11 A6 6 0 0 0 18 11 M12 17 V20.5 M9 20.5 H15",
            "microphone-muted": "M12 3.5 A2.8 2.8 0 0 1 14.8 6.3 V11 A2.8 2.8 0 0 1 9.2 11 V6.3 A2.8 2.8 0 0 1 12 3.5 Z M6 11 A6 6 0 0 0 18 11 M12 17 V20.5 M9 20.5 H15 M4 4 L20 20",
            "brightness": "M8 12 A4 4 0 1 1 16 12 A4 4 0 1 1 8 12 Z M12 3 V5 M12 19 V21 M3 12 H5 M19 12 H21 M5.6 5.6 L7 7 M17 17 L18.4 18.4 M18.4 5.6 L17 7 M7 17 L5.6 18.4",
            "keyboard": "M4.5 6.5 H19.5 A1.5 1.5 0 0 1 21 8 V16 A1.5 1.5 0 0 1 19.5 17.5 H4.5 A1.5 1.5 0 0 1 3 16 V8 A1.5 1.5 0 0 1 4.5 6.5 Z M7 10 V10.1 M10.3 10 V10.1 M13.7 10 V10.1 M17 10 V10.1 M8 14 H16",
            "desktop": "M4.5 5 H19.5 A1.5 1.5 0 0 1 21 6.5 V14.5 A1.5 1.5 0 0 1 19.5 16 H4.5 A1.5 1.5 0 0 1 3 14.5 V6.5 A1.5 1.5 0 0 1 4.5 5 Z M12 16 V19.5 M8.5 19.5 H15.5"
        })

    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true

    Shape {
        width: 24
        height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.color
            strokeWidth: 1.75
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg {
                path: root.paths[root.name] ?? ""
            }
        }
    }
}
