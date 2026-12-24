import Nexus.UI

// Button of the status card. The card has to know which of its buttons are
// wanted even while the card itself is hidden, when `visible` is always false.
NexusButton {
    property bool shown: true

    visible: shown
}
