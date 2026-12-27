// Pairing an iPhone (never an Android: BlueFerry would leave the iPhone for it) from the Bluetooth panel. A phone needs more than BlueZ's own pairing (two keys, classic and LE, the
// messages' and the notifications' services, BlueFerry's daemon told which phone it is), so the click on it runs
// BlueFerry's helper, without its window: `blueferry pairing-complete`, one JSON event a line, answered on stdin.
// It is the part of the panel that shows the code to confirm and what to turn on on the phone.

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Quickshell.Io
import "../theme"

ColumnLayout {
    id: root

    property string phoneName: ""
    property string address: ""              // the phone it is about
    property string code: ""                 // waiting for "is it the same on the phone?"
    property string message: ""
    property bool failed: false
    readonly property bool busy: helper.running

    visible: busy || message !== ""
    Layout.fillWidth: true
    spacing: 8

    function pair(device, adapterName) {
        if (busy) return
        phoneName = device.name
        address = device.address
        code = ""
        failed = false
        message = "Pairing with " + device.name + "… keep it unlocked, on its Bluetooth settings."
        helper.command = ["blueferry", "pairing-complete", device.address, "--interactive-agent", "--adapter", adapterName || "hci0"]
        helper.running = true
    }
    function answer(yes) {
        code = ""
        helper.write(yes ? "yes\n" : "no\n")
        message = yes ? "Accept it on the iPhone too, and what it asks next." : "Cancelling…"
    }
    function clear() { if (!busy) message = "" }

    function take(e) {
        if (e.event === "confirmation" && e.purpose === "bind") helper.write("yes\n")          // the click on the phone was the choice
        else if (e.event === "confirmation") {
            code = e.passkey || "------"
            message = "Is this the code on " + phoneName + "?"
        }
        else if (e.event === "display") message = "Code: " + e.passkey
        else if (e.event === "transports") message = "Paired. Messages: " + (e.map ? "connected" : "waiting")
            + "  ·  Notifications: " + (e.ancs ? "connected" : "waiting") + "\n" + steps
        else if (e.ok === true) message = e.ancs_ready ? "Paired: messages and notifications connected." : "Paired.\n" + steps
        else if (e.ok === false) {
            failed = true
            message = (e.error || "It did not pair") + "\nForget this PC on the iPhone (Settings > Bluetooth > ⓘ) and try again."
        }
    }
    readonly property string steps: "On the iPhone, Settings > Bluetooth > ⓘ beside this PC: turn on the notifications and the contacts."
        + " The switches may take a minute to show up."

    Process {
        id: helper
        stdinEnabled: true
        stdout: SplitParser {
            onRead: line => { try { root.take(JSON.parse(line)) } catch (e) {} }
        }
        onExited: (exitCode, exitStatus) => {
            root.code = ""
            if (exitCode === 0 || root.failed) return
            root.failed = true
            root.message = exitCode === 127 ? "BlueFerry is not installed (install.sh)." : "The pairing ended without an answer. Try again."
        }
    }

    Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: Theme.border }
    Text {
        visible: root.code !== ""
        Layout.alignment: Qt.AlignHCenter
        text: root.code
        color: Theme.fg
        font.family: Theme.monoFont
        font.pixelSize: Theme.fontSize + 12
        font.letterSpacing: 4
    }
    Text {
        Layout.fillWidth: true
        text: root.message
        wrapMode: Text.Wrap
        color: root.failed ? Theme.crit : Theme.fg
        font.family: Theme.font
        font.pixelSize: Theme.fontSize - 1
    }
    RowLayout {
        visible: root.code !== ""
        Layout.fillWidth: true
        spacing: 8
        Repeater {
            model: [{ label: "Yes, pair", yes: true }, { label: "Cancel", yes: false }]
            Rectangle {
                id: button
                required property var modelData
                Layout.fillWidth: true
                implicitHeight: 30
                radius: Theme.buttonRadius
                color: hover.containsMouse ? Theme.hover : "transparent"
                border.width: 1
                border.color: button.modelData.yes ? Theme.accent : Theme.border
                Text {
                    anchors.centerIn: parent
                    text: button.modelData.label
                    color: button.modelData.yes ? Theme.accent : Theme.fg
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSize - 1
                }
                MouseArea {
                    id: hover
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.answer(button.modelData.yes)
                }
            }
        }
    }
}
