// Main.qml — the Armory's window (src/armory/main.cpp); what is in it is quickshell/armory/ArmoryView.qml.
pragma ComponentBehavior: Bound
import QtQuick
import BArch.Armory

Window {
    id: win
    property string where: ""
    readonly property bool ready: !Store.busy && !Store.simReading          // --grab waits for it

    // another start of the program asks this one instead (appwindow.cpp)
    function summon(to) {
        if (visibility === Window.Minimized || !visible) showNormal()
        raise()
        requestActivate()
        view.open(to)
    }

    title: "BArch Armory"
    width: 1280; height: 860
    minimumWidth: 980; minimumHeight: 560
    visible: true
    color: view.color
    Component.onCompleted: view.open(where)

    ArmoryView { id: view; anchors.fill: parent }
}
