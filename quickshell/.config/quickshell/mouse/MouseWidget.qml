// The Corsair Scimitar's battery in the bar while the mouse answers (through its receiver, or on its cable, charging),
// the same place and look as the gamepads. `barch mouse status --json` (agent/mouse.py: hidraw, read only, or what barch-lightsd read) every two
// minutes; it also writes ~/.local/state/barch/mouse.json, which BArch Control's Keys page shows. A notification at
// 20 % and at 10 %, each once per discharge (the rules of control/src/machine/mousestate.h, barch-inbox's on Windows).
// Left click: read it now.

pragma ComponentBehavior: Bound
import QtQuick
import Quickshell
import Quickshell.Io
import "../theme"

Item {
    id: root

    readonly property int lowLevel: 20
    readonly property int emptyLevel: 10
    readonly property int rearmLevel: 30          // charged past it, the warnings are given again

    property string link: "none"                  // receiver, cable, asleep, none
    property int battery: -1
    property int warned: 0                        // the warning given this discharge: 0, lowLevel, emptyLevel
    readonly property bool known: (link === "receiver" || link === "cable") && battery >= 0
    readonly property bool low: known && link === "receiver" && battery <= lowLevel

    implicitWidth: pill.implicitWidth
    implicitHeight: pill.implicitHeight
    visible: known

    function glyph() {
        if (root.link === "cable") return String.fromCodePoint(0xF140B)          // md-lightning_bolt: charging
        return String.fromCodePoint(0xF037D)                                    // md-mouse
    }

    // one discharge: lowLevel once, emptyLevel once, again only after the cable or a charge past rearmLevel
    function checkBattery() {
        if (!root.known) return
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
                root.link = s.link
                root.battery = s.battery
                root.checkBattery()
            }
        }
    }
    Timer {
        interval: 120000
        running: true
        repeat: true
        triggeredOnStart: true
        onTriggered: if (!reader.running) reader.running = true
    }

    Row {
        id: pill
        spacing: 5
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: root.glyph()
            color: root.low ? Theme.crit : Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontSize + 2
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.link !== "cable"          // on its cable the mouse always says 100 %
            text: root.battery + "%"
            color: root.low ? Theme.crit : Theme.fg
            font.family: Theme.font
            font.pixelSize: Theme.fontSize
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: if (!reader.running) reader.running = true
    }
}
