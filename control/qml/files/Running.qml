pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

// the copies going on, at the foot of the window
Column {
    id: bars
    Repeater {
        model: Ops.running.length          // by number: the rows stay while what they say changes
        Rectangle {
            id: row
            required property int index
            readonly property var modelData: Ops.running[index] || ({ title: "", now: "", left: "", right: "", part: -1 })
            visible: modelData.slow === true          // most end before one can read about them
            width: bars.width; height: visible ? 66 : 0
            color: Ui.raised
            Rectangle { width: parent.width; height: 1; color: Ui.surface }
            RowLayout {
                anchors { fill: parent; leftMargin: 16; rightMargin: 12; topMargin: 6; bottomMargin: 8 }
                spacing: 12
                Glyph { text: row.modelData.title.startsWith("Mov") ? "\u{F01BE}" : "\u{F018F}"; color: Ui.accent; font.pixelSize: 20 }
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 4
                    RowLayout {
                        spacing: 10
                        Txt { text: row.modelData.title; font.bold: true; Layout.maximumWidth: bars.width / 2 }
                        Txt { Layout.fillWidth: true; text: row.modelData.now.split("/").pop(); color: Ui.subtext; font.pixelSize: 12; elide: Text.ElideMiddle }
                    }
                    Rectangle {
                        Layout.fillWidth: true; implicitHeight: 5; radius: 2.5
                        color: Ui.surface
                        Rectangle { visible: row.modelData.part >= 0; width: parent.width * Math.min(1, Math.max(0, row.modelData.part)); height: 5; radius: 2.5; color: row.modelData.paused ? Ui.yellow : Ui.accent }
                    }
                    RowLayout {
                        Txt { Layout.fillWidth: true; text: row.modelData.left; color: Ui.subtext; font.pixelSize: 11 }
                        Txt { text: row.modelData.right; color: Ui.subtext; font.pixelSize: 11 }
                    }
                }
                Tool { off: !row.modelData.canPause && !row.modelData.paused; icon: row.modelData.paused ? "\u{F040A}" : "\u{F03E4}"; hint: row.modelData.paused ? "Go on" : "Pause"; onHit: Ops.pause(row.modelData.id) }
                Tool { off: !row.modelData.canCancel; icon: "\u{F0156}"; hint: "Cancel: what is done stays, nothing is left half way"; onHit: Ops.cancel(row.modelData.id) }
            }
        }
    }
    Repeater {          // cut by a crash or a power failure
        model: Ops.interrupted
        Rectangle {
            id: cut
            required property var modelData
            width: bars.width; height: 44
            color: Ui.raised
            Rectangle { width: parent.width; height: 1; color: Ui.surface }
            RowLayout {
                anchors { fill: parent; leftMargin: 16; rightMargin: 12 }
                spacing: 10
                Glyph { text: "\u{F0026}"; color: Ui.yellow }
                Txt { Layout.fillWidth: true; text: cut.modelData.text }
                UiButton { small: true; primary: true; label: "Continue"; tooltip: "What is already there is not copied again"; onClicked: Ops.goOn(cut.modelData.n) }
                UiButton { small: true; label: "Leave it"; tooltip: "Removes only the pieces left half way"; onClicked: Ops.giveUp(cut.modelData.n) }
            }
        }
    }
}
