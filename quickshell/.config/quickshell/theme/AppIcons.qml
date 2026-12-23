// AppIcons.qml — the icon of a window's application, from its class; a plain window when the theme has none (Qt would draw its
// pink and black squares).
pragma Singleton
pragma ComponentBehavior: Bound
import QtQuick
import Quickshell

Singleton {
    function of(cls: string): string {
        const e = DesktopEntries.heuristicLookup(cls)
        return Quickshell.iconPath(e?.icon || cls.toLowerCase(), true) || Qt.resolvedUrl("app.svg").toString()
    }
}
