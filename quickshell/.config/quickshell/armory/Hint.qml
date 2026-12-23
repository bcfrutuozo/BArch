// Hint.qml — put inside what shows an item or a talent: the mouse over it opens its tooltip (HintCard).
pragma ComponentBehavior: Bound
import QtQuick

HoverHandler {
    id: hint
    property var item: null                         // {id, bonus, ench, gems, ilvl}
    property string ability: ""                     // or a talent's name
    property var book: null                         // where its text is; null: the sheet's
    enabled: (item?.id ?? 0) > 0 || ability !== ""
    onHoveredChanged: hovered ? Store.hint(hint) : Store.unhint(hint)
    Component.onDestruction: Store.unhint(hint)
}
