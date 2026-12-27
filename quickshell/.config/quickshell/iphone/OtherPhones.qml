// The phones that are not BlueFerry's iPhone (IPhoneWidget.qml): an Android, or another iPhone, by Bluetooth or on the cable.
// An icon each, in the color of its battery, with a panel of its own under the phone's name (agent/phone.py bar).
// It also holds which phone plays on this PC: one at most, always picked by hand (sound.sh). A phone that opens its
// sound here by itself, as an Android does when it connects, has it closed: it goes on playing on the phone.
// IPC "phones": status, sound <name or address>|phone.

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Bluetooth
import Quickshell.Hyprland
import Quickshell.Io
import "../theme"

Row {
    id: root

    readonly property Item island: {
        let p = root.parent
        while (p && p.radius === undefined) p = p.parent
        return p || root
    }

    property var iphone: null               // IPhoneWidget
    property var phones: []                 // every phone here
    readonly property var ferry: phones.find(p => p.ferry) || null
    readonly property var list: phones.filter(p => !p.ferry)
    spacing: 8
    visible: list.length > 0

    // ---- who is here: asked when a phone comes or goes, and once a minute ----
    readonly property string here: Bluetooth.devices.values.filter(d => d.connected && d.icon === "phone").map(d => d.address).sort().join(" ")
    onHereChanged: soon()
    function soon() { ask.running = true; later.restart() }
    Timer { id: later; interval: 3500; onTriggered: ask.running = true }          // its battery and its sound come a little after
    Timer { interval: 60000; running: true; repeat: true; onTriggered: if (root.phones.length) ask.running = true }
    function script(name) { return ["sh", "-c", 'r=$(readlink -f "$1") && shift && exec ' + name, "sh", Quickshell.shellDir] }
    Process {
        id: ask
        running: true
        command: root.script('python3 "$r/../../../agent/phone.py" bar')
        stdout: StdioCollector {
            onStreamFinished: {
                let d = {}
                try { d = JSON.parse(text) } catch (e) {}
                if (!d.ok) return
                if (JSON.stringify(d.phones) !== JSON.stringify(root.phones)) root.phones = d.phones
                root.settle()
            }
        }
    }

    // its song and buttons in the media panel, as a player like the others: up while one is on Bluetooth
    Process {
        id: player
        running: root.list.some(p => p.bluetooth) && !playerAgain.running
        command: root.script('python3 "$r/../../../agent/phone_player.py"')
        onExited: playerAgain.start()
    }
    Timer { id: playerAgain; interval: 5000 }

    // ---- the sound ----
    property string chosen: ""              // the address of the phone that plays here, "": none
    property bool known: false              // the choice of before a reload of the bar was read
    property string moving: ""
    FileView {
        path: Quickshell.env("XDG_RUNTIME_DIR") + "/barch-phone-sound"
        printErrors: false
        onLoaded: { root.chosen = text().split("\n")[0]; root.known = true }
        onLoadFailed: root.known = true
    }
    function byAddress(a) { return phones.find(p => p.address === a) || null }
    // this one, and only this one
    function choose(address, name) {
        const before = chosen
        chosen = address
        Quickshell.execDetached(script('"$r/iphone/sound.sh" "$@"').concat("choose", address, name))
        if (before && before !== address) giveBack(before)
    }
    function release(address) {
        if (chosen !== address) return
        chosen = ""
        Quickshell.execDetached(script('"$r/iphone/sound.sh" "$@"').concat("release", address))
    }
    property double gave: 0                 // when: giving it back takes some seconds, and is not to be done twice at once
    function giveBack(address) {
        gave = Date.now()
        const p = byAddress(address)
        if (p && p.ferry) iphone.setSound(false)
        else if (p) Quickshell.execDetached(script('python3 "$r/../../../agent/phone.py" "$@"').concat("sound", address, "off"))
    }
    function setSound(address, on) {
        const p = byAddress(address)
        if (!p || !p.bluetooth || moving) return false
        if (p.ferry) return iphone.setSound(on)
        if (!on) { release(address); giveBack(address); later.restart(); return true }
        choose(address, p.name)
        moving = address
        open.command = script('python3 "$r/../../../agent/phone.py" "$@"').concat("sound", address, "on")
        open.running = true
        return true
    }
    Process {
        id: open
        onExited: code => {
            const p = root.byAddress(root.moving)
            if (code !== 0) {
                root.release(root.moving)
                Quickshell.execDetached(["barch", "notify", (p ? p.name : "The phone") + ": the sound did not move", "It may be asleep or out of reach. Try again.", "--app", "Phone"])
            }
            root.moving = ""
            later.restart()
        }
    }
    // a phone that left lost its turn; one that opened its sound by itself has it closed
    function settle() {
        if (!known || moving || Date.now() - gave < 12000) return
        if (chosen && !byAddress(chosen) && !(iphone && iphone.soundMoving)) release(chosen)
        for (const p of list) if (p.bluetooth && p.address !== chosen && p.sound) giveBack(p.address)
    }

    IpcHandler {
        target: "phones"
        function status(): string { return JSON.stringify({ ok: true, phones: root.phones, sound: root.chosen }) }
        function sound(which: string): string {
            if (which === "phone") {
                if (root.chosen) root.setSound(root.chosen, false)
                return JSON.stringify({ ok: true, sound: "" })
            }
            const p = root.phones.find(x => x.address === which || x.name === which)
            if (!p) return JSON.stringify({ ok: false, error: "no such phone: " + root.phones.map(x => x.name).join(", ") })
            return JSON.stringify(root.setSound(p.address, true) ? { ok: true, sound: p.address } : { ok: false, error: "it is moving already, or not on Bluetooth" })
        }
    }

    component Label: Text {
        color: Theme.fg
        font.family: Theme.font
        font.pixelSize: Theme.fontSize
    }
    component Entry: Rectangle {
        id: entry
        property string label: ""
        signal activated()
        Layout.fillWidth: true
        implicitHeight: 30
        radius: 6
        color: hover.containsMouse ? Theme.border : "transparent"
        Label { anchors.verticalCenter: parent.verticalCenter; anchors.left: parent.left; anchors.leftMargin: 8; text: entry.label }
        MouseArea { id: hover; anchors.fill: parent; hoverEnabled: true; onClicked: entry.activated() }
    }
    component Fact: RowLayout {
        id: fact
        property string label: ""
        property string value: ""
        Layout.fillWidth: true
        Label { text: fact.label; color: Theme.dim; font.pixelSize: Theme.fontSize - 1; Layout.fillWidth: true }
        Label { text: fact.value; font.pixelSize: Theme.fontSize - 1 }
    }

    Repeater {
        // by id, so that a new battery level does not make the icon (and an open panel) again
        model: ScriptModel { values: root.list.map(p => p.id) }

        Item {
            id: one
            required property string modelData
            property var phone: ({ name: "Phone", level: -1 })
            readonly property var now: root.list.find(p => p.id === modelData) || null
            onNowChanged: if (now) phone = now
            Component.onCompleted: if (now) phone = now
            readonly property bool here: !!phone.address && root.chosen === phone.address
            property bool warned: false
            onPhoneChanged: {
                const low = phone.level >= 0 && phone.level <= (phone.about ? 5 : 20)          // in fifths, 20 may be 39
                if (low && !phone.charging && !warned)
                    Quickshell.execDetached(["barch", "notify", phone.name + (phone.about ? " battery almost empty" : " battery at " + phone.level + "%"), "Time to charge it.", "--app", "Phone"])
                warned = low || (warned && phone.level < 30)
            }
            implicitWidth: pill.implicitWidth
            implicitHeight: pill.implicitHeight

            BatteryIcon {
                id: pill
                phone: one.phone.os === "ios" ? "ios" : "android"
                level: one.phone.level
                charging: one.phone.charging === true
            }
            MouseArea { anchors.fill: parent; onClicked: { ask.running = true; Popups.toggle(popup) } }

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
                            PhoneIcon { os: pill.phone; size: Theme.fontSize + 13; tint: Theme.batteryColor(one.phone.level) }
                            Label { text: one.phone.name; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
                            Label { visible: one.phone.level >= 0; text: (one.phone.about ? "~" : "") + one.phone.level + "%"; font.pixelSize: Theme.fontSize + 4; color: Theme.batteryColor(one.phone.level) }
                        }
                        Fact { label: "Connected by"; value: [one.phone.bluetooth ? "Bluetooth" : "", one.phone.cable ? "cable" : ""].filter(x => x).join(" and ") }
                        Fact { label: "Battery"; value: one.phone.level < 0 ? "Unknown" : one.phone.about ? "In fifths, by Bluetooth" : one.phone.charging ? "Charging" : "On battery" }
                        Fact { visible: one.phone.bluetooth === true; label: "Sound"; value: one.here ? "On this PC" : "On the phone" }
                        Entry { label: "See phone"; onActivated: { Popups.hide(popup); Quickshell.execDetached(["barch", "phone", "see"]) } }
                        Entry {
                            visible: one.phone.bluetooth === true
                            label: root.moving === one.phone.address && root.moving ? "Moving the sound…" : one.here ? "Give the sound back to the phone" : "Play its sound on this PC"
                            onActivated: root.setSound(one.phone.address, !one.here)
                        }
                    }
                }
            }
        }
    }
}
