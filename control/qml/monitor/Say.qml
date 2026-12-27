pragma ComponentBehavior: Bound
import QtQuick
import BArch.Ui
import BArch.Kit

// how the numbers of the sensors are written and painted
QtObject {
    readonly property var units: ({ temp: "°C", fan: "rpm", volt: "V", amp: "A", watt: "W", clock: "MHz", load: "%", count: "/s" })
    function value(kind, v) {
        if (v === undefined || v === null) return ""
        if (kind === "rate") return v >= 1024 ? Sys.size(v) + "/s" : "0"
        if (kind === "data") return Sys.size(v)
        if (kind === "count") return v >= 1e4 ? Math.round(v / 1000) + " k/s" : Math.round(v) + "/s"
        const digits = kind === "volt" || kind === "amp" ? 2 : kind === "watt" ? (v >= 100 ? 0 : 1) : kind === "temp" ? 1 : kind === "load" ? (v >= 99.95 ? 0 : 1) : 0
        return v.toFixed(digits) + " " + (units[kind] || "")
    }
    function icon(kind) { return ({ temp: "\u{F050F}", fan: "\u{F0210}", volt: "\u{F140B}", amp: "\u{F1480}", watt: "\u{F06A5}", clock: "\u{F04C5}", load: "\u{F029A}", rate: "\u{F04E2}", data: "\u{F01BC}", count: "\u{F0423}" })[kind] || "\u{F029A}" }
    function tint(kind) { return ({ temp: Ui.red, fan: Ui.green, volt: Ui.yellow, amp: Ui.yellow, watt: Ui.yellow, rate: Ui.accent, data: Ui.green })[kind] || Ui.accent }
    function ink(state) { return state === 2 ? Ui.red : state === 1 ? Ui.yellow : Ui.text }
    function kinds(kind) { return ({ temp: "Temperature", fan: "Speed", volt: "Voltage", amp: "Current", watt: "Power", clock: "Clock", load: "Load", rate: "Rate", data: "Amount", count: "Count" })[kind] || kind }
}
