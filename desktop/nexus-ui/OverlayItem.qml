import QtQuick

// Base of dialogs and menus. It moves itself into the overlay of the nearest
// GlassScene, so it can be declared anywhere below one. While it is open,
// clicks and the Tab key stay inside.
FocusScope {
    id: root

    default property alias content: trap.data
    property bool open: false
    property real scrim: 0
    property bool closeOnOutsideClick: true

    property GlassScene scene: null
    property Item previousFocus: null

    // Sent once the content can take focus.
    signal opened
    signal closed

    function show(): void {
        if (open)
            return;
        attach();
        if (!scene) {
            console.warn("A dialog or menu needs a GlassScene above it");
            return;
        }
        previousFocus = Window.activeFocusItem;
        scene.modalCount += 1;
        // Above everything that is already open.
        z = scene.modalCount;
        open = true;
        forceActiveFocus(Qt.PopupFocusReason);
        opened();
    }

    function close(): void {
        if (!open)
            return;
        open = false;
        scene.modalCount -= 1;
        previousFocus?.forceActiveFocus(Qt.PopupFocusReason);
        previousFocus = null;
        closed();
    }

    function attach(): void {
        for (let ancestor = parent; ancestor && !scene; ancestor = ancestor.parent)
            scene = ancestor as GlassScene;
        if (scene)
            parent = scene.overlay;
    }

    // Not before attach(), because the first parent may be a layout.
    anchors.fill: scene ? parent : null
    visible: open || opacity > 0
    enabled: open
    opacity: open ? 1 : 0
    Keys.onEscapePressed: close()

    Component.onCompleted: attach()
    // The owner may be destroyed while this is open.
    Component.onDestruction: {
        if (open && scene)
            scene.modalCount -= 1;
    }

    Behavior on opacity {
        NumberAnimation {
            duration: Theme.durationNormal
        }
    }

    FocusTrap {
        id: trap

        anchors.fill: parent
        active: root.open

        // Below the content, which is added after them.
        Rectangle {
            anchors.fill: parent
            color: "#000000"
            opacity: root.scrim
        }

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            hoverEnabled: true
            onPressed: {
                if (root.closeOnOutsideClick)
                    root.close();
            }
            onWheel: wheel => wheel.accepted = true
        }
    }
}
