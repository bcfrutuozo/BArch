pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui
import BArch.Kit

// where the pane is: each step a click; the empty part, or Ctrl+L, to type any address
Rectangle {
    id: bar
    property string path
    property bool typing: false
    signal go(string path)
    signal done()          // the keyboard goes back to the files
    implicitHeight: 32
    radius: Ui.radius
    color: Ui.sunken
    border.width: 1
    border.color: typing ? Ui.accent : Ui.surface

    function edit() {
        typing = true
        field.text = path
        field.forceActiveFocus()
        field.selectAll()
    }
    function leave() { typing = false; done() }
    onPathChanged: typing = false

    MouseArea { anchors.fill: parent; enabled: !bar.typing; cursorShape: Qt.IBeamCursor; onClicked: bar.edit() }
    Item {
        anchors.fill: parent; anchors.leftMargin: 6; anchors.rightMargin: 6
        visible: !bar.typing
        clip: true
        Row {
            x: Math.min(0, parent.width - width)          // of a long one, the end stays in sight
            height: parent.height
            Repeater {
                model: Places.roots && Places.crumbs(bar.path)          // again when a disk gets its name
                Row {
                    id: step
                    required property var modelData
                    required property int index
                    height: parent.height
                    Txt { visible: step.index > 0; anchors.verticalCenter: parent.verticalCenter; text: "›"; color: Ui.overlay; leftPadding: 2; rightPadding: 2 }
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: name.width + 12; height: 24; radius: 6
                        color: area.containsMouse ? Ui.surface : "transparent"
                        Txt { id: name; anchors.centerIn: parent; text: step.modelData.label; font.bold: step.modelData.path === bar.path }
                        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: bar.go(step.modelData.path) }
                    }
                }
            }
        }
    }
    TextField {
        id: field
        visible: bar.typing
        anchors.fill: parent
        leftPadding: 12
        color: Ui.text
        selectionColor: Ui.accent; selectedTextColor: Ui.crust
        font.family: Ui.font; font.pixelSize: Ui.fontSize
        background: null
        // the address follows the one chosen, and past the first or the last is what was typed again
        function choose(by) {
            const n = hints.list.length
            if (!n) return
            if (hints.at < 0) hints.typed = text
            hints.at = (hints.at + 1 + by + n + 1) % (n + 1) - 1
            text = hints.at < 0 ? hints.typed : hints.list[hints.at]
        }
        onTextEdited: { hints.list = Places.complete(text, bar.path); hints.at = -1 }
        onActiveFocusChanged: if (!activeFocus && bar.typing) bar.typing = false
        Keys.onEscapePressed: bar.leave()
        Keys.onDownPressed: choose(1)
        Keys.onUpPressed: choose(-1)
        Keys.onTabPressed: {
            const l = hints.list.length ? hints.list : Places.complete(text, bar.path)
            if (l.length) { text = l[Math.max(0, hints.at)]; hints.list = Places.complete(text, bar.path); hints.at = -1 }
        }
        onAccepted: { const to = Places.typed(hints.at >= 0 ? hints.list[hints.at] : text, bar.path); bar.typing = false; bar.go(to); bar.done() }
    }
    Popup {
        id: hints
        property var list: []
        property int at: -1
        property string typed          // before one was chosen
        visible: bar.typing && list.length > 0
        y: bar.height + 4; width: bar.width
        padding: 4
        focus: false
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: Ui.raised; border.width: 1; border.color: Ui.surface; radius: Ui.radius }
        contentItem: Column {
            Repeater {
                model: hints.list
                Rectangle {
                    id: hint
                    required property string modelData
                    required property int index
                    width: hints.availableWidth; height: 28; radius: 6
                    color: hints.at === index ? Ui.accent : over.containsMouse ? Ui.surface : "transparent"
                    Txt { anchors.fill: parent; anchors.leftMargin: 8; text: hint.modelData; color: hints.at === hint.index ? Ui.crust : Ui.text; elide: Text.ElideLeft }
                    MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onPressed: { bar.typing = false; bar.go(Places.typed(hint.modelData, bar.path)); bar.done() } }
                }
            }
        }
        Connections { target: bar; function onTypingChanged() { hints.list = []; hints.at = -1 } }
    }
}
