pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// the foot of the window while it is another program's file dialog (src/files/pick.h)
Rectangle {
    id: bar
    property Folder folder: null
    property bool shut: false          // where nothing is picked: an archive, the trash
    readonly property var ask: Pick.ask
    readonly property bool saving: ask.kind === "save"
    readonly property bool folders: ask.kind === "files" || ask.directory === true
    readonly property var filters: ask.filters || []
    property int filter: filters.length ? Math.max(0, ask.filter) : -1
    property var choices: (ask.choices || []).reduce((all, c) => { all[c.id] = c.value !== "" ? c.value : c.options.length ? c.options[0][0] : "false"; return all }, {})
    readonly property var only: folders ? ["inode/directory"] : filter >= 0 ? filters[filter].only : []
    readonly property var picked: folder ? folder.selection : []
    readonly property bool fits: folder !== null && !shut && (saving ? name.text.trim() !== "" : ask.kind === "files" || folders ? ask.multiple === true || picked.length < 2 : picked.length === 1 || (picked.length > 1 && ask.multiple === true))
    readonly property bool typing: name.activeFocus
    readonly property bool asking: sure.opened
    signal go(string path)
    signal say(string text, bool bad)
    signal done()
    signal back()          // the keyboard to the files

    function start() { if (!saving) return; const dot = name.text.lastIndexOf("."); name.forceActiveFocus(); name.select(0, dot > 0 ? dot : name.text.length) }
    function send(paths) { Pick.answer(paths, filter, choices); done() }
    // a file's row was opened, or the button was hit
    function open(f) { if (shut) return; if (f.dir) go(f.path); else if (saving) { name.text = f.name; accept() } else if (!folders) send([f.path]) }
    function accept() {
        if (!fits) return
        if (saving) { save(name.text.trim()); return }
        const l = Array.from(picked)
        if (ask.kind === "files") { Pick.into(l.length === 1 ? l[0] : folder.path, choices); done() }
        else if (folders) send(l.length ? l : [folder.path])
        else if (l.length === 1 && folder.at(folder.current).dir) go(l[0])
        else send(l)
    }
    function save(text) {
        const path = text.startsWith("/") || text.startsWith("~") ? Places.typed(text, folder.path) : folder.path.replace(/\/$/, "") + "/" + text
        Pick.look(path, there => {
            if (there.kind === "dir") { go(path); name.text = ask.name || ""; start(); return }
            if (!there.parent) { say("There is no folder " + path.slice(0, path.lastIndexOf("/")), true); return }
            if (!there.writable) { say("Nothing can be written there", true); return }
            if (there.kind === "file") { sure.path = path; sure.open(); swap.forceActiveFocus() } else send([path])
        })
    }
    Connections { target: bar.folder; function onSelectionChanged() { if (!bar.saving || bar.picked.length !== 1) return; const f = bar.folder.at(bar.folder.current); if (f.name && !f.dir) name.text = f.name } }

    color: Ui.raised
    implicitHeight: lines.implicitHeight + 24
    Rectangle { width: parent.width; height: 1; color: Ui.surface }
    ColumnLayout {
        id: lines
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; leftMargin: 16; rightMargin: 16 }
        spacing: 10
        Flow {
            visible: (bar.ask.choices || []).length > 0
            Layout.fillWidth: true
            spacing: 18
            Repeater {
                model: bar.ask.choices || []
                Row {
                    id: choice
                    required property var modelData
                    function set(v) { const all = Object.assign({}, bar.choices); all[modelData.id] = v; bar.choices = all }
                    spacing: 8
                    UiSwitch { visible: choice.modelData.options.length === 0; anchors.verticalCenter: parent.verticalCenter; checked: bar.choices[choice.modelData.id] === "true"; onToggled: v => choice.set(v ? "true" : "false") }
                    Txt { anchors.verticalCenter: parent.verticalCenter; text: choice.modelData.label.replace(/_/g, "") }
                    UiCombo { visible: choice.modelData.options.length > 0; entries: choice.modelData.options.map(o => ({ value: o[0], label: o[1] })); value: bar.choices[choice.modelData.id]; onPicked: v => choice.set(v) }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Txt { visible: bar.saving; text: "Name"; color: Ui.subtext }
            UiField {
                id: name
                visible: bar.saving
                Layout.fillWidth: true; implicitHeight: 34
                text: bar.ask.name || ""
                Keys.onReturnPressed: bar.accept()
                Keys.onEnterPressed: bar.accept()
                Keys.onEscapePressed: bar.back()
                Keys.onUpPressed: bar.back()
            }
            Txt {
                visible: !bar.saving
                Layout.fillWidth: true
                color: Ui.subtext; elide: Text.ElideMiddle
                text: !bar.folder ? "" : bar.picked.length > 1 ? bar.picked.length + " selected" : bar.picked.length === 1 ? bar.picked[0].split("/").pop() : bar.folders ? "This folder: " + Places.label(bar.folder.path) : ""
            }
            UiCombo { visible: bar.filters.length > 0 && !bar.folders; Layout.maximumWidth: 280; entries: bar.filters.map((f, i) => ({ value: i, label: f.name })); value: bar.filter; onPicked: v => bar.filter = v }
            UiButton { label: "Cancel"; onClicked: bar.done() }
            UiButton { label: bar.ask.accept || (bar.saving ? "Save" : bar.folders ? "Choose" : "Open"); primary: true; enabledBtn: bar.fits; onClicked: bar.accept() }
        }
    }
    Sheet {
        id: sure
        property string path
        parent: bar.parent
        title: "“" + path.split("/").pop() + "” is already there"
        onClosed: bar.start()
        Txt { width: parent.width; wrapMode: Text.Wrap; color: Ui.subtext; text: "Saving with this name replaces what is in it." }
        Row {
            anchors.right: parent.right
            spacing: 8
            UiButton { label: "Another name"; onClicked: sure.close() }
            UiButton { id: swap; label: "Replace"; danger: true; armed: activeFocus; onClicked: { sure.close(); bar.send([sure.path]) } Keys.onReturnPressed: clicked(); Keys.onEnterPressed: clicked() }
        }
    }
}
