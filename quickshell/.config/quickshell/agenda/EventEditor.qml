// EventEditor.qml — one event of the mail server's calendar, edited, created or deleted in the calendar panel
// (barch calendar event|edit|new|delete). An edit opens with what the server has now and sends only the fields that
// were changed. The date is also picked in the month above (pick(), called by CalendarPopup).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Io
import "../theme"

ColumnLayout {
    id: root

    property string uid: ""
    property var event: null         // what the server answered
    property string error: ""
    readonly property bool busy: reader.running || writer.running
    readonly property bool creating: uid === ""
    property bool allDay: false
    property bool confirming: false  // "delete it?" is on screen
    property int length: 60          // minutes: the end follows a changed start
    readonly property string pickedDate: date.shown && event ? date.value : ""
    signal closed(bool saved)

    readonly property string barch: Quickshell.env("HOME") + "/.local/bin/barch"

    spacing: 6

    function open(id) {
        uid = id
        event = null
        error = ""
        confirming = false
        reader.running = true
    }
    function create() {
        const t = new Date()
        t.setHours(t.getHours() + 1, 0, 0, 0)
        uid = ""
        error = ""
        confirming = false
        fill({ title: "", place: "", date: Qt.formatDate(t, "dd/MM/yyyy"), start: Qt.formatTime(t, "HH:mm"),
               end: Qt.formatTime(new Date(t.getTime() + 3600000), "HH:mm"), allDay: false, repeats: false, guests: false })
    }
    function fill(e) {
        event = e
        allDay = e.allDay
        for (const f of [title, date, start, end, place]) f.load(e[f.key])
        length = (minutes(e.end) - minutes(e.start) + 1440) % 1440
        title.focusField()
    }
    function pick(d) { if (date.shown && event && !event.guests && !busy) date.set(Qt.formatDate(d, "dd/MM/yyyy")) }
    function minutes(v) {
        const m = /^(\d{1,2}):(\d{2})$/.exec(v)
        return m && +m[1] < 24 && +m[2] < 60 ? +m[1] * 60 + +m[2] : -1
    }
    function startEdited() {
        const m = minutes(start.value)
        if (m < 0 || end.touched) return
        const e = (m + length) % 1440
        end.set(String(Math.floor(e / 60)).padStart(2, "0") + ":" + String(e % 60).padStart(2, "0"))
    }
    // "tomorrow", "Thursday, Dec 24"
    function dayText(v) {
        const p = v.split("/"), d = new Date(+p[2], +p[1] - 1, +p[0]), t = new Date()
        t.setHours(0, 0, 0, 0)
        const diff = Math.round((d - t) / 86400000)
        return diff === 0 ? "today" : diff === 1 ? "tomorrow" : d.toLocaleDateString(Qt.locale("en_US"), "dddd, MMM d")
    }
    function remove() {
        if (busy) return
        error = ""
        writer.command = [barch, "calendar", "delete", uid]
        writer.running = true
    }
    function answer(text) {
        try { return JSON.parse(text) } catch (e) { return { ok: false, error: "No answer from barch calendar" } }
    }
    function save() {
        if (busy || !event) return
        const args = []
        for (const f of [title, date, start, end, place])
            if (f.shown && (creating ? f.value !== "" : f.value !== f.initial && (f !== end || f.touched))) args.push("--" + f.key + "=" + f.value)
        if (args.length === 0) { closed(false); return }
        error = ""
        writer.command = (creating ? [barch, "calendar", "new"] : [barch, "calendar", "edit", uid]).concat(args)
        writer.running = true
    }

    Process {
        id: reader
        command: [root.barch, "calendar", "event", root.uid]
        stdout: StdioCollector {
            onStreamFinished: {
                const r = root.answer(text)
                if (!r.ok) { root.error = r.error; return }
                root.fill(r)
                if (r.guests) root.error = "It has guests: change it on the iPhone or in the webmail"
            }
        }
    }
    Process {
        id: writer
        stdout: StdioCollector {
            onStreamFinished: {
                const r = root.answer(text)
                if (r.ok) { root.closed(true); return }
                root.confirming = false
                root.error = r.error
            }
        }
    }

    component Field: ColumnLayout {
        id: field
        required property string key
        required property string label
        property bool shown: true
        property string initial: ""
        property bool touched: false     // typed in by hand
        signal edited()
        readonly property alias value: input.text
        visible: shown
        spacing: 2
        function load(v) { input.text = v; input.cursorPosition = 0; initial = input.text; touched = false }
        function set(v) { input.text = v }
        function focusField() { input.forceActiveFocus() }
        Text { text: field.label; color: Theme.dim; font.family: Theme.font; font.pixelSize: Theme.fontSize - 3 }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 28
            radius: Theme.buttonRadius
            color: Theme.surface
            border.width: 1
            border.color: input.activeFocus ? Theme.accent : "transparent"
            TextInput {
                id: input
                anchors { fill: parent; leftMargin: 8; rightMargin: 8 }
                verticalAlignment: TextInput.AlignVCenter
                readOnly: root.busy || !root.event || root.event.guests
                activeFocusOnTab: true
                clip: true
                onTextEdited: { field.touched = true; field.edited() }
                selectByMouse: true
                color: Theme.fg
                selectionColor: Theme.accent
                selectedTextColor: Theme.crust
                font.family: Theme.font
                font.pixelSize: Theme.fontSize - 1
                Keys.onReturnPressed: root.save()
                Keys.onEnterPressed: root.save()
                Keys.onEscapePressed: root.closed(false)
            }
        }
    }

    component Button: Rectangle {
        id: button
        required property string label
        property bool primary: false
        property color tone: Theme.accent
        signal clicked()
        Layout.fillWidth: true
        implicitHeight: 28
        radius: Theme.buttonRadius
        opacity: enabled ? 1 : 0.5
        color: primary ? tone : mouse.containsMouse ? Theme.hover : "transparent"
        border.width: primary ? 0 : 1
        border.color: Theme.border
        Text {
            anchors.centerIn: parent
            text: button.label
            color: button.primary ? Theme.crust : Theme.fg
            font.family: Theme.font; font.pixelSize: Theme.fontSize - 1; font.bold: button.primary
        }
        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
    }

    Field { id: title; key: "title"; label: "Title"; Layout.fillWidth: true }
    RowLayout {
        Layout.fillWidth: true
        spacing: 6
        Field { id: date; key: "date"; label: "Date"; shown: !(root.event?.repeats ?? false); Layout.fillWidth: true; Layout.preferredWidth: 100 }
        Field { id: start; key: "start"; label: "Start"; shown: date.shown && !root.allDay; Layout.fillWidth: true; Layout.preferredWidth: 58; onEdited: root.startEdited() }
        Field { id: end; key: "end"; label: "End"; shown: start.shown; Layout.fillWidth: true; Layout.preferredWidth: 58 }
    }
    Text {
        visible: root.creating
        Layout.fillWidth: true
        text: (root.allDay ? "󰄲" : "󰄱") + "  All day"
        color: Theme.fg
        font.family: Theme.font
        font.pixelSize: Theme.fontSize - 1
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: root.allDay = !root.allDay }
    }
    Field { id: place; key: "place"; label: "Place"; Layout.fillWidth: true }

    Text {
        visible: text !== ""
        Layout.fillWidth: true
        text: root.error !== "" ? root.error
            : root.event?.repeats ? "It repeats: this changes every one. Its date is changed on the iPhone."
            : date.shown ? "Click a day above to change the date." : ""
        color: root.error !== "" ? Theme.crit : Theme.dim
        wrapMode: Text.WordWrap
        font.family: Theme.font
        font.pixelSize: Theme.fontSize - 3
    }
    Text {
        visible: root.confirming
        Layout.fillWidth: true
        text: "Delete “" + (root.event?.title ?? "") + "”"
            + (root.event?.repeats ? " and all its repetitions?" : ", " + root.dayText(root.event?.date ?? "") + (root.event?.start ? " at " + root.event.start : "") + "?")
        color: Theme.fg
        wrapMode: Text.WordWrap
        font.family: Theme.font
        font.pixelSize: Theme.fontSize - 1
        font.bold: true
    }
    RowLayout {
        visible: root.confirming
        Layout.fillWidth: true
        spacing: 6
        Button { label: "Keep"; onClicked: root.confirming = false }
        Button {
            label: writer.running ? "Deleting…" : "Delete"
            primary: true
            tone: Theme.crit
            enabled: !root.busy
            onClicked: root.remove()
        }
    }
    RowLayout {
        visible: !root.confirming
        Layout.fillWidth: true
        Layout.topMargin: 2
        spacing: 6
        Button {
            visible: !root.creating
            label: "Delete"
            enabled: !root.busy && root.event !== null && !root.event.guests
            onClicked: root.confirming = true
        }
        Button { label: "Cancel"; onClicked: root.closed(false) }
        Button {
            label: writer.running ? "Saving…" : root.creating ? "Create" : "Save"
            primary: true
            enabled: !root.busy && root.event !== null && !root.event.guests
            onClicked: root.save()
        }
    }
}
