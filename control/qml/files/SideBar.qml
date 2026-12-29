pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

Rectangle {
    id: bar
    property string here
    signal go(string path, bool newTab)
    signal menuFor(var place)
    signal say(string text, bool bad)
    signal fell(var paths, string dir, real x, real y)
    color: Ui.raised
    function lock(place) { Desk.eject(place.device, error => { say(error ? "Could not lock " + place.label + ": " + error : place.label + " is being locked", !!error); again.restart() }) }
    Timer { id: again; interval: 1500; onTriggered: Places.refresh() }

    // the place that holds the folder open now: the closest one
    readonly property string holding: {
        let best = ""
        if ((Places.trash.all || []).some(t => here === t.path || here.startsWith(t.path + "/"))) return Places.trash.path          // whatever disk's
        for (const list of [Places.pinned, Places.computer, Places.devices, Places.network, [Places.trash]])
            for (const p of list) {
                if (!p.path || !p.mounted || p.path.length <= best.length) continue
                if (here === p.path || here.startsWith(p.path.endsWith("/") ? p.path : p.path + "/")) best = p.path
            }
        return best
    }
    component Head: Txt { Layout.leftMargin: 10; Layout.topMargin: 10; Layout.bottomMargin: 2; color: Ui.subtext; font.pixelSize: 11; font.bold: true }
    component Group: Repeater {
        delegate: Place {
            required property var modelData
            place: modelData
            current: modelData.mounted && modelData.path === bar.holding
            onHit: newTab => {
                if (modelData.mounted) { bar.go(modelData.path, newTab); return }
                Desk.mount(modelData.device, error => { if (error) bar.say("Could not open " + modelData.label + ": " + error, true) })
            }
            onMenu: bar.menuFor(modelData)
            onFell: (paths, dir, x, y) => bar.fell(paths, dir, x, y)
            onEject: {
                if (modelData.locks) { bar.lock(modelData); return }
                const name = modelData.label; bar.say("Ejecting " + name + "…", false); Desk.eject(modelData.device, error => bar.say(error ? "Could not eject " + name + ": " + error : name + " can be unplugged", !!error))
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent; anchors.margins: 10
        spacing: 1
        RowLayout {
            Layout.leftMargin: 6; Layout.topMargin: 4; Layout.bottomMargin: 6
            spacing: 8
            Glyph { text: "\u{F024B}"; color: Ui.accent; font.pixelSize: 22 }
            Txt { text: "BArch Files"; font.pixelSize: 15; font.bold: true }
        }
        Flickable {
            Layout.fillWidth: true; Layout.fillHeight: true
            contentHeight: places.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ColumnLayout {
                id: places
                width: parent.width
                spacing: 1
                Head { text: "PINNED"; Layout.topMargin: 2 }
                Group { model: Places.pinned }
                Head { text: "THIS PC"; visible: Places.computer.length > 0 }
                Group { model: Places.computer }
                Head { text: "DEVICES"; visible: Places.devices.length > 0 }
                Group { model: Places.devices }
                Head { text: "NETWORK"; visible: Places.network.length > 0 }
                Group { model: Places.network }
            }
        }
        Place {
            visible: Places.trash.exists === true
            place: Places.trash.path ? Places.trash : ({ icon: "", label: "", note: "", used: -1, mounted: false, removable: false, device: "", path: "" })
            current: bar.holding === place.path && place.path !== ""
            onHit: newTab => bar.go(place.path, newTab)
            onMenu: bar.menuFor(place)
            onFell: (paths, dir, x, y) => bar.fell(paths, dir, x, y)
        }
    }
    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Ui.surface }
}
