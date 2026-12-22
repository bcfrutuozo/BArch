// PanelAnim.qml — animação de abrir/fechar dos painéis da barra (mesmo estilo do launcher).
// Uso: dentro de qualquer PopupWindow, "PanelAnim { win: popup }".
// Abrir/fechar sempre por Popups.show/hide/toggle, para o fechamento também ser animado.
// It also closes a panel left alone for ten seconds, as a click outside does. In use means the pointer over it with
// the mouse or the keyboard not still (moving, clicking, scrolling, holding a slider), or text being typed in it.

pragma ComponentBehavior: Bound
import QtQuick
import Quickshell.Wayland
import "."

Item {
    id: anim

    required property var win            // o PopupWindow
    readonly property Item card: win ? win.contentItem : null
    property bool closing: false
    property bool hold: false            // something under way in it: it is not left alone

    visible: false

    // ---- left alone ----
    HoverHandler { id: over; parent: anim.card }
    // the seat, half a second after its last input
    IdleMonitor {
        id: still
        enabled: anim.win.visible
        timeout: 0.5
        respectInhibitors: false          // a video playing or Caffeine keep the screen on, not a panel open
    }
    Timer {
        id: alone
        interval: 9500
        running: anim.win.visible && !anim.closing && !anim.hold && !(over.hovered && !still.isIdle)
        onTriggered: anim.close()
    }
    Connections {
        target: anim.win.visible ? anim.Window.activeFocusItem : null
        ignoreUnknownSignals: true
        function onTextChanged() { anim.typed() }
        function onCursorPositionChanged() { anim.typed() }
    }
    function typed() { if (alone.running) alone.restart() }

    Translate { id: shift }

    Component.onCompleted: {
        if (card) card.transform = [shift]
        Popups.register(win, anim)
    }

    Connections {
        target: anim.win
        function onVisibleChanged() {
            if (anim.win.visible && !anim.closing) openAnim.restart()
        }
    }

    ParallelAnimation {
        id: openAnim
        NumberAnimation { target: anim.card; property: "opacity"; from: 0; to: 1; duration: 140; easing.type: Easing.OutCubic }
        NumberAnimation { target: shift; property: "y"; from: -8; to: 0; duration: 160; easing.type: Easing.OutCubic }
    }

    ParallelAnimation {
        id: closeAnim
        NumberAnimation { target: anim.card; property: "opacity"; to: 0; duration: 110; easing.type: Easing.InCubic }
        NumberAnimation { target: shift; property: "y"; to: -6; duration: 110; easing.type: Easing.InCubic }
        onFinished: {
            anim.closing = false
            anim.win.visible = false
        }
    }

    function open() {
        if (closing) {
            closeAnim.stop()
            closing = false
            openAnim.restart()
        }
        win.visible = true
    }

    function close() {
        if (!win.visible || closing) return
        openAnim.stop()
        closing = true
        closeAnim.restart()
    }
}
