// The Corsair Scimitar's battery in the bar while the mouse answers (through its receiver, or on its cable, charging),
// the same place and look as the gamepads. `barch mouse status --json` (agent/mouse.py: hidraw, read only, or what barch-lightsd read) every two
// minutes; it also writes ~/.local/state/barch/mouse.json, which BArch Control's Keys page shows. A notification at
// 20 % and at 10 %, each once per discharge (the rules of control/src/machine/mousestate.h, barch-inbox's on Windows).
// Left click: the panel (level, charging or not), read again as it opens.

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

    readonly property int lowLevel: 20
    readonly property int emptyLevel: 10
    readonly property int rearmLevel: 30          // charged past it, the warnings are given again

    property string link: "none"                  // receiver, cable, asleep, none
    property int battery: -1
    property int warned: 0                        // the warning given this discharge: 0, lowLevel, emptyLevel
    readonly property bool known: link === "receiver" || link === "cable"          // battery -1: the cable just moved, it is about to say
    readonly property bool charging: link === "cable"
    // on its cable the mouse may say 100 % before it is full, so the last level through the receiver is kept
    property int lastLevel: -1
    readonly property color tint: charging ? Theme.good : Theme.batteryColor(battery)

    implicitWidth: pill.implicitWidth
    implicitHeight: pill.implicitHeight
    visible: known

    function take(s) {
        root.link = s.link
        root.battery = s.battery
        if (s.link === "receiver" && s.battery >= 0) root.lastLevel = s.battery
        root.checkBattery()
    }
    function refresh() { if (!reader.running) reader.running = true }

    // one discharge: lowLevel once, emptyLevel once, again only after the cable or a charge past rearmLevel
    function checkBattery() {
        if (!root.known || (root.battery < 0 && !root.charging)) return
        if (root.link === "cable" || root.battery >= root.rearmLevel) { root.warned = 0; return }
        const level = root.battery <= root.emptyLevel ? root.emptyLevel : root.battery <= root.lowLevel ? root.lowLevel : 0
        if (level === 0 || (root.warned !== 0 && root.warned <= level)) return
        root.warned = level
        Quickshell.execDetached(["barch", "notify", "Scimitar", "Battery at " + root.battery + "%: plug its cable in.",
                                 "--app", "Mouse"])
    }

    Process {
        id: reader
        command: ["barch", "--json", "mouse", "status"]
        stdout: StdioCollector {
            onStreamFinished: {
                let s = null
                try { s = JSON.parse(text) } catch (e) { s = null }
                if (!s || !s.ok) {          // no udev rule, a refusal: hidden until it answers
                    root.link = "none"
                    root.battery = -1
                    return
                }
                root.take(s)
            }
        }
    }
    // barch-lightsd writes the same reading when the cable goes in or out: no wait for the next round
    FileView {
        id: file
        path: Quickshell.env("HOME") + "/.local/state/barch/mouse.json"
        printErrors: false
        watchChanges: true
        onFileChanged: file.reload()
        onLoaded: { try { const s = JSON.parse(file.text()); if (s.link) root.take(s) } catch (e) {} }
    }
    Timer {
        interval: 120000
        running: true
        repeat: true
        triggeredOnStart: true
        onTriggered: root.refresh()
    }

    BatteryIcon {
        id: pill
        glyph: String.fromCodePoint(0xF037D)          // md-mouse
        level: root.battery
        charging: root.charging
        tint: root.tint
    }

    MouseArea {
        anchors.fill: parent
        onClicked: { root.refresh(); Popups.toggle(popup) }
    }

    // ---- panel ----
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

        MousePanel {
            id: panel
            anchors.fill: parent
            battery: root.battery
            lastLevel: root.lastLevel
            charging: root.charging
            tint: root.tint
            glyph: pill.glyph
        }
    }
}
