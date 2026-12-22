// The iPhone, through BlueFerry (blueferry.service: messages and contacts over classic Bluetooth, the apps'
// notifications and the battery over LE): an icon in the color of its battery in the bar while it is connected.
// On a USB cable to this PC the phone tells its battery and whether it charges (libimobiledevice, once trusted), Bluetooth or not.
// Click: the panel (battery, what is connected, the messages window, reconnect). The notifications
// themselves reach the bar's own server, which shows them under the app's name (notifications/Notifs.qml).
// The phone's sound stays on the phone: BlueFerry puts it back only once everything is connected, so
// this does it when the stream opens here without having been asked for (`blueferry audio pc` asks).
// IPC "iphone" (barch iphone): status, reconnect.

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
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
    property var info: ({})                 // BlueFerry's GetStatus ({} = the service is not there)
    readonly property bool connected: info.bredr === true || info.le === true
    property var usb: null                  // { level, charging, full } while it is on a cable to this PC
    readonly property int level: usb ? usb.level
        : connected && typeof info.phone_battery_level === "number" ? info.phone_battery_level : -1
    readonly property bool low: level >= 0 && level <= lowLevel
    readonly property bool messages: info.map === true
    readonly property bool appNotifications: info.ancs === true
    readonly property bool soundHere: info.phone_audio_route === "pc"

    implicitWidth: pill.implicitWidth
    implicitHeight: pill.implicitHeight
    visible: connected || usb !== null

    function status() {
        return { ok: true, service: info.daemon === true, connected: connected, battery: level, charging: charging, usb: usb !== null, messages: messages,
                 contacts: info.pbap === true, notifications: appNotifications,
                 sound: soundHere ? "pc" : "phone", link_drops: info.le_flap_count || 0 }
    }
    function reconnect() { Quickshell.execDetached(["blueferry", "reconnect"]) }

    // ---- state: asked again when BlueFerry says something changed, and once a minute ----
    Process {
        id: ask
        running: true
        // --auto-start=no: asking must not start a service that was stopped
        command: ["busctl", "--user", "--auto-start=no", "--json=short", "call", "io.weirdware.BlueFerry",
                  "/io/weirdware/BlueFerry", "io.weirdware.BlueFerry.Messages1", "GetStatus"]
        stdout: StdioCollector {
            onStreamFinished: {
                try { root.info = JSON.parse(JSON.parse(text).data[0]) } catch (e) { root.info = {} }
                root.checkBattery()
                root.checkSound()
            }
        }
    }
    Process {
        id: watch
        running: true
        command: ["gdbus", "monitor", "--session", "--dest", "io.weirdware.BlueFerry", "--object-path", "/io/weirdware/BlueFerry"]
        stdout: SplitParser { onRead: if (!soon.running) soon.start() }
    }
    Timer { id: soon; interval: 1500; onTriggered: ask.running = true }
    Timer {
        interval: 60000
        running: true
        repeat: true
        onTriggered: { ask.running = true; watch.running = true; usbAsk.running = true; usbWatch.running = true }
    }

    // ---- on the USB cable: read when a USB device comes or goes, and once a minute ----
    Process {
        id: usbAsk
        running: true
        // validate first: a phone this PC was never trusted by would be asked for trust again and again
        command: ["sh", "-c", 'idevicepair validate >/dev/null 2>&1 && exec ideviceinfo -q com.apple.mobile.battery']
        stdout: StdioCollector {
            onStreamFinished: {
                const v = {}
                for (const l of text.split("\n")) { const i = l.indexOf(": "); if (i > 0) v[l.slice(0, i)] = l.slice(i + 2) }
                const level = parseInt(v.BatteryCurrentCapacity)
                const before = root.usb
                root.usb = isNaN(level) || v.ExternalConnected !== "true" ? null
                    : { level: level, charging: v.BatteryIsCharging === "true", full: v.FullyCharged === "true" }
                if (!root.usb || root.usb.charging || root.usb.full) usbGuess.stop()
                else if (!before) usbGuess.restart()
                root.checkBattery()
            }
        }
    }
    Process {
        id: usbWatch
        running: true
        command: ["udevadm", "monitor", "--udev", "--subsystem-match=usb/usb_device"]
        stdout: SplitParser {
            onRead: line => {
                if (line.includes(" remove ")) usbAsk.running = true
                if (line.includes(" add ") || line.includes(" bind ")) { usbSoon.tries = 60; usbSoon.restart() }
            }
        }
    }
    // the phone answers at once but takes a few seconds to say it charges: asked every second (20 ms each) until it does; usbGuess fills the wait
    Timer {
        id: usbSoon
        property int tries: 0
        interval: 1000
        onTriggered: {
            if (root.usb && (root.usb.charging || root.usb.full)) return
            usbAsk.running = true
            if (--tries > 0) restart()
        }
    }

    // just plugged in: taken as charging, since the phone needs some 20 s to say so. After a minute its word counts
    // (it may hold the charge, at its own limit for instance)
    Timer { id: usbGuess; interval: 60000 }

    // ---- low battery: one notification per discharge (again only after it climbs back) ----
    property bool warned: false
    // the iPhone tells the level, never whether it charges: a level that rose means a charger, one that fell its end
    // (on the cable to this PC it does say)
    property int lastLevel: -1
    property bool rising: false
    readonly property bool charging: usb ? usb.charging || usbGuess.running : rising
    function checkBattery() {
        if (root.level < 0) { root.lastLevel = -1; root.rising = false; return }
        if (root.lastLevel >= 0 && root.level !== root.lastLevel) root.rising = root.level > root.lastLevel
        root.lastLevel = root.level
        if (root.low && !root.charging && !root.warned)
            Quickshell.execDetached(["barch", "notify", "iPhone battery at " + root.level + "%", "Time to charge it.", "--app", "iPhone"])
        root.warned = root.low || (root.warned && root.level < root.lowLevel + 10)
    }

    // ---- sound: at most once every 10 s, asked again after that while it stays here ----
    property real soundMoved: 0
    function checkSound() {
        if (!root.soundHere || root.info.phone_audio_preference !== "phone" || root.info.phone_audio_pending) return
        if (Date.now() - root.soundMoved < 10000) { soundAgain.restart(); return }
        root.soundMoved = Date.now()
        Quickshell.execDetached(["blueferry", "audio", "phone"])
        soundAgain.restart()
    }
    Timer { id: soundAgain; interval: 10500; onTriggered: ask.running = true }

    IpcHandler {
        target: "iphone"
        function status(): string { return JSON.stringify(root.status()) }
        function reconnect(): string {
            if (root.info.daemon !== true) return JSON.stringify({ ok: false, error: "BlueFerry is not running" })
            root.reconnect()
            return JSON.stringify(root.status())
        }
    }

    component Label: Text {
        color: Theme.fg
        font.family: Theme.font
        font.pixelSize: Theme.fontSize
    }

    // ---- bar item ----
    BatteryIcon {
        id: pill
        glyph: String.fromCodePoint(0xF011C)          // md-cellphone
        level: root.level
        charging: root.charging
    }

    MouseArea {
        anchors.fill: parent
        onClicked: { ask.running = true; usbAsk.running = true; Popups.toggle(popup) }
    }

    component Entry: Rectangle {
        id: entry
        property string label: ""
        property color tone: Theme.fg
        signal activated()
        Layout.fillWidth: true
        implicitHeight: 30
        radius: 6
        color: hover.containsMouse ? Theme.border : "transparent"
        Label {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 8
            text: entry.label
            color: entry.tone
        }
        MouseArea {
            id: hover
            anchors.fill: parent
            hoverEnabled: true
            onClicked: entry.activated()
        }
    }

    component Fact: RowLayout {
        id: fact
        property string label: ""
        property string value: ""
        property bool good: false
        Layout.fillWidth: true
        Label { text: fact.label; color: Theme.dim; font.pixelSize: Theme.fontSize - 1; Layout.fillWidth: true }
        Label { text: fact.value; color: fact.good ? Theme.fg : Theme.warn; font.pixelSize: Theme.fontSize - 1 }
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
        implicitHeight: body.implicitHeight + 24
        color: "transparent"

        HyprlandFocusGrab {
            windows: [popup]
            active: popup.visible
            onCleared: Popups.hide(popup)
        }

        Rectangle {
            anchors.fill: parent
            color: Theme.bg
            border.color: Theme.popupBorder
            border.width: Theme.popupBorderWidth
            radius: Theme.popupRadius

            ColumnLayout {
                id: body
                anchors.fill: parent
                anchors.margins: 12
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Label {
                        text: String.fromCodePoint(0xF011C)
                        font.pixelSize: Theme.fontSize + 8
                        color: Theme.batteryColor(root.level)
                    }
                    Label { text: "iPhone"; font.bold: true; Layout.fillWidth: true }
                    Label {
                        visible: root.level >= 0
                        text: root.level + "%"
                        font.pixelSize: Theme.fontSize + 4
                        color: Theme.batteryColor(root.level)
                    }
                }
                Rectangle {
                    visible: root.level >= 0
                    Layout.fillWidth: true
                    implicitHeight: 4
                    radius: 2
                    color: Theme.border
                    Rectangle {
                        width: parent.width * Math.max(0, root.level) / 100
                        height: parent.height
                        radius: 2
                        color: Theme.batteryColor(root.level)
                    }
                }
                Fact { label: "Messages"; good: root.messages; value: root.messages ? "Connected" : "Not connected" }
                Fact { label: "App notifications"; good: root.appNotifications; value: root.appNotifications ? "Connected" : "Not connected" }
                Fact { label: "Battery"; good: root.level >= 0; value: root.level < 0 ? "Unknown" : root.usb && root.usb.full ? "Full, on the cable" : root.charging ? "Charging" : root.usb ? "On the cable, not charging" : "On battery" }
                Fact { label: "Sound"; good: true; value: root.soundHere ? "On this PC" : "On the iPhone" }

                Entry {
                    label: "Open messages"
                    onActivated: { Popups.hide(popup); Quickshell.execDetached(["uwsm", "app", "--", "blueferry-quickshell"]) }
                }
                Entry { label: "Reconnect"; tone: Theme.dim; onActivated: root.reconnect() }
            }
        }
    }
}
