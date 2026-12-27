pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui

// the files wait for the iPhone behind a code its camera reads (agent/drop.py offer)
Popup {
    id: box
    property var answer: ({})
    property bool busy: false
    property int count: 0
    function send(paths) {
        count = paths.length; answer = ({}); busy = true; open()
        Desk.toPhone(paths, a => { box.busy = false; box.answer = a })
    }
    anchors.centerIn: parent
    width: 380
    padding: 22
    modal: true; focus: true
    background: Rectangle { color: Ui.raised; border.width: 1; border.color: Ui.surface; radius: 12 }
    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.5) }
    contentItem: Column {
        spacing: 14
        Txt { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: box.count === 1 ? "Send to the iPhone" : "Send " + box.count + " files to the iPhone"; font.pixelSize: 16; font.bold: true }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: box.answer.ok === true
            width: 260; height: 260; radius: 10
            color: "#ffffff"
            Image { anchors.fill: parent; anchors.margins: 12; sourceSize: Qt.size(472, 472); source: box.answer.ok ? "file://" + box.answer.qr : ""; smooth: false; cache: false }
        }
        Txt {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; lineHeight: 1.3
            color: box.answer.error ? Ui.red : Ui.subtext
            text: box.busy ? "Getting ready…" : box.answer.error ? box.answer.error : "Point the iPhone's camera at the code and open the link. Both have to be on the home Wi-Fi; the link works for " + (box.answer.minutes || 0) + " minutes."
        }
        UiButton { anchors.horizontalCenter: parent.horizontalCenter; label: "Close"; onClicked: box.close() }
    }
}
