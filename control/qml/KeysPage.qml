pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import BArch.Machine
import BArch.Ui

// what the mouse's side buttons, its wheel click and its DPI button do, everywhere or in one program. Pressing one selects it
ColumnLayout {
    id: page
    property string title: ""
    property string app: ""                  // the program on show; "": everywhere
    property string button: "thumb1"
    property string kind: ""                 // chosen in the editor, saved once it is valid; "": as saved
    property var down: ({})                  // pressed now
    property bool recording: false
    readonly property var side: ["thumb1", "thumb4", "thumb7", "thumb10", "thumb2", "thumb5", "thumb8", "thumb11", "thumb3", "thumb6", "thumb9", "thumb12"]
    readonly property var saved: { KeyBinds.revision; return KeyBinds.action(app, button) }
    readonly property string shownKind: kind !== "" ? kind : saved.do || (app === "" ? "none" : "base")
    spacing: 0

    function pick(b) {
        page.forceActiveFocus()              // a field being edited is saved where it belongs
        button = b
        kind = ""
    }
    function press(b, isDown) {
        const d = Object.assign({}, down)
        if (isDown) d[b] = true
        else delete d[b]
        down = d
        if (isDown && !recording) pick(b)
    }
    function show(a) {
        page.forceActiveFocus()
        app = a
        kind = ""
    }
    function save(action) {
        if (KeyBinds.set(app, button, action)) kind = ""
    }
    function preset(names) {
        for (let i = 0; i < 12; i++) KeyBinds.set(app, "thumb" + (i + 1), names.length ? { do: "keys", keys: names[i] } : {})
        kind = ""
    }

    Component.onCompleted: KeyBinds.listening = Lights.direct
    Component.onDestruction: KeyBinds.listening = false
    // the wheel reports only while it is bound: until then, its click on the page
    PointHandler {
        acceptedButtons: Qt.MiddleButton
        onActiveChanged: page.press("mouse3", active)
    }
    Connections {
        target: KeyBinds
        function onPressed(button, down) { page.press(button, down) }
        function onChanged() { if (page.app !== "" && KeyBinds.apps.indexOf(page.app) < 0) page.show("") }
    }

    component Note: Text {
        Layout.fillWidth: true
        color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2; wrapMode: Text.Wrap
    }
    component Label: Text { color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize; Layout.preferredWidth: 90 }

    // one of the keys
    component Tile: Rectangle {
        id: tile
        required property string key
        readonly property var own: { KeyBinds.revision; return KeyBinds.action(page.app, key) }
        readonly property bool inherited: page.app !== "" && !own.do
        readonly property var action: { KeyBinds.revision; return inherited ? KeyBinds.action("", key) : own }
        readonly property bool current: page.button === key
        Layout.fillWidth: true
        Layout.preferredWidth: 1
        implicitHeight: 52
        radius: Ui.radius
        color: page.down[key] ? Ui.accent : tm.containsMouse ? Ui.surface : Ui.sunken
        border.width: current ? 2 : 1
        border.color: current ? Ui.accent : Ui.surface
        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 7
            spacing: 0
            Text {
                Layout.fillWidth: true
                text: KeyBinds.name(tile.key); elide: Text.ElideRight
                color: page.down[tile.key] ? Ui.crust : Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 3
            }
            Text {
                Layout.fillWidth: true
                text: KeyBinds.describe(tile.action) || (tile.key === "mouse3" ? "Middle click" : "—"); elide: Text.ElideRight
                opacity: tile.inherited ? 0.55 : 1
                color: page.down[tile.key] ? Ui.crust : tile.action.do ? Ui.text : Ui.overlay; font.family: Ui.font; font.pixelSize: Ui.fontSize - 1
            }
        }
        MouseArea { id: tm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: page.pick(tile.key) }
        Tip { text: tile.inherited && tile.action.do ? "as everywhere: " + KeyBinds.describe(tile.action) : KeyBinds.describe(tile.action); when: tm.containsMouse }
    }

    // takes the keyboard while it records
    component Recorder: UiButton {
        id: rec
        property bool macro: false
        property var held: []
        property var steps: []
        property double last: 0
        signal keysDone(string keys)
        signal stepsDone(string steps)
        small: true
        icon: "󰑊"
        label: !activeFocus ? "Record" : macro ? "Stop" : "Press the keys…"
        primary: activeFocus
        function finish() {
            if (macro && steps.length) stepsDone(steps.join(" "))
            page.forceActiveFocus()
        }
        function step(sign, key) {
            const now = Date.now()
            if (last > 0 && now - last > 0) steps.push(Math.min(60000, Math.round(now - last)) + "ms")
            last = now
            steps.push(sign + key)
        }
        onClicked: activeFocus ? finish() : forceActiveFocus()
        onActiveFocusChanged: {
            page.recording = activeFocus
            held = []; steps = []; last = 0
        }
        Component.onDestruction: if (activeFocus) page.recording = false
        Keys.onPressed: e => {
            e.accepted = true
            if (e.isAutoRepeat) return
            const k = KeyBinds.keyOfScan(e.nativeScanCode)
            if (!k) return
            if (k === "ralt") held = held.filter(x => x !== "lctrl")          // AltGr comes with a Ctrl of its own
            if (macro) { step("+", k); return }
            if (KeyBinds.isModifier(k)) { held = held.concat([k]); return }
            const all = held.concat([k]).join("+")
            page.forceActiveFocus()
            keysDone(all)
        }
        Keys.onReleased: e => {
            e.accepted = true
            if (e.isAutoRepeat) return
            const k = KeyBinds.keyOfScan(e.nativeScanCode)
            if (!k) return
            if (macro) { if (steps.indexOf("+" + k) >= 0) step("-", k); return }
            if (held.indexOf(k) < 0) return
            const all = held.join("+")                                        // a modifier alone
            page.forceActiveFocus()
            keysDone(all)
        }
    }

    Text {
        Layout.fillWidth: true
        Layout.margins: 16; Layout.bottomMargin: 4
        text: page.title; color: Ui.text; font.family: Ui.font; font.pixelSize: Ui.fontSize + 6; font.bold: true
    }
    ScrollView {
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: availableWidth
        clip: true
        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
        ColumnLayout {
            width: parent.width
            spacing: 12

            // the battery as the lights service (Windows) or barch mouse (Linux) last read it
            Card {
                id: battery
                readonly property var m: Lights.mouse
                Layout.margins: 12; Layout.bottomMargin: 0
                title: "Scimitar battery"
                subtitle: battery.m.known ? (battery.m.link === "cable" ? "on its cable, charging (it tells its level only on the receiver)" : "through the receiver") + (battery.m.low ? ": plug its cable in" : "")
                    : battery.m.text === "not read lately" ? (Lights.direct ? "read by the lights service, which is not running" : "read by the bar's mouse widget (barch mouse status)")
                    : battery.m.text
                headerItems: Text {
                    visible: battery.m.known && battery.m.link !== "cable"          // on the cable it always says 100 %
                    text: battery.m.battery + "%"
                    color: battery.m.low ? Ui.red : Ui.text
                    font.family: Ui.font; font.pixelSize: Ui.fontSize + 8; font.bold: true
                }
                Rectangle {
                    visible: battery.m.known && battery.m.link !== "cable"
                    Layout.fillWidth: true
                    implicitHeight: 6
                    radius: 3
                    color: Ui.sunken
                    Rectangle {
                        width: parent.width * Math.max(0, Math.min(100, battery.m.battery)) / 100
                        height: parent.height
                        radius: 3
                        color: battery.m.low ? Ui.red : battery.m.battery <= 40 ? Ui.yellow : Ui.green
                    }
                }
            }
            Card {
                Layout.margins: 12; Layout.bottomMargin: 0
                visible: !Lights.direct
                title: "On Windows only, for now"
                subtitle: "On Linux the mouse keeps its own profile for now: the side buttons type their factory keys."
            }
            Card {
                Layout.margins: 12; Layout.bottomMargin: 0
                visible: Lights.direct && !(Lights.control && Lights.running)
                title: "The keys are not ours"
                subtitle: "The lights service plays the binds too: it takes the mouse out of its own profile, lights included."
                RowLayout {
                    UiButton {
                        label: Lights.control ? "Start" : "Control the lights and the mouse"; primary: true
                        onClicked: Lights.control ? Lights.startService() : Lights.setControl(true)
                    }
                }
            }
            Card {
                Layout.margins: 12; Layout.bottomMargin: 0
                visible: Lights.direct
                title: "Where"
                subtitle: page.app === "" ? "everywhere, where a program has nothing of its own" : "only while " + page.app + " is in front; a key left alone does what it does everywhere"
                Flow {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: [""].concat(KeyBinds.apps)
                        UiButton {
                            required property string modelData
                            label: modelData === "" ? "Everywhere" : modelData
                            primary: page.app === modelData
                            onClicked: page.show(modelData)
                        }
                    }
                    UiCombo {
                        id: programs
                        editable: true
                        implicitWidth: 240
                        value: ""
                        onActiveFocusChanged: if (activeFocus) fill()
                        Component.onCompleted: fill()
                        function fill() { entries = [{ label: "Add a program…", value: "" }].concat(KeyBinds.openPrograms().filter(x => KeyBinds.apps.indexOf(x) < 0).map(x => ({ label: x, value: x }))) }
                        onPicked: v => {
                            const added = v ? KeyBinds.addApp(String(v)) : ""
                            if (added) page.show(added)
                            fill()
                        }
                    }
                    UiButton {
                        id: remove
                        visible: page.app !== ""
                        danger: true
                        label: armed ? "Remove its binds?" : "Remove"
                        onClicked: { if (armed) { armed = false; KeyBinds.removeApp(page.app) } else { armed = true; disarm.restart() } }
                        Timer { id: disarm; interval: 3000; onTriggered: remove.armed = false }
                    }
                }
            }
            GridLayout {
                Layout.fillWidth: true
                Layout.margins: 12; Layout.topMargin: 0
                visible: Lights.direct
                columns: width > 900 ? 2 : 1
                columnSpacing: 12
                rowSpacing: 12

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    spacing: 12
                    Card {
                        title: "Mouse"
                        subtitle: "press a button to select it"
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            Tile { key: "mouse3" }
                            Tile { key: "dpiup" }
                        }
                        GridLayout {
                            Layout.fillWidth: true
                            Layout.topMargin: 6
                            columns: 4
                            columnSpacing: 6
                            rowSpacing: 6
                            Repeater {
                                model: page.side
                                Tile { required property string modelData; key: modelData }
                            }
                        }
                        RowLayout {
                            Layout.topMargin: 4
                            spacing: 6
                            Note { text: "Fill the twelve:" ; Layout.fillWidth: false }
                            UiButton { small: true; label: "1 … ="; tooltip: "the number row, as the mouse comes from the factory"; onClicked: page.preset(["1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "minus", "equal"]) }
                            UiButton { small: true; label: "F13 … F24"; tooltip: "keys no keyboard has: free to be bound in any program or game"; onClicked: page.preset(["f13", "f14", "f15", "f16", "f17", "f18", "f19", "f20", "f21", "f22", "f23", "f24"]) }
                            UiButton { small: true; label: "Numpad"; tooltip: "Num 1 … Num 9, Num 0, Num -, Num +"; onClicked: page.preset(["num1", "num2", "num3", "num4", "num5", "num6", "num7", "num8", "num9", "num0", "numminus", "numplus"]) }
                            UiButton { small: true; label: "Clear"; onClicked: page.preset([]) }
                        }
                    }
                }

                Card {
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    title: KeyBinds.name(page.button) + (page.app === "" ? "" : " in " + page.app)
                    subtitle: page.kind !== "" && page.kind !== page.saved.do ? "not saved yet" : KeyBinds.describe(page.saved)
                    RowLayout {
                        Layout.fillWidth: true
                        Label { text: "Does" }
                        UiCombo {
                            Layout.fillWidth: true
                            value: page.shownKind
                            entries: (page.app === "" ? [] : [{ label: "As everywhere", value: "base" }]).concat([
                                { label: page.app === "" && page.button === "mouse3" ? "Middle click" : "Nothing", value: "none" },
                                { label: "Key or shortcut", value: "keys" },
                                { label: "Macro", value: "macro" },
                                { label: "Text", value: "text" },
                                { label: "Open a program, file or site", value: "open" }])
                            onPicked: v => {
                                if (v === "base" || (v === "none" && page.app === "")) { page.kind = ""; page.save({}) }
                                else if (v === "none") page.save({ do: "none" })
                                else page.kind = v
                            }
                        }
                    }
                    // made again for each key, so a field never keeps what was written for another
                    Repeater {
                        model: [page.app + "|" + page.button + "|" + page.shownKind]
                        Loader {
                            required property string modelData
                            Layout.fillWidth: true
                            sourceComponent: ({ keys: keysC, macro: macroC, text: textC, open: openC })[page.shownKind] || null
                        }
                    }
                }
            }
        }
    }

    Component {
        id: keysC
        ColumnLayout {
            id: ke
            readonly property var parts: page.saved.do === "keys" ? page.saved.keys.split("+") : []
            readonly property var mods: ["lctrl", "lshift", "lalt", "lwin"]
            // the key is the last one that is not one of the toggles
            readonly property string main: parts.filter(p => mods.indexOf(p) < 0).slice(-1)[0] || (parts.length === 1 ? parts[0] : "")
            readonly property var on: parts.filter(p => p !== main)
            function put(mods, key) { if (key) page.save({ do: "keys", keys: mods.concat([key]).join("+") }) }
            spacing: 8
            RowLayout {
                spacing: 6
                Label { text: "With" }
                Repeater {
                    model: [["lctrl", "Ctrl"], ["lshift", "Shift"], ["lalt", "Alt"], ["lwin", "Win"]]
                    UiButton {
                        required property var modelData
                        readonly property bool held: ke.on.indexOf(modelData[0]) >= 0
                        small: true
                        label: modelData[1]
                        primary: held
                        enabledBtn: ke.main !== "" && ke.main !== modelData[0]
                        onClicked: ke.put(held ? ke.on.filter(x => x !== modelData[0]) : ke.on.concat([modelData[0]]), ke.main)
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Label { text: "Key" }
                UiCombo { Layout.fillWidth: true; entries: KeyBinds.keys; value: ke.main; onPicked: v => ke.put(ke.on.filter(x => x !== v), v) }
                Recorder { onKeysDone: k => page.save({ do: "keys", keys: k }) }
            }
            Note { text: "Held while the button is, and repeats like a key. What Windows keeps for itself (Win+L, Ctrl+Alt+Del) cannot be recorded; Print Screen, the media keys and the mouse are in the list." }
        }
    }
    Component {
        id: macroC
        ColumnLayout {
            id: ma
            readonly property var was: page.saved.do === "macro" ? page.saved : ({ steps: "", repeat: false })
            property bool repeat: was.repeat === true
            function put() {
                const a = { do: "macro", steps: steps.text.trim(), repeat: repeat }
                bad.text = steps.text.trim() === "" ? "" : KeyBinds.problem(a)
                if (steps.text.trim() !== "" && bad.text === "") page.save(a)
            }
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Label { text: "Steps" }
                UiField { id: steps; Layout.fillWidth: true; mono: true; bad: bad.text !== ""; placeholderText: "ctrl+c 150ms ctrl+v"; onCommitted: ma.put(); Component.onCompleted: { text = ma.was.steps; lastCommitted = text } }
                Recorder { macro: true; onStepsDone: s => { steps.text = s; ma.put() } }
            }
            Text { id: bad; Layout.fillWidth: true; visible: text !== ""; color: Ui.red; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2; wrapMode: Text.Wrap }
            RowLayout {
                spacing: 8
                Label { text: "Repeat" }
                UiSwitch { checked: ma.repeat; onToggled: v => { ma.repeat = v; ma.put() } }
                Note { text: "again and again while the button is held" }
            }
            Note { text: "Separated by spaces: a key or a shortcut taps it, 150ms waits, +w presses and -w lets go. Enter saves. Recording keeps the time between the keys." }
        }
    }
    Component {
        id: textC
        ColumnLayout {
            id: te
            readonly property string was: page.saved.do === "text" ? page.saved.text : ""
            property bool enter: was.endsWith("\n")
            function put() { if (words.text !== "") page.save({ do: "text", text: words.text + (enter ? "\n" : "") }) }
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                Label { text: "Text" }
                UiField { id: words; Layout.fillWidth: true; onCommitted: te.put(); Component.onCompleted: { text = te.was.replace(/\n$/, ""); lastCommitted = text } }
            }
            RowLayout {
                spacing: 8
                Label { text: "Then Enter" }
                UiSwitch { checked: te.enter; onToggled: v => { te.enter = v; te.put() } }
            }
            Note { text: "Not for passwords: it is kept as it is in ~/.config/barch/keys.json." }
        }
    }
    Component {
        id: openC
        ColumnLayout {
            id: op
            readonly property var was: page.saved.do === "open" ? page.saved : ({ target: "", args: "" })
            function put() { if (target.text.trim() !== "") page.save({ do: "open", target: target.text.trim(), args: args.text }) }
            spacing: 8
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Label { text: "What" }
                UiField { id: target; Layout.fillWidth: true; placeholderText: "a program, a file, a folder or https://…"; onCommitted: op.put(); Component.onCompleted: { text = op.was.target; lastCommitted = text } }
                UiButton { small: true; label: "Browse"; onClicked: dialog.open() }
                FileDialog { id: dialog; onAccepted: { target.text = KeyBinds.localPath(selectedFile); op.put() } }
            }
            RowLayout {
                Layout.fillWidth: true
                Label { text: "Arguments" }
                UiField { id: args; Layout.fillWidth: true; onCommitted: op.put(); Component.onCompleted: { text = op.was.args || ""; lastCommitted = text } }
            }
        }
    }
}
