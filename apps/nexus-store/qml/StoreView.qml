import QtQuick
import Nexus.UI

// One entry of the navigation: its lists, and as the last child the page of the
// application that was opened from them.
NexusPageStack {
    id: root

    property string openKey
    // Which of the lists is below the application's page.
    property int listIndex: 0

    readonly property bool canGoBack: openKey.length > 0 || listIndex > 0

    // The view is back on this page.
    signal returned

    function openApplication(key: string): void {
        openKey = key;
    }

    function goBack(): void {
        if (openKey.length > 0)
            openKey = "";
        else
            listIndex = 0;
        returned();
    }

    horizontal: true
    currentIndex: openKey.length > 0 ? pages.length - 1 : listIndex
}
