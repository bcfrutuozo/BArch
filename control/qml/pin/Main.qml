pragma ComponentBehavior: Bound
// The first picture kept on the screen; the ones after it are windows of the same program (src/pin/main.cpp)
import QtQuick

Pinned {
    id: first
    property string where: ""
    readonly property bool quiet: true          // another picture does not take the focus from what is being done
    path: where
    function summon(to) { if (!to) return; if (!visible) { path = ""; path = to; fit(); show() } else more.append({ file: to }) }

    ListModel { id: more }
    Instantiator {
        model: more
        delegate: Pinned {
            id: other
            required property string file
            required property int index
            transientParent: null
            path: file
            onClosing: Qt.callLater(() => more.remove(other.index))
        }
    }
}
