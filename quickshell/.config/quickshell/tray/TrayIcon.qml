// TrayIcon.qml: one system tray item (StatusNotifierItem) in the bar: click activates, middle click the
// secondary action, right click its menu. Its key in the bar's order is "tray:<app id in lower case>"
// ("tray:<title>" for Wine apps).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import Quickshell
import Quickshell.Widgets
import "../theme"

IconImage {
    id: icon
    required property var modelData
    required property var window              // the bar's PanelWindow, for the menu

    // Wine/Proton apps get an id with a window number that changes at every start ("wine-0x200e4-0"): their
    // title ("Battle.net") names them instead
    objectName: {
        const id = (icon.modelData && icon.modelData.id) || ""
        const title = (icon.modelData && icon.modelData.title) || ""
        return "tray:" + ((/^wine-/.test(id) && title) ? title : (id || title)).toLowerCase()
    }

    // in light mode, light panel icons become the theme's dark ones (Theme.trayIcon)
    source: Theme.trayIcon(modelData.icon)
    implicitSize: 16
    // apps that pick their icon's color themselves and get the contrast wrong: a silhouette in the bar's text color
    readonly property bool forceMono: Theme.monoTrayApps.some(a =>
        ((icon.modelData.id || "") + " " + (icon.modelData.title || "")).toLowerCase().includes(a))
    layer.enabled: forceMono
    layer.effect: MultiEffect {
        brightness: Theme.isDark ? 1.0 : -1.0
        colorization: 1.0
        colorizationColor: Theme.fg
    }
    scale: mouse.containsMouse ? 1.2 : 1.0
    Behavior on scale { NumberAnimation { duration: 120 } }

    QsMenuAnchor {
        id: menuAnchor
        menu: icon.modelData.menu
        anchor.window: icon.window
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        anchors.margins: -4
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
        onClicked: m => {
            const item = icon.modelData
            if (m.button === Qt.RightButton || item.onlyMenu) {
                if (item.hasMenu) {
                    // right under the icon
                    const pos = icon.mapToItem(null, 0, icon.height)
                    menuAnchor.anchor.rect.x = pos.x
                    menuAnchor.anchor.rect.y = pos.y
                    menuAnchor.open()
                } else {
                    // Wine/Proton apps: their own menu, at the pointer
                    Quickshell.execDetached(["bash", Quickshell.shellDir + "/sni-context-menu.sh", item.id])
                }
            } else if (m.button === Qt.MiddleButton) {
                item.secondaryActivate()
            } else {
                item.activate()
            }
        }
    }
}
