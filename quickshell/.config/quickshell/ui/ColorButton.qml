pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// a color swatch with its hex ("#aarrggbb") and a popup with hue / saturation / lightness / alpha
Item {
    id: cb
    property string value: "#ffffffff"      // Qt form: #AARRGGBB (what hyprctl prints, with a #)
    property bool enabledCb: true
    property bool alpha: true               // false: it has no translucency to choose (lights)
    signal picked(string qt)                // committed
    signal previewed(string qt)             // while a slider moves

    implicitWidth: row.implicitWidth
    implicitHeight: 30
    opacity: enabledCb ? 1 : 0.4

    readonly property color c: value

    RowLayout {
        id: row
        spacing: 6
        height: parent.height
        Rectangle {
            width: 30; height: 24; radius: 6
            border.width: 1; border.color: Ui.overlay
            // checkerboard under translucent colors
            Canvas {
                anchors.fill: parent; anchors.margins: 1
                onPaint: {
                    const ctx = getContext("2d")
                    for (let y = 0; y < height; y += 6) for (let x = 0; x < width; x += 6)
                        { ctx.fillStyle = ((x / 6 + y / 6) % 2 === 0) ? "#bbbbbb" : "#777777"; ctx.fillRect(x, y, 6, 6) }
                }
            }
            Rectangle { anchors.fill: parent; anchors.margins: 1; radius: 5; color: cb.c }
            MouseArea { anchors.fill: parent; enabled: cb.enabledCb; cursorShape: Qt.PointingHandCursor; onClicked: pop.open() }
        }
        UiField {
            Layout.preferredWidth: 104
            mono: true
            enabled: cb.enabledCb
            text: cb.value
            bad: !/^#[0-9a-fA-F]{8}$/.test(text) && !/^#[0-9a-fA-F]{6}$/.test(text)
            onCommitted: v => {
                let t = v.trim().replace(/^#?/, "#")
                if (/^#[0-9a-fA-F]{6}$/.test(t)) t = "#ff" + t.slice(1)
                if (/^#[0-9a-fA-F]{8}$/.test(t)) cb.picked(t.toLowerCase())
            }
        }
    }

    Popup {
        id: pop
        y: cb.height + 4
        margins: 8          // kept inside the window, wherever the swatch is
        width: 300
        padding: 12
        modal: false
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle { color: Ui.raised; border.width: 1; border.color: Ui.surface; radius: Ui.cardRadius }

        property real h: 0
        property real s: 0
        property real l: 0
        property real a: 1
        onOpened: { const q = cb.c; h = Math.max(0, q.hslHue); s = q.hslSaturation; l = q.hslLightness; a = q.a }
        function qt() {
            const q = Qt.hsla(h, s, l, a)
            const hx = v => Math.round(v * 255).toString(16).padStart(2, "0")
            return "#" + hx(q.a) + hx(q.r) + hx(q.g) + hx(q.b)
        }
        Timer { id: settle; interval: 250; onTriggered: pop.done() }          // the wheel has no release
        function live() { cb.previewed(qt()) }
        function done() { cb.picked(qt()) }

        contentItem: ColumnLayout {
            spacing: 8
            Rectangle { Layout.fillWidth: true; height: 28; radius: 6; color: Qt.hsla(pop.h, pop.s, pop.l, pop.a); border.width: 1; border.color: Ui.overlay }
            Repeater {
                // fixed: a model that followed the color would make the bars again at each step, the one being dragged too
                model: [{ name: "Hue", key: "h" }, { name: "Saturation", key: "s" }, { name: "Lightness", key: "l" }].concat(cb.alpha ? [{ name: "Alpha", key: "a" }] : [])
                ColumnLayout {
                    id: sl
                    required property var modelData
                    readonly property string key: modelData.key
                    function stop(x) { return key === "h" ? Qt.hsla(x, 1, 0.5, 1) : Qt.hsla(pop.h, key === "s" ? x : pop.s, key === "l" ? x : pop.l, key === "a" ? x : 1) }
                    function put(v) { pop[key] = Math.max(0, Math.min(1, v)); pop.live() }
                    Layout.fillWidth: true
                    spacing: 2
                    RowLayout {
                        Text { text: sl.modelData.name; color: Ui.subtext; font.family: Ui.font; font.pixelSize: Ui.fontSize - 2; Layout.fillWidth: true }
                        Text { text: (pop[sl.modelData.key] * (sl.modelData.key === "h" ? 360 : 100)).toFixed(0) + (sl.modelData.key === "h" ? "°" : "%"); color: Ui.subtext; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 3 }
                    }
                    Item {
                        Layout.fillWidth: true
                        height: 18
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width; height: 10; radius: 5
                            border.width: 1; border.color: Ui.surface
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.00; color: sl.stop(0) }
                                GradientStop { position: 0.17; color: sl.stop(1 / 6) }
                                GradientStop { position: 0.33; color: sl.stop(2 / 6) }
                                GradientStop { position: 0.50; color: sl.stop(3 / 6) }
                                GradientStop { position: 0.67; color: sl.stop(4 / 6) }
                                GradientStop { position: 0.83; color: sl.stop(5 / 6) }
                                GradientStop { position: 1.00; color: sl.stop(1) }
                            }
                        }
                        Rectangle {
                            width: 14; height: 14; radius: 7
                            scale: area.pressed || area.containsMouse ? 1.15 : 1
                            x: parent.width * pop[sl.modelData.key] - 7
                            anchors.verticalCenter: parent.verticalCenter
                            color: Qt.hsla(pop.h, pop.s, pop.l, 1)
                            border.width: 2; border.color: Ui.text
                        }
                        MouseArea {
                            id: area
                            anchors.fill: parent
                            anchors.topMargin: -4; anchors.bottomMargin: -4
                            hoverEnabled: true
                            preventStealing: true
                            cursorShape: Qt.PointingHandCursor
                            onPressed: mouse => sl.put(mouse.x / width)
                            onPositionChanged: mouse => { if (pressed) sl.put(mouse.x / width) }
                            onReleased: pop.done()
                            onWheel: wheel => { sl.put(pop[sl.key] + (wheel.angleDelta.y > 0 ? 1 : -1) / (sl.key === "h" ? 360 / 5 : 100)); settle.restart() }
                        }
                    }
                }
            }
            RowLayout {
                Layout.topMargin: 4
                Text { text: pop.qt(); color: Ui.subtext; font.family: Ui.monoFont; font.pixelSize: Ui.fontSize - 2; Layout.fillWidth: true }
                UiButton { label: "Done"; small: true; primary: true; onClicked: { pop.done(); pop.close() } }
            }
        }
    }
}
