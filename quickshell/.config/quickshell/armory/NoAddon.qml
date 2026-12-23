// NoAddon.qml — why there is nothing of the account to show, and what to do.
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts

Card {
    visible: Store.collection?.ready !== true
    title: Store.mineError !== "" ? "Could not be read" : Store.collection === null ? "Reading…" : "Nothing from the game yet"
    Label {
        visible: Store.mineError !== "" || Store.collection !== null
        text: Store.mineError || "The BArch Export addon keeps this. Run “barch armory addon” with the game closed, log in, wait half a minute outside combat, and type /reload or log out."
        color: Store.mineError ? Ui.red : Ui.subtext
        Layout.fillWidth: true
    }
}
