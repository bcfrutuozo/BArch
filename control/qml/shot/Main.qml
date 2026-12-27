pragma ComponentBehavior: Bound
// The window of BArch Shot (src/shot/main.cpp): a capture to draw on, or the ones already taken
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

Window {
    id: win
    property string where: ""
    property bool past: where === ""          // the captures taken before
    readonly property string name: board.path.split("/").pop()
    readonly property bool ready: past ? true : board.ready || board.failed
    readonly property bool mine: board.path.startsWith(shots.folder + "/")
    readonly property bool free: !writing.visible && !sure.opened && !phone.opened && !menu.opened
    title: past || name === "" ? "BArch Shot" : name + " - BArch Shot"
    width: 1300; height: 860
    minimumWidth: 720; minimumHeight: 420
    visible: true
    color: Ui.base

    function summon(to) { if (visibility === Window.Minimized || !visible) showNormal(); raise(); requestActivate(); if (to) openFile(to) }
    function leave(then) { if (board.dirty) sure.ask("Leave without keeping it?", "What was drawn on “" + name + "” was not copied nor saved.", "Leave it", then); else then() }
    function openFile(path) { leave(() => { if (board.path === path) board.path = ""; board.path = path; past = false; board.forceActiveFocus() }) }
    function say(text, bad) { toast.say(text, bad) }
    function take(mode, delay) { leave(() => { win.hide(); wait.start(); wait.mode = mode; wait.delay = delay || 0 }) }
    Timer { id: wait; property string mode; property int delay; interval: 350; onTriggered: shots.take(mode, delay, (path, error) => { win.show(); if (path !== "") { board.path = path; win.past = false } if (error) win.say(error, true); win.summon("") }) }
    function paste() { leave(() => shots.paste((path, error) => { if (path !== "") { board.path = path; past = false; board.forceActiveFocus() } else say(error, true) })) }
    function pin() { if (board.ready) board.saveTemp(path => shots.pin(path)) }
    function save() { if (mine) board.save(""); else saveAs() }
    function saveAs() {
        const dot = name.lastIndexOf(".")
        Sys.pick({ kind: "save", title: "Save the picture", folder: board.path.slice(0, board.path.lastIndexOf("/")) || "/", name: name.slice(0, dot) + (mine ? "" : " (drawn on)") + ".png" }, paths => { if (paths.length) board.save(paths[0]) })
    }
    property bool done: false
    onClosing: e => { if (board.dirty && !done) { e.accepted = false; leave(() => { win.done = true; win.close() }) } }
    Component.onCompleted: { board.color = Keep.get("color", "#ff3b4e"); board.stroke = Keep.get("stroke", 4); board.tool = Keep.get("tool", "arrow"); if (where !== "") board.path = where; shots.look(); board.forceActiveFocus() }

    Shots { id: shots; onTold: (text, bad) => win.say(text, bad) }
    readonly property var tools: [["", "\u{F01C0}", "Select and move", "V"], ["arrow", "\u{F005C}", "Arrow", "A"], ["line", "\u{F0374}", "Line", "L"], ["rect", "\u{F0E5F}", "Rectangle", "R"], ["ellipse", "\u{F0766}", "Ellipse", "O"], ["pen", "\u{F03EB}", "Pen", "P"], ["marker", "\u{F0652}", "Highlighter", "H"], ["text", "\u{F0284}", "Text", "T"], ["step", "\u{F0CA1}", "Numbered steps", "N"], ["hide", "\u{F00B5}", "Pixelate", "B"], ["box", "\u{F0764}", "Cover with a color", "X"], ["lens", "\u{F034B}", "Magnifier: from what it looks at to where it goes", "M"], ["light", "\u{F04C8}", "Spotlight: the rest goes dark", "S"], ["ruler", "\u{F046D}", "Ruler, in pixels", "U"], ["pick", "\u{F020A}", "Take a color: its code is copied", "I"], ["crop", "\u{F019E}", "Crop", "C"]]
    readonly property var colors: ["#ff3b4e", "#ff9f1c", "#ffe14d", "#2ec27e", "#3584e4", "#b07cff", "#ffffff", "#000000"]
    function use(tool) { board.tool = tool; if (tool !== "crop" && tool !== "pick") Keep.set("tool", tool); board.forceActiveFocus() }
    function paint(c) { board.color = c; Keep.set("color", c); board.forceActiveFocus() }

    Instantiator {
        model: win.tools
        delegate: Shortcut { required property var modelData; sequences: [modelData[3]]; enabled: win.free && !win.past; onActivated: win.use(modelData[0]) }
    }
    Instantiator {
        model: win.colors
        delegate: Shortcut { required property string modelData; required property int index; sequences: [String(index + 1)]; enabled: win.free && !win.past; onActivated: win.paint(modelData) }
    }
    Shortcut { sequences: ["Ctrl+C"]; enabled: win.free && !win.past; onActivated: board.copy() }
    Shortcut { sequences: ["Return", "Enter"]; enabled: win.free && !win.past; onActivated: { if (board.crop.width > 0) board.applyCrop(); else { board.copy(); win.close() } } }
    Shortcut { sequences: ["Ctrl+S"]; enabled: win.free && !win.past; onActivated: win.save() }
    Shortcut { sequences: ["Ctrl+Shift+S"]; enabled: win.free && !win.past; onActivated: win.saveAs() }
    Shortcut { sequences: ["Ctrl+Z"]; enabled: win.free && !win.past; onActivated: board.undo() }
    Shortcut { sequences: ["Ctrl+Y", "Ctrl+Shift+Z"]; enabled: win.free && !win.past; onActivated: board.redo() }
    Shortcut { sequences: ["Delete", "Backspace"]; enabled: win.free && !win.past; onActivated: board.remove() }
    Shortcut { sequences: ["F"]; enabled: win.free && !win.past; onActivated: win.pin() }
    Shortcut { sequences: ["Ctrl+D"]; enabled: win.free && board.any; onActivated: board.twin() }
    Shortcut { sequences: ["Ctrl+V"]; enabled: win.free; onActivated: win.paste() }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="]; enabled: win.free && !win.past; onActivated: board.nearer(1.25) }
    Shortcut { sequences: ["Ctrl+-"]; enabled: win.free && !win.past; onActivated: board.nearer(0.8) }
    Shortcut { sequences: ["Ctrl+0"]; enabled: win.free && !win.past; onActivated: board.setZoom(0) }
    Shortcut { sequences: ["Ctrl+1"]; enabled: win.free && !win.past; onActivated: board.setZoom(1) }
    Shortcut { sequences: ["Left"]; enabled: win.free && board.any; onActivated: board.nudge(-1, 0) }
    Shortcut { sequences: ["Right"]; enabled: win.free && board.any; onActivated: board.nudge(1, 0) }
    Shortcut { sequences: ["Up"]; enabled: win.free && board.any; onActivated: board.nudge(0, -1) }
    Shortcut { sequences: ["Down"]; enabled: win.free && board.any; onActivated: board.nudge(0, 1) }
    Shortcut { sequences: ["Ctrl+N"]; enabled: win.free; onActivated: win.take("region") }
    Shortcut { sequences: ["Ctrl+H"]; enabled: win.free; onActivated: win.showPast() }
    Shortcut { sequences: ["Escape"]; enabled: win.free; onActivated: { if (win.past && board.ready) win.past = false; else if (board.crop.width > 0 || board.any) board.cancel(); else if (board.tool === "crop") win.use("arrow"); else win.close() } }
    function showPast() { if (past) { if (board.ready) past = false } else { shots.look(); past = true } }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0
        Rectangle {
            Layout.fillWidth: true; implicitHeight: 46
            color: Ui.sunken
            RowLayout {
                anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                spacing: 4
                UiButton { icon: "\u{F0100}"; label: "New"; tooltip: "Drag an area or click a window (Ctrl+N)"; onClicked: win.take("region") }
                Tool { id: more; icon: "\u{F0140}"; hint: "Other ways to take one"; onHit: menu.openAt(more.x, 44, [{ label: "An area or a window", icon: "\u{F019E}", keys: "Ctrl+N", run: () => win.take("region") }, { label: "The whole screen", icon: "\u{F0379}", run: () => win.take("screen") }, { line: true }, { label: "The picture that was copied", icon: "\u{F0192}", keys: "Ctrl+V", run: () => win.paste() }, { line: true }, { label: "An area, in 3 seconds", icon: "\u{F051B}", run: () => win.take("region", 3) }, { label: "The whole screen, in 3 seconds", icon: "\u{F051B}", run: () => win.take("screen", 3) }, { label: "The whole screen, in 10 seconds", icon: "\u{F051B}", run: () => win.take("screen", 10) }]) }
                Tool { icon: "\u{F02DA}"; hint: "The ones before (Ctrl+H)"; on: win.past; onHit: win.showPast() }
                Txt { Layout.leftMargin: 6; Layout.fillWidth: true; text: win.past ? shots.list.length + (shots.list.length === 1 ? " capture" : " captures") : win.name; font.bold: true; elide: Text.ElideMiddle }
                Txt { visible: !win.past && board.ready; text: board.pictureSize.width + " × " + board.pictureSize.height; color: Ui.subtext; font.pixelSize: 12 }
                UiButton { id: near; visible: !win.past && board.ready; small: true; label: Math.round(board.zoom * 100) + "%"; tooltip: "Ctrl+wheel goes nearer; the middle button drags"; onClicked: menu.openAt(near.x, 44, [{ label: "All of it", keys: "Ctrl+0", run: () => board.setZoom(0) }, { label: "Its own size", keys: "Ctrl+1", run: () => board.setZoom(1) }, { label: "Four times", run: () => board.setZoom(4) }, { line: true }, { label: "Nearer", keys: "Ctrl++", run: () => board.nearer(1.25) }, { label: "Farther", keys: "Ctrl+-", run: () => board.nearer(0.8) }]) }
                RowLayout {
                    visible: !win.past
                    spacing: 4
                    Tool { icon: "\u{F054C}"; hint: "Undo (Ctrl+Z)"; off: !board.canUndo; onHit: board.undo() }
                    Tool { icon: "\u{F044E}"; hint: "Redo (Ctrl+Y)"; off: !board.canRedo; onHit: board.redo() }
                    Tool { icon: "\u{F113A}"; hint: "Copy the text in it"; off: !board.ready; onHit: board.readText() }
                    Tool { icon: "\u{F0432}"; hint: "Read the QR code in it"; off: !board.ready; onHit: board.readCode() }
                    Tool { icon: "\u{F0E49}"; hint: "A colored edge around it, when it is copied or saved"; on: board.frame; off: !board.ready; onHit: { board.frame = !board.frame; win.say(board.frame ? "It goes out with an edge around it" : "It goes out as it is") } }
                    Tool { icon: "\u{F0403}"; hint: "Keep it on the screen, over the other windows (F)"; off: !board.ready; onHit: win.pin() }
                    Tool { icon: "\u{F011C}"; hint: "Send to the iPhone"; off: !board.ready; onHit: board.saveTemp(path => phone.send([path])) }
                    UiButton { icon: "\u{F0193}"; label: "Save"; enabledBtn: board.ready; tooltip: "Ctrl+S"; onClicked: win.save() }
                    UiButton { icon: "\u{F018F}"; label: "Copy"; primary: true; enabledBtn: board.ready; tooltip: "Ctrl+C; Enter copies and closes"; onClicked: board.copy() }
                }
            }
            Line { anchors.bottom: parent.bottom; width: parent.width }
        }
        Item {
            Layout.fillWidth: true; Layout.fillHeight: true
            Board {
                id: board
                anchors { fill: parent; bottomMargin: 58 }
                visible: !win.past
                focus: true
                onTold: (text, bad) => win.say(text, bad)
                onAskText: (x, y, height, text) => writing.start(x, y, height, text)
                onGeometry: if (writing.visible) writing.end(true)
                onPicked: c => { win.say(String(c).toUpperCase() + " copied", false); board.color = c }
                onSaved: path => { shots.look(); if (path !== board.path) board.path = path }
            }
            DropArea { anchors.fill: parent; onDropped: d => { if (d.hasUrls) win.openFile(decodeURIComponent(String(d.urls[0]).replace(/^file:\/\//, ""))) } }
            TextEdit {          // over the picture, the size it will have
                id: writing
                visible: false
                color: board.color
                font.family: "Noto Sans"; font.bold: true
                selectByMouse: true
                function start(px, py, size, was) { x = px; y = py; font.pixelSize = Math.max(8, size); text = was; visible = true; forceActiveFocus(); selectAll() }
                function end(keep) { if (!visible) return; visible = false; if (keep) board.addText(text); else board.cancel(); board.forceActiveFocus() }
                onActiveFocusChanged: if (!activeFocus) end(true)
                Keys.onEscapePressed: end(false)
                Keys.onReturnPressed: e => { if (e.modifiers & Qt.ShiftModifier) e.accepted = false; else end(true) }
                Rectangle { anchors { fill: parent; margins: -5 } z: -1; color: Qt.rgba(0, 0, 0, 0.35); border.width: 1; border.color: Ui.accent; radius: 4 }
                width: Math.max(40, implicitWidth)
            }
            Txt { anchors.centerIn: parent; visible: !win.past && board.failed; text: "This picture could not be opened"; color: Ui.subtext }
            Rectangle {          // what to draw with
                visible: !win.past
                anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 10 }
                width: tray.implicitWidth + 20; height: 44; radius: 12
                color: Ui.raised; border.width: 1; border.color: Ui.surface
                Row {
                    id: tray
                    anchors.centerIn: parent
                    spacing: 3
                    Repeater {
                        model: win.tools
                        Tool { required property var modelData; icon: modelData[1]; hint: modelData[2] + " (" + modelData[3] + ")"; on: board.tool === modelData[0]; onHit: win.use(modelData[0]) }
                    }
                    Item { width: 10; height: 1 }
                    Repeater {
                        model: win.colors
                        Rectangle {
                            id: dot
                            required property string modelData
                            required property int index
                            anchors.verticalCenter: parent?.verticalCenter
                            width: 22; height: 22; radius: 11
                            color: modelData
                            border.width: Qt.colorEqual(board.color, modelData) ? 3 : 1; border.color: Qt.colorEqual(board.color, modelData) ? Ui.accent : Ui.surface
                            MouseArea { id: dotOver; anchors.fill: parent; hoverEnabled: true; onClicked: win.paint(dot.modelData) }
                            Tip { text: "Color " + (dot.index + 1); when: dotOver.containsMouse }
                        }
                    }
                    Item { width: 10; height: 1 }
                    UiSlider { width: 90; anchors.verticalCenter: parent.verticalCenter; from: 1; to: 12; step: 1; value: board.stroke; onMoved: v => board.stroke = v; onReleased: v => { board.stroke = v; Keep.set("stroke", v); board.forceActiveFocus() } }
                    UiButton { visible: board.crop.width > 0; anchors.verticalCenter: parent.verticalCenter; primary: true; label: "Crop to it"; onClicked: board.applyCrop() }
                }
            }
            GridView {          // the ones before
                id: grid
                visible: win.past
                anchors { fill: parent; margins: 16 }
                clip: true
                model: shots.list
                cellWidth: width / Math.max(1, Math.floor(width / 240)); cellHeight: 190
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: Bar {}
                delegate: Item {
                    id: cell
                    required property string modelData
                    width: grid.cellWidth; height: grid.cellHeight
                    Rectangle {
                        anchors { fill: parent; margins: 6 }
                        radius: Ui.cardRadius
                        color: over.hovered ? Ui.surface : Ui.raised
                        HoverHandler { id: over }
                        TapHandler { onTapped: win.openFile(cell.modelData) }
                        Image { anchors { fill: parent; margins: 8; bottomMargin: 32 } asynchronous: true; fillMode: Image.PreserveAspectFit; sourceSize: Qt.size(400, 280); source: "image://thumb/" + encodeURIComponent(cell.modelData) }
                        Txt { anchors { left: parent.left; leftMargin: 10; bottom: parent.bottom; bottomMargin: 8 } text: shots.when(cell.modelData); font.pixelSize: 12; color: Ui.subtext }
                        Row {
                            visible: over.hovered
                            anchors { right: parent.right; bottom: parent.bottom; margins: 3 }
                            Tool { icon: "\u{F0403}"; hint: "Keep it on the screen"; onHit: shots.pin(cell.modelData) }
                            Tool { icon: "\u{F011C}"; hint: "Send to the iPhone"; onHit: phone.send([cell.modelData]) }
                            Tool { icon: "\u{F0770}"; hint: "Show in its folder"; onHit: Sys.show(cell.modelData) }
                            Tool { icon: "\u{F01B4}"; hint: "Move to the trash"; onHit: shots.throwAway(cell.modelData) }
                        }
                    }
                }
            }
            Column {
                visible: win.past && shots.list.length === 0
                anchors.centerIn: parent
                spacing: 14
                Glyph { anchors.horizontalCenter: parent.horizontalCenter; text: "\u{F0100}"; font.pixelSize: 54 }
                Txt { anchors.horizontalCenter: parent.horizontalCenter; text: "No captures yet"; color: Ui.subtext }
                UiButton { anchors.horizontalCenter: parent.horizontalCenter; label: "Take one"; primary: true; onClicked: win.take("region") }
            }
        }
    }
    Item {
        id: root
        anchors.fill: parent
        Toast { id: toast; lift: 70 }
        Pop { id: menu }
        Sure { id: sure }
        Phone { id: phone }
    }
}
