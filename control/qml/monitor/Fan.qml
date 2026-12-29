pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Shapes
import BArch.Ui

// a fan that turns as fast as the real one, twenty times slower or it would seem to stand still
Item {
    id: fan
    property real rpm: 0
    property real clock: 0          // seconds, of the page: it stops when nobody looks
    property int blades: 9
    property color tint: Ui.subtext
    property color hub: Ui.raised
    property bool frame: false          // the square one of a case
    property real turned: 0
    property real was: 0
    onClockChanged: { const d = clock - was; was = clock; if (d > 0 && d < 0.5) turned = (turned + rpm / 1200 * 360 * d) % 360 }
    implicitWidth: 40; implicitHeight: 40
    Rectangle { anchors.fill: parent; radius: fan.frame ? width * 0.14 : width / 2; color: Ui.alpha(Ui.text, Ui.dark ? 0.16 : 0.07); border.width: 1; border.color: Ui.alpha(Ui.text, 0.14) }
    Shape {
        id: wheel
        anchors.centerIn: parent
        width: 100; height: 100
        scale: fan.width / 100 * 0.94
        rotation: fan.turned
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeWidth: -1
            fillColor: Ui.alpha(fan.tint, 0.62)
            PathSvg {
                path: {
                    const p = (r, a) => (50 + r * Math.cos(a)).toFixed(1) + " " + (50 + r * Math.sin(a)).toFixed(1)
                    let d = ""
                    for (let i = 0; i < fan.blades; ++i) {
                        const a = i * 2 * Math.PI / fan.blades, w = 2 * Math.PI / fan.blades
                        d += "M" + p(13, a) + " Q" + p(32, a + 0.05) + " " + p(48, a + 0.55) + " A48 48 0 0 1 " + p(48, a + 0.55 + w * 0.66) + " Q" + p(30, a + w * 0.72) + " " + p(13, a + w * 0.6) + " Z "
                    }
                    return d
                }
            }
        }
    }
    Rectangle { anchors.centerIn: parent; width: parent.width * 0.27; height: width; radius: width / 2; color: fan.hub; border.width: 1; border.color: Ui.alpha(fan.tint, 0.6) }
}
