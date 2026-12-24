import QtQuick

// One slide: a translucent card with a picture, a heading and a short text.
// The presentation decides which slide is current. The card fades and glides.
Item {
    id: slide

    // The Presentation type of Calamares finds its slides by this property.
    readonly property bool isSlide: true
    // Presentation also reads these two.
    readonly property bool delayPoints: false
    readonly property string notes: ""
    property string heading
    property string body
    property int number
    property int count

    anchors.fill: parent
    visible: false
    onVisibleChanged: {
        if (visible)
            entrance.restart();
    }

    ParallelAnimation {
        id: entrance

        NumberAnimation {
            target: card
            property: "opacity"
            from: 0
            to: 1
            duration: 450
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            target: glide
            property: "y"
            from: 18
            to: 0
            duration: 450
            easing.type: Easing.OutCubic
        }
    }

    Item {
        id: card

        anchors.centerIn: parent
        width: Math.min(parent.width - 64, 620)
        height: content.height + 72
        transform: Translate {
            id: glide
        }

        // Second pane behind the card, for depth.
        Rectangle {
            x: 22
            y: 22
            width: parent.width
            height: parent.height
            radius: 28
            color: "#40ffffff"
            border.color: "#80ffffff"
        }

        Rectangle {
            anchors.fill: parent
            radius: 28
            border.color: "#f0ffffff"
            border.width: 1.5
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: "#e6ffffff"
                }
                GradientStop {
                    position: 1
                    color: "#b8ffffff"
                }
            }
        }

        Column {
            id: content

            anchors.centerIn: parent
            width: parent.width - 80
            spacing: 14

            Image {
                source: "logo.svg"
                sourceSize: Qt.size(112, 112)
                width: 56
                height: 56
            }

            Text {
                width: parent.width
                text: slide.heading
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                color: "#12191c"
                font.family: "Inter"
                font.pixelSize: 28
                font.weight: Font.DemiBold
            }

            Text {
                width: parent.width
                text: slide.body
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                lineHeight: 1.35
                color: "#33424a"
                font.family: "Inter"
                font.pixelSize: 16
            }

            Row {
                spacing: 6
                topPadding: 8

                Repeater {
                    model: slide.count

                    Rectangle {
                        required property int index

                        width: index === slide.number ? 22 : 8
                        height: 8
                        radius: 4
                        color: index === slide.number ? "#0b6e69" : "#74838a"
                    }
                }
            }
        }
    }
}
