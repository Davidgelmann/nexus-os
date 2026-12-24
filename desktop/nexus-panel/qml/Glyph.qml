pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import Nexus.UI

// Line icon of the panel, drawn as a path so it follows the text colour at any
// size. All paths are made for a square of 24 units.
Item {
    id: root

    property string name
    property color color: Theme.colors.textPrimary
    property int size: Metrics.glyphSize

    readonly property var paths: ({
            "wifi-0": ["M12 19.2h.01", "M8.6 15.8a4.9 4.9 0 0 1 6.8 0M5.4 12.3a9.6 9.6 0 0 1 13.2 0M2.2 8.7a14.4 14.4 0 0 1 19.6 0"],
            "wifi-1": ["M12 19.2h.01M8.6 15.8a4.9 4.9 0 0 1 6.8 0", "M5.4 12.3a9.6 9.6 0 0 1 13.2 0M2.2 8.7a14.4 14.4 0 0 1 19.6 0"],
            "wifi-2": ["M12 19.2h.01M8.6 15.8a4.9 4.9 0 0 1 6.8 0M5.4 12.3a9.6 9.6 0 0 1 13.2 0", "M2.2 8.7a14.4 14.4 0 0 1 19.6 0"],
            "wifi-3": ["M12 19.2h.01M8.6 15.8a4.9 4.9 0 0 1 6.8 0M5.4 12.3a9.6 9.6 0 0 1 13.2 0M2.2 8.7a14.4 14.4 0 0 1 19.6 0", ""],
            "wifi-off": ["M4 4l16 16", "M12 19.2h.01M8.6 15.8a4.9 4.9 0 0 1 6.8 0M5.4 12.3a9.6 9.6 0 0 1 13.2 0M2.2 8.7a14.4 14.4 0 0 1 19.6 0"],
            "wired": ["M9 3.5h6v5H9zM4 15.5h6v5H4zM14 15.5h6v5h-6zM12 8.5V12M7 15.5V12h10v3.5", ""],
            "wired-off": ["M4 4l16 16", "M9 3.5h6v5H9zM4 15.5h6v5H4zM14 15.5h6v5h-6zM12 8.5V12M7 15.5V12h10v3.5"],
            "vpn": ["M12 3l7.5 3v5.5c0 4.4-3 7.8-7.5 9.5c-4.5-1.7-7.5-5.1-7.5-9.5V6zM9 12l2.2 2.2L15.2 10", ""],
            "volume-mute": ["M4 9.5h3.5L12 5.5v13L7.5 14.5H4zM16 9.5l5 5M21 9.5l-5 5", ""],
            "volume-low": ["M4 9.5h3.5L12 5.5v13L7.5 14.5H4z", "M15.5 9.2a4 4 0 0 1 0 5.6M18.2 6.5a7.8 7.8 0 0 1 0 11"],
            "volume-medium": ["M4 9.5h3.5L12 5.5v13L7.5 14.5H4zM15.5 9.2a4 4 0 0 1 0 5.6", "M18.2 6.5a7.8 7.8 0 0 1 0 11"],
            "volume-high": ["M4 9.5h3.5L12 5.5v13L7.5 14.5H4zM15.5 9.2a4 4 0 0 1 0 5.6M18.2 6.5a7.8 7.8 0 0 1 0 11", ""],
            "bell": ["M6 16.5V11a6 6 0 0 1 12 0v5.5l1.5 1.5h-15zM10 21h4", ""],
            "bell-off": ["M4 4l16 16", "M6 16.5V11a6 6 0 0 1 12 0v5.5l1.5 1.5h-15zM10 21h4"],
            "bluetooth": ["M7 7.5l10 9L12 21V3l5 4.5l-10 9", ""],
            "moon": ["M19.5 14.2A8 8 0 1 1 9.8 4.5a6.3 6.3 0 0 0 9.7 9.7z", ""],
            "contrast": ["M12 3.5a8.5 8.5 0 1 0 0 17a8.5 8.5 0 0 0 0-17zM12 3.5v17M12 8h4.5M12 12h8M12 16h5.5", ""],
            "sun": ["M12 8a4 4 0 1 0 0 8a4 4 0 0 0 0-8zM12 2.5v2M12 19.5v2M2.5 12h2M19.5 12h2M5.3 5.3l1.4 1.4M17.3 17.3l1.4 1.4M18.7 5.3l-1.4 1.4M6.7 17.3l-1.4 1.4", ""],
            "controls": ["M4 7.5h8.5M18.5 7.5H20M4 16.5h1.5M11.5 16.5H20M15.5 4.5a3 3 0 1 0 0 6a3 3 0 0 0 0-6zM8.5 13.5a3 3 0 1 0 0 6a3 3 0 0 0 0-6z", ""],
            "lock": ["M6 11h12v9H6zM8.5 11V8a3.5 3.5 0 0 1 7 0v3", ""],
            "sleep": ["M19.5 14.2A8 8 0 1 1 9.8 4.5a6.3 6.3 0 0 0 9.7 9.7zM15.5 4h4.5l-4.5 5h4.5", ""],
            "log-out": ["M10 4H5.5v16H10M10.5 12H20M16 8l4 4l-4 4", ""],
            "restart": ["M19.5 12a7.5 7.5 0 1 1-2.4-5.5M19.5 3.5V7.5H15.5", ""],
            "power": ["M12 3.5V12M7 6.5a7.5 7.5 0 1 0 10 0", ""],
            "bolt": ["M13 3L6 13.5h5.5L11 21l7-10.5h-5.5z", ""],
            "chevron-left": ["M14.5 6l-6 6l6 6", ""],
            "chevron-right": ["M9.5 6l6 6l-6 6", ""],
            "minimize": ["M6 18h12", ""],
            "maximize": ["M5.5 5.5h13v13h-13z", ""],
            "restore": ["M5 9h10v10H5zM9 9V5h10v10h-4", ""],
            "close": ["M6 6l12 12M18 6L6 18", ""],
            "check": ["M5 12.5l4.5 4.5L19 7.5", ""],
            "radio": ["M12 5a7 7 0 1 0 0 14a7 7 0 0 0 0-14zM12 11a1 1 0 1 0 0 2a1 1 0 0 0 0-2z", ""]
        })

    implicitWidth: size
    implicitHeight: size
    Accessible.ignored: true

    component Line: Shape {
        id: line

        property string path

        width: 24
        height: 24
        visible: path !== ""
        anchors.centerIn: parent
        scale: root.size / 24
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.color
            strokeWidth: 1.8
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin

            PathSvg {
                path: line.path
            }
        }
    }

    Line {
        path: root.paths[root.name]?.[0] ?? ""
    }

    Line {
        path: root.paths[root.name]?.[1] ?? ""
        opacity: root.name.endsWith("-off") ? 0.6 : 0.35
    }
}
