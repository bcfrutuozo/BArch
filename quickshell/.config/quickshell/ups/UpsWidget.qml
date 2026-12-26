// The UPS in the bar (agent/ups.py, barch-ups.service): UpsIcon.qml says charge and mode. The service writes
// ~/.local/state/barch/ups.json, at once when the mode changes. Hidden on a machine that never had one; gray
// when it stops answering. The notifications are rules of barch-events (ups.*). Left click: the panel.

pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import "../theme"

Item {
    id: root

    // the bar's island this widget sits in; the panel lines up with it
    readonly property Item island: {
        let p = root.parent
        while (p && p.radius === undefined) p = p.parent
        return p || root
    }

    property var last: ({})
    property real now: Date.now()
    readonly property bool stale: last.ok === true && now / 1000 - last.at > 45
    readonly property var ups: stale ? Object.assign({}, last, { ok: false, error: "No reading for a while (barch-ups.service)" }) : last
    readonly property color tint: ups.ok !== true ? Theme.dim
        : ups.on_battery && ups.low ? Theme.red : Theme.batteryColor(typeof ups.charge === "number" ? ups.charge : -1)

    implicitWidth: pill.implicitWidth
    implicitHeight: pill.implicitHeight
    visible: last.known === true

    FileView {
        id: file
        path: Quickshell.env("HOME") + "/.local/state/barch/ups.json"
        printErrors: false
        watchChanges: true
        onFileChanged: file.reload()
        onLoaded: {
            try { root.last = JSON.parse(file.text()) } catch (e) { return }
            root.now = Date.now()
        }
    }
    Timer {
        interval: 20000
        running: true
        repeat: true
        onTriggered: { root.now = Date.now(); file.reload() }          // the reload: a file born after the bar
    }

    UpsIcon {
        id: pill
        anchors.verticalCenter: parent.verticalCenter
        tint: root.tint
        replace: root.ups.ok === true && root.ups.replace === true
        charging: root.ups.ok === true && root.ups.charging === true
        onBattery: root.ups.ok === true && root.ups.on_battery === true
        low: root.ups.ok === true && root.ups.low === true
    }

    MouseArea {
        anchors.fill: parent
        onClicked: Popups.toggle(popup)
    }

    PopupWindow {
        id: popup
        PanelAnim { win: popup }
        Connections {
            target: popup
            function onVisibleChanged() { popup.visible ? Popups.opened(popup) : Popups.closed(popup) }
        }
        anchor.item: root.island
        anchor.rect.x: root.island.width - Theme.popupInset
        anchor.rect.y: root.island.height + Theme.popupGap
        anchor.rect.width: 1
        anchor.rect.height: 1
        anchor.edges: Edges.Top | Edges.Left
        anchor.gravity: Edges.Bottom | Edges.Left
        implicitWidth: 300
        implicitHeight: panel.implicitHeight
        color: "transparent"

        HyprlandFocusGrab {
            windows: [popup]
            active: popup.visible
            onCleared: Popups.hide(popup)
        }

        UpsPanel {
            id: panel
            anchors.fill: parent
            ups: root.ups
            tint: root.tint
        }
    }
}
