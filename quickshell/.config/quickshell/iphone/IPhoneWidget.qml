// The iPhone, through BlueFerry (blueferry.service: messages and contacts over classic Bluetooth, the apps'
// notifications and the battery over LE): an icon in the color of its battery in the bar while it is connected.
// On a USB cable to this PC the phone tells its battery and whether it charges (libimobiledevice, once trusted), Bluetooth or not.
// Click: the panel (battery, what is connected, the messages window, reconnect). The notifications
// themselves reach the bar's own server, which shows them under the app's name (notifications/Notifs.qml).
// The phone's sound stays on the phone until asked for (setSound(): here, in the media panel, `barch iphone sound pc`), and
// again once it leaves or this session ends: nothing brings it here by itself, whatever BlueFerry remembers.
// While it is here barch-iphone-sound.service (sound.sh) plays it on the default output.
// Any other phone has an icon of its own (OtherPhones.qml).
// See phone: BArch Control's page of everything the phone tells (center/PhonePage.qml).
// IPC "iphone" (barch iphone): status, reconnect, sound.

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
    readonly property bool iphone: connected || usb !== null
    property var others: null               // OtherPhones: knows this one's name and address, and holds the choice of the sound
    readonly property string address: others && others.ferry ? others.ferry.address : ""
    readonly property string phoneName: others && others.ferry ? others.ferry.name : usb && usb.name ? usb.name : "iPhone"
    readonly property int level: usb ? usb.level
        : connected && typeof info.phone_battery_level === "number" ? info.phone_battery_level : -1
    readonly property bool low: level >= 0 && level <= lowLevel
    readonly property bool messages: info.map === true
    readonly property bool appNotifications: info.ancs === true
    readonly property bool soundHere: info.phone_audio_route === "pc"

    implicitWidth: pill.implicitWidth
    implicitHeight: pill.implicitHeight
    visible: iphone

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
        command: ["sh", "-c", 'idevicepair validate >/dev/null 2>&1 && { echo "DeviceName: $(ideviceinfo -k DeviceName)"; exec ideviceinfo -q com.apple.mobile.battery; }']
        stdout: StdioCollector {
            onStreamFinished: {
                const v = {}
                for (const l of text.split("\n")) { const i = l.indexOf(": "); if (i > 0) v[l.slice(0, i)] = l.slice(i + 2) }
                const level = parseInt(v.BatteryCurrentCapacity)
                const before = root.usb
                root.usb = isNaN(level) || v.ExternalConnected !== "true" ? null
                    : { level: level, charging: v.BatteryIsCharging === "true", full: v.FullyCharged === "true", name: v.DeviceName || "" }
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
                if (root.others) root.others.soon()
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
            Quickshell.execDetached(["barch", "notify", root.phoneName + " battery at " + root.level + "%", "Time to charge it.", "--app", "iPhone"])
        root.warned = root.low || (root.warned && root.level < root.lowLevel + 10)
    }

    // ---- sound: at most once every 10 s, asked again after that while it stays here ----
    property real soundMoved: 0
    readonly property bool chosen: others !== null && address !== "" && others.chosen === address
    onConnectedChanged: if (!connected && chosen) others.release(address)
    readonly property bool soundMoving: soundMove.running
    function setSound(here) {
        if (soundMove.running || !connected) return false
        if (here && (!others || address === "")) return false
        // before the phone moves, so that nothing of the song is lost; the phone that was here takes its own back
        if (here) others.choose(address, phoneName)
        else if (others) others.release(address)
        soundMove.command = ["timeout", "20", "sh", "-c", soundMove.move, "sh", here ? "pc" : "phone"]
        soundMove.running = true
        return true
    }
    Process {
        id: soundMove
        // iOS pauses what plays when the output it plays on goes away: a song that was playing goes on
        readonly property string move: `playing() { blueferry media status --json 2>/dev/null | grep -q '"state": "playing"'; }
            playing && was=1
            blueferry audio "$1" || exit 1
            [ -n "$was" ] || exit 0
            for i in 1 2 3 4; do sleep 0.7; playing || { blueferry media play; break; }; done; true`
        onExited: (code, status) => {
            if (code !== 0) {
                Quickshell.execDetached(["barch", "notify", root.phoneName + ": the sound did not move", "It may be asleep or out of reach. Try again.", "--app", "iPhone"])
                if (root.chosen) root.others.release(root.address)
            }
            ask.running = true
        }
    }

    function checkSound() {
        if (!root.soundHere || root.chosen || soundMove.running || !root.others || !root.others.known || root.info.phone_audio_pending) return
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
        function sound(where: string): string {
            const to = where === "toggle" ? (root.soundHere ? "phone" : "pc") : where
            if (to !== "pc" && to !== "phone") return JSON.stringify({ ok: false, error: "pc, phone or toggle" })
            if (!root.setSound(to === "pc")) return JSON.stringify({ ok: false, error: root.connected ? "it is moving already" : "the iPhone is not connected" })
            return JSON.stringify(Object.assign(root.status(), { sound: to }))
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
        phone: "ios"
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
                    PhoneIcon { os: "ios"; size: Theme.fontSize + 13; tint: Theme.batteryColor(root.level) }
                    Label { text: root.phoneName; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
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
                Fact { label: "Sound"; good: true; value: root.soundHere ? "On this PC" : "On the phone" }

                Entry {
                    label: "See phone"
                    onActivated: { Popups.hide(popup); Quickshell.execDetached(["barch", "phone", "see"]) }
                }
                Entry {
                    label: "Open messages"
                    onActivated: { Popups.hide(popup); Quickshell.execDetached(["uwsm", "app", "--", "blueferry-quickshell"]) }
                }
                Entry {
                    label: root.soundMoving ? "Moving the sound…" : root.soundHere ? "Give the sound back to the phone" : "Play its sound on this PC"
                    onActivated: root.setSound(!root.soundHere)
                }
                Entry { label: "Reconnect"; tone: Theme.dim; onActivated: root.reconnect() }
            }
        }
    }
}
