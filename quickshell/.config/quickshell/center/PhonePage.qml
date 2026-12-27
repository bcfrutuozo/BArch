pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// the phone connected to this PC, an iPhone or an Android, by Bluetooth or on the cable (agent/phone.py, `barch phone info`):
// every field is always here, and one that did not come says what it takes. Read only, nothing is kept
Item {
    id: page
    property var phones: []
    property bool asked: false               // an answer came
    property bool asking: false
    property string error: ""
    property int current: 0
    property var shown: ({})                 // the private numbers unmasked, by key; masked again with the page
    readonly property var phone: phones[Math.min(current, phones.length - 1)] || null
    readonly property var groups: {
        const out = []
        for (const r of phone ? phone.rows : []) {
            if (!out.length || out[out.length - 1].name !== r.group) out.push({ name: r.group, rows: [] })
            out[out.length - 1].rows.push(r)
        }
        return out
    }
    readonly property var icons: ({ Phone: "\u{F011C}", Battery: "\u{F0079}", Line: "\u{F0BC5}", Storage: "\u{F02CA}", Network: "\u{F05A9}" })
    readonly property var hints: ({
        none: "Connected by Bluetooth, which carries only the basics. Connect the cable to see the rest.",
        trust: "The iPhone is on the cable but does not trust this PC yet: unlock it and tap Trust.",
        debug: "The cable tells what it can without USB debugging. The rest needs it turned on, in the phone\'s Developer options.",
        allow: "The cable tells what it can without USB debugging. The rest needs it allowed: unlock the phone and accept the question it shows.",
        refused: "The Android allowed this PC but closes every question. Finish its first setup, unlock it, turn off Settings › Security and privacy › Auto Blocker (Samsung), then connect the cable again.",
        tool: "This PC needs adb to read an Android: paru -S android-tools"
    })

    function ask() {
        if (asking) return
        asking = true
        Store.run([Store.barch, "--json", "phone", "info"], (out, err, code) => {
            asking = false
            const d = Store.json(out, null)
            error = d && d.ok ? "" : err.trim() || "the phone could not be read"
            if (d && d.ok) { phones = d.phones; asked = true }
        })
    }
    function trust() {
        Store.run([Store.barch, "--json", "phone", "trust"], out => {
            const d = Store.json(out, {})
            Store.say(d.ok ? "the iPhone trusts this PC" : d.text || "the iPhone did not answer", !d.ok)
            ask()
        })
    }
    function masked(v) { return "•".repeat(Math.max(4, v.length - 4)) + v.slice(-4) }
    function toggle(key) {
        const s = Object.assign({}, shown)
        s[key] = !s[key]
        shown = s
    }

    Component.onCompleted: ask()
    Timer { interval: 10000; running: Store.active; repeat: true; onTriggered: page.ask() }

    component Line: RowLayout {
        id: line
        required property var modelData
        readonly property bool here: modelData.value !== null
        readonly property bool hidden: here && modelData.private && !page.shown[modelData.key]
        Layout.fillWidth: true
        spacing: 12
        Text { Layout.preferredWidth: 150; text: line.modelData.label; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize }
        Rectangle {
            visible: typeof line.modelData.part === "number"
            Layout.preferredWidth: 90
            implicitHeight: 6; radius: 3; color: Ui.surface
            Rectangle {
                readonly property real part: line.modelData.part || 0
                width: parent.width * Math.max(0, Math.min(1, part)); height: parent.height; radius: 3
                color: line.modelData.key === "used" ? (part > 0.9 ? Ui.red : Ui.accent) : part <= 0.2 ? Ui.red : Ui.accent
            }
        }
        Text {
            Layout.fillWidth: true
            text: !line.here ? line.modelData.why : line.hidden ? page.masked(line.modelData.value) : line.modelData.value
            color: line.here ? Ui.text : Ui.subtext
            font.family: Ui.font; font.pixelSize: Ui.fontSize; font.italic: !line.here
            wrapMode: Text.Wrap
        }
        UiButton { visible: line.here && line.modelData.private; label: line.hidden ? "Show" : "Hide"; small: true; onClicked: page.toggle(line.modelData.key) }
    }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: parent.width
            spacing: 12

            Card {
                Layout.margins: 12; Layout.bottomMargin: 0
                title: page.phone ? page.phone.name : page.asked ? "No phone connected" : page.error ? "Phone" : "Reading…"
                subtitle: page.phone ? (page.hints[page.phone.state] || "On the cable: everything it tells is here.")
                        : page.error || (page.asked ? "Connect an iPhone or an Android by Bluetooth, or with the cable to see everything." : "")
                headerItems: [
                    Badge { visible: page.phone !== null; text: page.phone && page.phone.os === "ios" ? "iPhone" : "Android" },
                    Badge { visible: page.phone !== null && page.phone.bluetooth; text: "Bluetooth" },
                    Badge { visible: page.phone !== null && page.phone.cable; text: "cable"; tint: Ui.green },
                    UiButton { visible: page.phone !== null && page.phone.state === "trust"; label: "Ask again"; small: true; tooltip: "The iPhone shows the question"; onClicked: page.trust() }
                ]
                RowLayout {
                    visible: page.phones.length > 1
                    spacing: 6
                    Repeater {
                        model: page.phones
                        UiButton {
                            required property var modelData
                            required property int index
                            label: modelData.name; small: true
                            primary: page.phone === modelData
                            onClicked: { page.current = index; page.shown = ({}) }
                        }
                    }
                }
            }
            Repeater {
                model: page.groups
                Card {
                    id: group
                    required property var modelData
                    Layout.leftMargin: 12; Layout.rightMargin: 12
                    title: page.icons[modelData.name] + "  " + modelData.name
                    Repeater { model: group.modelData.rows; Line {} }
                }
            }
            Item { implicitHeight: 1 }
        }
    }
}
