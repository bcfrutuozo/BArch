pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import BArch.Ui
import BArch.Kit

// Space: the file in most of the window, the arrows go on to the next one
Rectangle {
    id: big
    property Folder folder
    readonly property var info: preview.info
    signal closed()
    visible: false
    color: Qt.rgba(0, 0, 0, 0.62)

    function open(of) { folder = of; visible = true; forceActiveFocus() }
    function close() { visible = false; closed() }
    function step(by) {
        for (let i = folder.current + by; i >= 0 && i < folder.count; i += by)
            if (!folder.at(i).dir) { folder.pick(i); return }
    }
    Preview { id: preview; path: big.visible && big.folder ? big.folder.currentPath : ""; colors: ({ keyword: Ui.accent, name: Ui.green, string: Ui.yellow, comment: Ui.subtext, number: Ui.red }) }
    Keys.onPressed: e => {
        e.accepted = true
        if (e.key === Qt.Key_Escape || e.key === Qt.Key_Space) close()
        else if (e.key === Qt.Key_Right || e.key === Qt.Key_Down) step(1)
        else if (e.key === Qt.Key_Left || e.key === Qt.Key_Up) step(-1)
        else if (e.key === Qt.Key_PageDown) page.contentY = Math.max(0, Math.min(page.contentHeight - page.height, page.contentY + page.height * 0.9))
        else if (e.key === Qt.Key_PageUp) page.contentY = Math.max(0, page.contentY - page.height * 0.9)
        else if (e.key === Qt.Key_End) page.positionViewAtEnd()
        else if (e.key === Qt.Key_Home) page.positionViewAtBeginning()
        else if (e.key === Qt.Key_Return || e.key === Qt.Key_Enter) Desk.open(folder.currentPath)
        else if (e.modifiers === Qt.NoModifier) return
        else e.accepted = false
    }
    MouseArea { anchors.fill: parent; hoverEnabled: true; onClicked: big.close(); onWheel: e => { e.accepted = true } }
    Rectangle {
        id: sheet
        anchors.centerIn: parent
        width: Math.min(parent.width - 80, Math.max(900, parent.width * 0.8)); height: parent.height - 100
        radius: 12
        color: Ui.raised
        border.width: 1; border.color: Ui.surface
        MouseArea { anchors.fill: parent }
        Txt { id: name; anchors { left: parent.left; leftMargin: 18; right: keys.left; rightMargin: 12 } y: 12; text: big.info.name || ""; font.bold: true; font.pixelSize: 14; elide: Text.ElideMiddle }
        Txt { id: keys; anchors { right: parent.right; rightMargin: 18 } y: 14; text: (big.folder ? big.folder.current + 1 + " of " + big.folder.count : "") + "     ←  →  next     Enter  open     Esc  close" + (page.visible && preview.rest !== "" ? "     " + preview.rest + " more below" : ""); color: Ui.subtext; font.pixelSize: 12 }
        Item {
            anchors.fill: parent; anchors.margins: 14; anchors.topMargin: 44
            Image {
                id: picture
                readonly property bool has: ["image", "video", "pdf", "audio"].includes(big.info.kind)
                anchors.fill: parent
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                retainWhileLoading: true
                sourceSize: Qt.size(Math.round(width * Screen.devicePixelRatio), Math.round(height * Screen.devicePixelRatio))
                source: has && big.visible ? "image://thumb/" + encodeURIComponent(big.info.path) + "?" + big.info.stamp : ""
            }
            Rectangle {
                visible: big.info.kind === "video" && picture.status === Image.Ready
                anchors.centerIn: parent
                width: 72; height: 72; radius: 36
                color: play.containsMouse ? Ui.accent : Qt.rgba(0, 0, 0, 0.6)
                Glyph { anchors.centerIn: parent; text: "\u{F040A}"; color: "#ffffff"; font.pixelSize: 38 }
                MouseArea { id: play; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Desk.open(big.info.path) }
            }
            ListView {          // of the text's pieces: the next is read when the end comes near
                id: page
                anchors.fill: parent
                visible: !!big.info.html
                model: ListModel { id: pieces }          // appended to: a model that is only a number starts again at the top
                function fill() { for (let i = pieces.count; i < preview.pages.length; ++i) pieces.append({ html: preview.pages[i] }) }
                cacheBuffer: 1200
                keyNavigationEnabled: false
                reuseItems: false
                onAtYEndChanged: if (atYEnd) preview.more()
                onContentYChanged: if (contentHeight - contentY - height < 1500) preview.more()
                onCountChanged: if (contentHeight < height * 2) preview.more()
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: Bar {}
                delegate: Text {
                    required property string html
                    width: page.width - 14
                    wrapMode: Text.Wrap
                    text: html
                    textFormat: Text.StyledText
                    color: Ui.text; font.family: Ui.monoFont; font.pixelSize: 13; lineHeight: 1.2
                }
                Connections {
                    target: preview
                    function onInfoChanged() { pieces.clear(); page.fill(); page.positionViewAtBeginning() }
                    function onPagesChanged() { page.fill() }
                }
            }
            Column {
                anchors.centerIn: parent
                spacing: 14
                visible: !page.visible && picture.status !== Image.Ready && picture.status !== Image.Loading && big.info.name !== undefined
                FileIcon { anchors.horizontalCenter: parent.horizontalCenter; size: 128; icon: big.info.icon || ""; glyph: big.info.glyph || ""; dir: big.info.kind === "folder" }
                Txt { anchors.horizontalCenter: parent.horizontalCenter; horizontalAlignment: Text.AlignHCenter; color: Ui.subtext; lineHeight: 1.4; text: (big.info.note ? big.info.note + "\n\n" : "") + (big.info.facts || []).map(f => f.k + ":  " + f.v).join("\n") }
            }
        }
    }
}
