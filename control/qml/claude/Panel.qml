// Panel.qml: the Claude plan's usage, opened from barch-claude's tray icon (src/claudetray). The content of the bar's
// robot on Linux (quickshell/claude/ClaudeUsage.qml), in Windows 11's own look rather than the bar's: a flyout over
// the tray as the volume and network ones are (WinUI's sizes, Segoe UI Variable, the system's mode and accent, the
// solid background of a flyout), sliding up from the taskbar. main.cpp places it and hides it when it loses the focus.
// model: UsageModel (model.h); look: SystemLook (look.h).
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Window

Window {
    id: win
    required property QtObject model
    required property QtObject look

    readonly property var usage: model.usage || ({})
    readonly property var session: usage.session || null
    readonly property var week: usage.week || null
    readonly property var scoped: usage.scoped || []

    // WinUI's tokens for the mode
    readonly property bool dark: look.dark
    readonly property color textPrimary: dark ? "#ffffff" : Qt.rgba(0, 0, 0, 0.896)
    readonly property color textSecondary: dark ? Qt.rgba(1, 1, 1, 0.786) : Qt.rgba(0, 0, 0, 0.606)
    readonly property color textTertiary: dark ? Qt.rgba(1, 1, 1, 0.545) : Qt.rgba(0, 0, 0, 0.446)
    readonly property color strokeStrong: dark ? Qt.rgba(1, 1, 1, 0.545) : Qt.rgba(0, 0, 0, 0.446)
    readonly property color divider: dark ? Qt.rgba(1, 1, 1, 0.0837) : Qt.rgba(0, 0, 0, 0.0803)
    readonly property color subtleHover: dark ? Qt.rgba(1, 1, 1, 0.0605) : Qt.rgba(0, 0, 0, 0.0373)
    readonly property color subtlePressed: dark ? Qt.rgba(1, 1, 1, 0.0419) : Qt.rgba(0, 0, 0, 0.0241)
    readonly property color caution: dark ? "#fce100" : "#9d5d00"
    readonly property color critical: dark ? "#ff99a4" : "#c42b1c"
    // the solid color of a flyout (look.h: why not the acrylic)
    readonly property color surface: dark ? "#2c2c2c" : "#f9f9f9"
    readonly property string textFont: "Segoe UI Variable Text"
    readonly property string iconFont: "Segoe Fluent Icons"

    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.NoDropShadowWindowHint
    color: surface
    width: 360
    height: content.implicitHeight
    visible: false
    title: "Claude"

    function pct(l) { return l && l.percent !== null && l.percent !== undefined ? Math.round(l.percent) + "%" : "–" }
    function resetsIn(l) {
        if (!l || l.resets_in_s === null || l.resets_in_s === undefined) return ""
        const s = Math.max(0, l.resets_in_s - (Date.now() - win.model.checkedAt) / 1000)
        if (s < 3600) return "Resets in " + Math.max(1, Math.round(s / 60)) + " min"
        if (s < 36 * 3600) return "Resets in " + Math.floor(s / 3600) + " h " + Math.round((s % 3600) / 60) + " min"
        const d = new Date(Date.now() + s * 1000)
        return "Resets " + d.toLocaleDateString(Qt.locale("en_US"), "dddd") + " at " + d.toLocaleTimeString(Qt.locale("en_US"), "HH:mm")
    }
    function levelColor(p) { return p >= 90 ? critical : p >= 70 ? caution : accentFill }
    readonly property color accentFill: look.accent

    // the "Resets in" lines move on while it is open
    property int now: 0
    Timer { interval: 30000; repeat: true; running: win.visible; onTriggered: win.now++ }

    // Windows' flyouts slide up a little and fade in
    onVisibleChanged: if (visible) { slide.from = 16; enter.restart() }
    ParallelAnimation {
        id: enter
        NumberAnimation { id: slide; target: shift; property: "y"; to: 0; duration: 250; easing.type: Easing.OutCubic }
        NumberAnimation { target: content; property: "opacity"; from: 0; to: 1; duration: 167; easing.type: Easing.OutCubic }
    }

    component Caption: Text {
        Layout.fillWidth: true
        color: win.textSecondary
        font.family: win.textFont
        font.pixelSize: 12
        elide: Text.ElideRight
    }

    // WinUI's ProgressBar: a 1 px track, a 3 px indicator
    component Progress: Item {
        id: bar
        property real value: 0
        property color tint: win.accentFill
        Layout.fillWidth: true
        implicitHeight: 3
        Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 1; radius: 0.5; color: win.strokeStrong }
        Rectangle {
            width: Math.max(bar.value > 0 ? 3 : 0, parent.width * Math.min(1, Math.max(0, bar.value / 100)))
            height: 3
            radius: 1.5
            color: bar.tint
            Behavior on width { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }
        }
    }

    component Limit: ColumnLayout {
        id: lim
        property var limit: null
        property string note: ""
        readonly property real value: lim.limit ? lim.limit.percent || 0 : 0
        Layout.fillWidth: true
        spacing: 6
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Text { text: lim.limit ? lim.limit.label : ""; color: win.textPrimary; font.family: win.textFont; font.pixelSize: 14 }
            Item { Layout.fillWidth: true }
            Text {
                text: win.pct(lim.limit)
                color: lim.value >= 70 ? win.levelColor(lim.value) : win.textPrimary
                font.family: win.textFont; font.pixelSize: 14; font.weight: Font.DemiBold
            }
        }
        Progress { value: lim.value; tint: win.levelColor(lim.value) }
        Caption { text: [lim.note, win.now >= 0 ? win.resetsIn(lim.limit) : ""].filter(s => s !== "").join(" · ") }
    }

    // WinUI's subtle button: transparent until hovered
    component SubtleButton: Rectangle {
        id: btn
        property string glyph: ""
        property string label: ""
        property bool enabledBtn: true
        signal clicked()
        implicitWidth: row.implicitWidth + 22
        implicitHeight: 32
        radius: 4
        opacity: enabledBtn ? 1 : 0.4
        color: area.pressed ? win.subtlePressed : area.containsMouse ? win.subtleHover : "transparent"
        Row {
            id: row
            anchors.centerIn: parent
            spacing: 8
            Text { visible: btn.glyph !== ""; text: btn.glyph; color: win.textPrimary; font.family: win.iconFont; font.pixelSize: 14; anchors.verticalCenter: parent.verticalCenter }
            Text { text: btn.label; color: win.textPrimary; font.family: win.textFont; font.pixelSize: 14; anchors.verticalCenter: parent.verticalCenter }
        }
        MouseArea { id: area; anchors.fill: parent; hoverEnabled: true; enabled: btn.enabledBtn; onClicked: btn.clicked() }
    }

    Item {
        id: content
        width: win.width
        implicitHeight: body.implicitHeight + footer.height
        focus: true
        Keys.onEscapePressed: win.hide()
        transform: Translate { id: shift }

        ColumnLayout {
            id: body
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16; bottomMargin: 0 }
            spacing: 16

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: 2
                spacing: 10
                Text { text: String.fromCodePoint(0xF06A9); color: win.accentFill; font.family: "Symbols Nerd Font"; font.pixelSize: 18 }
                Text { text: "Claude"; color: win.textPrimary; font.family: win.textFont; font.pixelSize: 14; font.weight: Font.DemiBold }
                Rectangle {
                    visible: !!(win.usage.plan && win.usage.plan.label)
                    implicitWidth: planText.implicitWidth + 12
                    implicitHeight: 20
                    radius: 10
                    color: win.subtleHover
                    border.width: 1
                    border.color: win.divider
                    Text { id: planText; anchors.centerIn: parent; text: win.usage.plan ? win.usage.plan.label || "" : ""; color: win.textSecondary; font.family: win.textFont; font.pixelSize: 12 }
                }
                Item { Layout.fillWidth: true }
                Text {
                    text: win.model.busy ? "Updating…" : win.model.checkedAt ? "Updated " + new Date(win.model.checkedAt).toLocaleTimeString(Qt.locale("en_US"), "HH:mm") : ""
                    color: win.textTertiary; font.family: win.textFont; font.pixelSize: 12
                }
            }

            // WinUI's InfoBar (caution): no answer, or the last one failed
            Rectangle {
                visible: win.model.error !== "" || !win.model.loaded
                Layout.fillWidth: true
                implicitHeight: info.implicitHeight + 24
                radius: 4
                color: win.dark ? "#433519" : "#fff4ce"
                border.width: 1
                border.color: win.divider
                RowLayout {
                    id: info
                    anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 12 }
                    spacing: 10
                    Text { text: String.fromCharCode(0xE7BA); color: win.caution; font.family: win.iconFont; font.pixelSize: 14; Layout.alignment: Qt.AlignTop; Layout.topMargin: 2 }
                    Text {
                        Layout.fillWidth: true
                        text: !win.model.loaded ? "Reading the plan's usage…" : (win.session ? "Showing the last answer. " : "") + win.model.error
                        color: win.textPrimary; font.family: win.textFont; font.pixelSize: 14; wrapMode: Text.Wrap
                    }
                }
            }

            Limit { visible: !!win.session; limit: win.session; note: "5-hour window" }
            Limit { visible: !!win.week; limit: win.week; note: "All models" }
            Repeater {
                model: win.scoped
                Limit {
                    required property var modelData
                    limit: modelData
                    note: modelData.allowance_percent_of_weekly ? modelData.allowance_percent_of_weekly + "% of the week's allowance" : "This model"
                }
            }
            Caption {
                visible: (win.usage.breakdown || []).length > 0
                text: "This week: " + (win.usage.breakdown || []).map(b => b.name + " " + Math.round(b.percent) + "%").join(" · ")
                wrapMode: Text.Wrap
                elide: Text.ElideNone
            }
            Caption {
                visible: !!(win.usage.extra_usage && win.usage.extra_usage.enabled)
                text: win.usage.extra_usage ? "Extra usage: " + (win.usage.extra_usage.used || 0) + " " + win.usage.extra_usage.currency
                    + (win.usage.extra_usage.limit ? " of " + win.usage.extra_usage.limit : "") : ""
            }
            Item { implicitHeight: 2 }
        }

        // the footer of Windows' quick settings: a darker band with its actions
        Rectangle {
            id: footer
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 52
            color: win.dark ? Qt.rgba(0, 0, 0, 0.22) : Qt.rgba(0, 0, 0, 0.035)
            Rectangle { width: parent.width; height: 1; color: win.divider }
            RowLayout {
                anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                spacing: 4
                SubtleButton { glyph: String.fromCharCode(0xE72C); label: "Refresh"; enabledBtn: !win.model.busy; onClicked: win.model.refresh(true) }
                Item { Layout.fillWidth: true }
                SubtleButton { glyph: String.fromCharCode(0xE8A7); label: "Usage on claude.ai"; onClicked: { win.hide(); Qt.openUrlExternally("https://claude.ai/settings/usage") } }
            }
        }
    }
}
