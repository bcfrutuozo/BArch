pragma ComponentBehavior: Bound
// The window of BArch View (src/view/main.cpp): a picture or a PDF, and its neighbors in the folder
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import BArch.Ui
import BArch.Kit

Window {
    id: win
    property string where: ""
    property bool strip: Keep.get("strip", true) === true
    property bool facts: Keep.get("facts", false) === true
    readonly property bool isPdf: gallery.kind === "pdf"
    readonly property bool full: visibility === Window.FullScreen
    readonly property string name: gallery.path.split("/").pop()
    readonly property bool ready: gallery.path === "" || (isPdf ? pdf.state_ !== "loading" : picture.ready || picture.bad)
    property bool sliding: false
    title: name !== "" ? name + " - BArch View" : "BArch View"
    width: 1300; height: 860
    minimumWidth: 480; minimumHeight: 320
    visible: true
    color: full ? "black" : Ui.base

    function summon(to) { if (visibility === Window.Minimized || !visible) showNormal(); raise(); requestActivate(); if (to) openFile(to) }
    function openFile(path) {
        if (isPdf && pages.touched) { sure.ask("Leave what was written?", "What was put on “" + name + "” was not saved.", "Leave it", () => { pages.discard(); win.openFile(path) }); return }
        if (picture.touched) { sure.ask("Leave what was changed?", "“" + name + "” was changed and not saved.", "Leave it", () => { picture.reset(); win.openFile(path) }); return }
        remember()
        gallery.path = path
        recent(path)
    }
    function recent(path) { Keep.set("recent", [path].concat(Array.from(Keep.get("recent", []) || []).filter(p => p !== path)).slice(0, 12)) }
    function step(by) { if (picture.touched || (isPdf && pages.touched)) { openFile(gallery.list[(gallery.at + by + gallery.list.length) % gallery.list.length]); return } remember(); gallery.step(by) }
    function say(text, bad) { toast.say(text, bad) }
    function setFull(on) { if (on) showFullScreen(); else { showNormal(); sliding = false } focusPage() }
    function focusPage() { Qt.callLater(() => { if (menu.opened || tools.opened || sure.opened || phone.opened) return; if (win.isPdf) pages.takeFocus(); else keys.forceActiveFocus() }) }
    // the page a PDF was left at
    function remember() { if (!isPdf || pdf.count < 2) return; const all = Object.assign({}, Keep.get("pages", {}) || {}); delete all[gallery.path]; all[gallery.path] = pages.current; const names = Object.keys(all); for (const n of names.slice(0, Math.max(0, names.length - 100))) delete all[n]; Keep.set("pages", all) }
    function choose() { Sys.pick({ title: "Open a picture or a PDF", folder: gallery.path !== "" ? gallery.path.slice(0, gallery.path.lastIndexOf("/")) || "/" : Sys.home() + "/Pictures", filters: [{ name: "Pictures and PDFs", only: ["image/*", "application/pdf"] }, { name: "Everything", only: ["*"] }], filter: 0 }, paths => { if (paths.length) win.openFile(paths[0]) }) }
    property bool done: false
    onClosing: e => { if (!done && ((isPdf && pages.touched) || picture.touched)) { e.accepted = false; sure.ask("Close without saving?", "What was changed on “" + name + "” was not saved.", "Close", () => { win.done = true; win.close() }); return } remember() }
    Component.onCompleted: { if (where !== "") { gallery.path = where; recent(where) } focusPage() }

    Gallery { id: gallery; onTold: (text, bad) => win.say(text, bad); onChanged: { pdf.path = kind === "pdf" ? path : ""; if (win.facts) readFacts(); win.focusPage() } }
    Pdf {
        id: pdf
        onTold: (text, bad, file) => { win.say(text, bad); if (file) win.made = file }
        onWritten: file => { pages.discard(); win.openFile(file) }
        onChanged: if (state_ === "ready" && last !== id_) { last = id_; const at = (Keep.get("pages", {}) || {})[path]; if (at > 0) Qt.callLater(() => pages.goTo(at)); win.focusPage() }
        property int last: 0
    }
    property string made: ""          // the last file that came out of a PDF

    function saveAs() {
        const dot = name.lastIndexOf(".")
        Sys.pick({ kind: "save", title: "Save the picture", folder: gallery.path.slice(0, gallery.path.lastIndexOf("/")) || "/", name: name.slice(0, dot) + " (edited)" + (/\.(png|jpe?g|webp)$/i.test(name) ? name.slice(dot) : ".jpg") }, paths => { if (paths.length) { gallery.save(picture.turn, picture.flip, picture.crop, picture.tune, 0, paths[0]); picture.reset() } })
    }
    function save() { if (!picture.touched) return; gallery.save(picture.turn, picture.flip, picture.crop, picture.tune, 0, ""); picture.reset() }
    function menuAt(x, y) {
        const l = []
        if (isPdf) {
            if (pages.any) l.push({ label: "Copy", icon: "\u{F018F}", keys: "Ctrl+C", run: win.copy }, { line: true })
            l.push({ label: "Select the page", icon: "\u{F0486}", keys: "Ctrl+A", run: () => pages.all(pages.current) }, { label: "Turn", icon: "\u{F0467}", keys: "R", run: () => pages.turn = (pages.turn + 1) % 4 }, { label: pages.night ? "Paper as it is" : "Dark paper", icon: "\u{F0594}", keys: "D", run: win.flipNight }, { line: true },
                { label: "Some pages to a new PDF…", icon: "\u{F0190}", run: () => tools.ask("pages") }, { label: "Join with others…", icon: "\u{F0415}", run: win.join }, { label: "Pages as pictures…", icon: "\u{F021F}", run: () => tools.ask("pictures") }, { label: "All its text to a file", icon: "\u{F0219}", run: () => pdf.allText(gallery.path.replace(/\.pdf$/i, "") + ".txt") })
        } else if (gallery.kind !== "") {
            l.push({ label: "Copy the picture", icon: "\u{F018F}", keys: "Ctrl+C", run: win.copy }, { label: "Copy the text in it", icon: "\u{F113A}", keys: "T", run: () => gallery.readText() }, { line: true },
                { label: "Turn", icon: "\u{F0467}", keys: "R", run: () => picture.spin(1) }, { label: "Mirror", icon: "\u{F10E7}", keys: "M", run: () => picture.flip = !picture.flip }, { label: "Crop", icon: "\u{F019E}", keys: "C", run: () => picture.startCrop() }, { label: "Light and color", icon: "\u{F062E}", keys: "A", run: () => picture.tuning = true }, { label: "Draw on it", icon: "\u{F03EB}", keys: "E", run: win.draw }, { label: "Smaller copy…", icon: "\u{F0A68}", run: () => smaller.open() }, { label: "Slide show", icon: "\u{F0428}", keys: "F5", run: win.show_ }, { label: "Save as…", icon: "\u{F0193}", keys: "Ctrl+Shift+S", run: win.saveAs })
        }
        if (isPdf) l.splice(l.length - 4, 0, { label: "Fill and sign", icon: "\u{F0DFB}", keys: "S", run: () => pages.fill(true) })
        if (gallery.path !== "") l.push({ line: true }, { label: "Show in its folder", icon: "\u{F0770}", run: () => Sys.show(gallery.path) }, { label: "Send to the iPhone", icon: "\u{F011C}", run: win.toPhone }, { label: "Copy its address", icon: "\u{F0337}", run: () => { Sys.copyText(gallery.path); win.say("Address copied") } }, { label: "Move to the trash", icon: "\u{F01B4}", keys: "Del", run: () => gallery.throwAway() })
        l.push({ line: true }, { label: "Open…", icon: "\u{F0770}", keys: "Ctrl+O", run: win.choose })
        menu.openAt(x, y, l)
    }
    function keepWritten() { Sys.pick({ kind: "save", title: "Save what was written on it", folder: gallery.path.slice(0, gallery.path.lastIndexOf("/")) || "/", name: name.replace(/\.pdf$/i, "") + " (filled).pdf" }, p => { if (p.length) pdf.writeOn(pages.values, pages.marks, p[0]) }) }
    function copy() { if (isPdf) { const t = pages.text(); if (t) { Sys.copyText(t); say("Copied") } } else if (gallery.kind !== "") gallery.copy(picture.turn, picture.flip, picture.crop, picture.tune) }
    function show_() { sliding = !sliding; if (sliding && !full) setFull(true) }
    function draw() { if (!isPdf && gallery.path) Sys.barch(["shot", gallery.path]) }
    function flipNight() { pages.night = !pages.night; Keep.set("night", pages.night) }
    function join() { Sys.pick({ title: "PDFs to put after this one", multiple: true, folder: gallery.path.slice(0, gallery.path.lastIndexOf("/")) || "/", filters: [{ name: "PDFs", only: ["application/pdf"] }], filter: 0 }, paths => { if (paths.length) pdf.join(paths, gallery.path.replace(/\.pdf$/i, "") + " (joined).pdf") }) }
    function toPhone() { phone.send([gallery.path]) }
    function toggleFacts() { facts = !facts; Keep.set("facts", facts); if (facts) gallery.readFacts() }

    // ---- keys
    readonly property bool free: !pages.writing && !signing.opened && !smaller.opened && !finder.activeFocus && !goto_.activeFocus && !menu.opened && !tools.opened && !sure.opened && !phone.opened
    Item {
        id: keys
        focus: true
        Keys.onPressed: e => {
            if (win.isPdf) return
            e.accepted = true
            switch (e.key) {
            case Qt.Key_Right: case Qt.Key_Down: case Qt.Key_PageDown: case Qt.Key_Space: win.step(1); return
            case Qt.Key_Left: case Qt.Key_Up: case Qt.Key_PageUp: case Qt.Key_Backspace: win.step(-1); return
            case Qt.Key_Home: win.openFile(gallery.list[0]); return
            case Qt.Key_End: win.openFile(gallery.list[gallery.list.length - 1]); return
            case Qt.Key_Return: case Qt.Key_Enter: if (picture.cropping) win.save(); return
            }
            e.accepted = false
        }
    }
    Shortcut { sequences: ["Escape"]; enabled: win.free; onActivated: if (win.isPdf && pages.filling) { if (pages.at >= 0) pages.at = -1; else pages.fill(false) } else if (picture.cropping || picture.tuning) picture.reset(); else if (picture.touched) picture.reset(); else if (win.full) win.setFull(false); else if (pages.any) pages.to = null; else win.close() }
    Shortcut { sequences: ["F11", "F"]; enabled: win.free; onActivated: win.setFull(!win.full) }
    Shortcut { sequences: ["F5"]; enabled: win.free && !win.isPdf; onActivated: win.show_() }
    Shortcut { sequences: ["Ctrl++", "Ctrl+=", "+", "="]; enabled: win.free; onActivated: win.isPdf ? pages.nearer(1.2) : picture.nearer(1.25) }
    Shortcut { sequences: ["Ctrl+-", "-"]; enabled: win.free; onActivated: win.isPdf ? pages.nearer(1 / 1.2) : picture.nearer(0.8) }
    Shortcut { sequences: ["Ctrl+0", "0"]; enabled: win.free; onActivated: { if (win.isPdf) pages.setZoom(pages.zoom === 0 ? -1 : 0); else { picture.zoom = 0; picture.off = Qt.point(0, 0) } } }
    Shortcut { sequences: ["Ctrl+1", "1"]; enabled: win.free; onActivated: win.isPdf ? pages.setZoom(1) : picture.zoomTo(1) }
    Shortcut { sequences: ["R"]; enabled: win.free; onActivated: if (win.isPdf) pages.turn = (pages.turn + 1) % 4; else picture.spin(1) }
    Shortcut { sequences: ["Shift+R"]; enabled: win.free; onActivated: if (win.isPdf) pages.turn = (pages.turn + 3) % 4; else picture.spin(-1) }
    Shortcut { sequences: ["M"]; enabled: win.free && !win.isPdf; onActivated: picture.flip = !picture.flip }
    Shortcut { sequences: ["C"]; enabled: win.free && !win.isPdf && picture.ready; onActivated: picture.startCrop() }
    Shortcut { sequences: ["A"]; enabled: win.free && !win.isPdf && picture.ready && gallery.kind === "picture"; onActivated: picture.tuning = !picture.tuning }
    Shortcut { sequences: ["B"]; enabled: win.free && !win.isPdf && picture.tinted; onActivated: picture.before = !picture.before }
    Shortcut { sequences: ["E"]; enabled: win.free && !win.isPdf; onActivated: win.draw() }
    Shortcut { sequences: ["T"]; enabled: win.free && !win.isPdf; onActivated: gallery.readText() }
    Shortcut { sequences: ["S"]; enabled: win.free && win.isPdf && pdf.count > 0; onActivated: pages.fill(true) }
    Shortcut { sequences: ["D"]; enabled: win.free && win.isPdf; onActivated: win.flipNight() }
    Shortcut { sequences: ["I", "F9"]; enabled: win.free; onActivated: win.toggleFacts() }
    Shortcut { sequences: ["Delete"]; enabled: win.free && gallery.path !== ""; onActivated: { if (!(win.isPdf && pages.filling)) gallery.throwAway(); else pages.erase() } }
    Shortcut { sequences: ["Ctrl+C"]; enabled: win.free; onActivated: win.copy() }
    Shortcut { sequences: ["Ctrl+A"]; enabled: win.free && win.isPdf; onActivated: pages.all(pages.current) }
    Shortcut { sequences: ["Ctrl+S"]; onActivated: { if (!win.isPdf) win.save(); else if (pages.touched) win.keepWritten() } }
    Shortcut { sequences: ["Ctrl+Shift+S"]; enabled: !win.isPdf && gallery.path !== ""; onActivated: win.saveAs() }
    Shortcut { sequences: ["Ctrl+O"]; onActivated: win.choose() }
    Shortcut { sequences: ["Ctrl+F"]; enabled: win.isPdf; onActivated: { finder.forceActiveFocus(); finder.selectAll() } }
    Shortcut { sequences: ["Ctrl+G"]; enabled: win.isPdf; onActivated: { goto_.forceActiveFocus(); goto_.selectAll() } }
    Shortcut { sequences: ["F3"]; enabled: win.isPdf; onActivated: pages.show(pages.hit + 1) }
    Shortcut { sequences: ["Shift+F3"]; enabled: win.isPdf; onActivated: pages.show(pages.hit - 1) }
    Shortcut { sequences: ["Ctrl+PgDown", "Ctrl+Right"]; enabled: win.free; onActivated: win.step(1) }
    Shortcut { sequences: ["Ctrl+PgUp", "Ctrl+Left"]; enabled: win.free; onActivated: win.step(-1) }
    Timer { running: win.sliding && win.visible; interval: 4000; repeat: true; onTriggered: win.step(1) }

    Item {
        id: root
        anchors.fill: parent
        DropArea { anchors.fill: parent; onDropped: d => { if (d.hasUrls) win.openFile(decodeURIComponent(String(d.urls[0]).replace(/^file:\/\//, ""))) } }
        ColumnLayout {
            anchors.fill: parent
            spacing: 0
            Rectangle {          // the bar
                visible: !win.full
                Layout.fillWidth: true; implicitHeight: 46
                color: Ui.sunken
                RowLayout {
                    anchors { fill: parent; leftMargin: 10; rightMargin: 10 }
                    spacing: 4
                    Tool { icon: "\u{F0770}"; hint: "Open (Ctrl+O)"; onHit: win.choose() }
                    Tool { visible: gallery.list.length > 1; icon: "\u{F0141}"; hint: win.isPdf ? "The one before (Ctrl+Left)" : "The one before (Left)"; onHit: win.step(-1) }
                    Tool { visible: gallery.list.length > 1; icon: "\u{F0142}"; hint: win.isPdf ? "The next one (Ctrl+Right)" : "The next one (Right)"; onHit: win.step(1) }
                    Txt { Layout.leftMargin: 6; Layout.fillWidth: true; text: win.name; font.bold: true; elide: Text.ElideMiddle }
                    Txt { visible: gallery.list.length > 1; text: gallery.at + 1 + " of " + gallery.list.length; color: Ui.subtext; font.pixelSize: 12 }
                    // of a PDF
                    UiField {
                        id: finder
                        visible: win.isPdf
                        Layout.preferredWidth: 210; implicitHeight: 30
                        placeholderText: "Find (Ctrl+F)"
                        rightPadding: 62
                        onTextChanged: findLater.restart()
                        Keys.onReturnPressed: e => { if (findLater.running) { findLater.stop(); pages.hit = -1; pdf.search(text) } else pages.show(pages.hit + (e.modifiers & Qt.ShiftModifier ? -1 : 1)) }
                        Keys.onEscapePressed: { text = ""; pdf.search(""); win.focusPage() }
                        Timer { id: findLater; interval: 350; onTriggered: { pages.hit = -1; pdf.search(finder.text) } }
                        Txt { anchors { right: parent.right; rightMargin: 9; verticalCenter: parent.verticalCenter } font.pixelSize: 11; color: Ui.subtext; text: finder.text.length < 2 ? "" : pdf.hits.length ? pages.hit + 1 + " / " + pdf.hits.length : pdf.searching ? "…" : "none" }
                    }
                    UiField {
                        id: goto_
                        visible: win.isPdf && pdf.count > 0
                        Layout.preferredWidth: 52; implicitHeight: 30
                        horizontalAlignment: TextInput.AlignHCenter
                        Binding on text { when: !goto_.activeFocus; value: pages.current + 1 }
                        Keys.onReturnPressed: { pages.goTo(parseInt(text) - 1); win.focusPage() }
                        Keys.onEscapePressed: win.focusPage()
                    }
                    Txt { visible: win.isPdf && pdf.count > 0; text: "/ " + pdf.count; color: Ui.subtext }
                    Tool { visible: win.isPdf && pdf.count > 0; icon: "\u{F0DFB}"; hint: pdf.fields.length ? "This is a form: fill and sign it (S)" : "Write on it and sign it (S)"; on: pages.filling; onHit: pages.fill(!pages.filling) }
                    Tool { visible: win.isPdf; icon: "\u{F0594}"; hint: "Dark paper (D)"; on: pages.night; onHit: win.flipNight() }
                    Tool { visible: win.isPdf; icon: "\u{F0279}"; hint: "Pages and contents"; on: pages.side; onHit: { pages.side = !pages.side; Keep.set("side", pages.side) } }
                    // of a picture
                    Txt { visible: !win.isPdf && picture.ready; text: Math.round(picture.scaled * 100) + " %"; color: Ui.subtext; font.pixelSize: 12 }
                    Tool { visible: !win.isPdf; off: !picture.ready; icon: "\u{F0467}"; hint: "Turn (R)"; onHit: picture.spin(1) }
                    Tool { visible: !win.isPdf; off: !picture.ready; icon: "\u{F019E}"; hint: "Crop (C)"; on: picture.cropping; onHit: picture.cropping ? picture.reset() : picture.startCrop() }
                    Tool { visible: !win.isPdf; off: !picture.ready || gallery.kind !== "picture"; icon: "\u{F062E}"; hint: "Light and color (A)"; on: picture.tuning; onHit: picture.tuning = !picture.tuning }
                    Tool { visible: !win.isPdf; off: !picture.ready; icon: "\u{F03EB}"; hint: "Draw on it (E)"; onHit: win.draw() }
                    Tool { visible: !win.isPdf; off: !picture.ready; icon: "\u{F113A}"; hint: "Copy the text in it (T)"; onHit: gallery.readText() }
                    Tool { icon: "\u{F02FD}"; hint: "What it is (I)"; on: win.facts; off: gallery.path === ""; onHit: win.toggleFacts() }
                    Tool { icon: "\u{F0293}"; hint: "Full screen (F11)"; off: gallery.path === ""; onHit: win.setFull(true) }
                    Tool { icon: "\u{F01D9}"; hint: "More"; onHit: win.menuAt(root.width - 270, 48) }
                }
                Line { anchors.bottom: parent.bottom; width: parent.width }
            }
            RowLayout {
                Layout.fillWidth: true; Layout.fillHeight: true
                spacing: 0
                Item {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    PicturePage { id: picture; anchors.fill: parent; visible: !win.isPdf && gallery.kind !== ""; gallery: gallery; onMenu: (x, y) => win.menuAt(x, y + 46) }
                    Connections { target: gallery; function onImproved(light, contrast) { picture.tune = Object.assign({}, picture.tune, { light: light, contrast: contrast }) } }
                    PdfPage { id: pages; anchors.fill: parent; visible: win.isPdf; pdf: pdf; bare: win.full; night: Keep.get("night", false) === true; side: Keep.get("side", true) === true; onMenu: (x, y) => win.menuAt(x, y + 46); onKeep: win.keepWritten(); onSignWanted: signing.open(); onMenuAsked: (l, x, y) => menu.openAt(x, y, l) }
                    Column {          // nothing open
                        visible: gallery.path === ""
                        anchors.centerIn: parent
                        spacing: 14
                        Glyph { anchors.horizontalCenter: parent.horizontalCenter; text: "\u{F02E9}"; font.pixelSize: 54 }
                        Txt { anchors.horizontalCenter: parent.horizontalCenter; text: "Drop a picture or a PDF here"; color: Ui.subtext }
                        UiButton { anchors.horizontalCenter: parent.horizontalCenter; label: "Open…"; primary: true; onClicked: win.choose() }
                        Column {
                            spacing: 2
                            Repeater {
                                model: gallery.path === "" ? Array.from(Keep.get("recent", []) || []) : []
                                Rectangle {
                                    id: old
                                    required property string modelData
                                    width: 460; height: 28; radius: 6
                                    color: oldOver.containsMouse ? Ui.faint : "transparent"
                                    Glyph { x: 8; anchors.verticalCenter: parent.verticalCenter; text: old.modelData.toLowerCase().endsWith(".pdf") ? "\u{F0226}" : "\u{F02E9}"; font.pixelSize: 14 }
                                    Txt { x: 32; width: parent.width - 40; anchors.verticalCenter: parent.verticalCenter; elide: Text.ElideMiddle; text: old.modelData.replace(Sys.home(), "~") }
                                    MouseArea { id: oldOver; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: win.openFile(old.modelData) }
                                }
                            }
                        }
                    }
                    Rectangle {          // what was changed and is not saved
                        visible: picture.touched || picture.cropping || picture.tuning
                        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 16 }
                        width: row.implicitWidth + 24; height: picture.tuning ? 62 : 48; radius: 12
                        color: Ui.raised; border.width: 1; border.color: Ui.surface
                        z: 5
                        MouseArea { anchors.fill: parent }
                        Row {
                            id: row
                            anchors.centerIn: parent
                            spacing: 8
                            Repeater {
                                model: picture.cropping ? [["Free", 0], ["Square", 1], ["16:9", 16 / 9], ["4:3", 4 / 3], ["3:2", 1.5], ["9:16", 9 / 16]] : []
                                UiButton { required property var modelData; anchors.verticalCenter: parent?.verticalCenter; small: true; primary: picture.ratio === modelData[1]; label: modelData[0]; onClicked: picture.shape(modelData[1]) }
                            }
                            Repeater {
                                model: picture.tuning ? [["Light", "light"], ["Contrast", "contrast"], ["Warmth", "warm"], ["Color", "vivid"]] : []
                                Column {
                                    id: knob
                                    required property var modelData
                                    anchors.verticalCenter: parent?.verticalCenter
                                    spacing: 2
                                    Txt { width: 118; text: knob.modelData[0] + "  " + Math.round(picture.tune[knob.modelData[1]] * 100); font.pixelSize: 11; color: Ui.subtext; MouseArea { anchors.fill: parent; onDoubleClicked: picture.setTune(knob.modelData[1], 0) } }
                                    UiSlider { width: 118; from: -1; to: 1; value: picture.tune[knob.modelData[1]]; onMoved: v => picture.setTune(knob.modelData[1], v); onReleased: v => { picture.setTune(knob.modelData[1], v); win.focusPage() } }
                                }
                            }
                            UiButton { visible: picture.tuning; anchors.verticalCenter: parent.verticalCenter; label: "Auto"; tooltip: "What a dark or dull one needs"; onClicked: gallery.improve() }
                            UiButton { visible: picture.tuning; anchors.verticalCenter: parent.verticalCenter; label: "Before"; enabledBtn: picture.tinted; primary: picture.before; tooltip: "As it was, and back (hold B)"; onClicked: picture.before = !picture.before }
                            UiButton { anchors.verticalCenter: parent.verticalCenter; label: "Cancel"; onClicked: picture.reset() }
                            UiButton { anchors.verticalCenter: parent.verticalCenter; label: "Save as…"; enabledBtn: picture.touched; onClicked: win.saveAs() }
                            UiButton { anchors.verticalCenter: parent.verticalCenter; label: "Save"; primary: true; enabledBtn: picture.touched; tooltip: "The one before goes to the trash"; onClicked: win.save() }
                        }
                    }
                }
                Rectangle {
                    visible: win.facts && !win.full && gallery.path !== ""
                    Layout.fillHeight: true; Layout.preferredWidth: 260
                    color: Ui.raised
                    Line { height: parent.height }
                    Column {
                        anchors { fill: parent; margins: 16 }
                        spacing: 9
                        Txt { width: parent.width; text: win.name; font.bold: true; wrapMode: Text.WrapAnywhere; maximumLineCount: 3 }
                        Repeater {
                            model: gallery.facts
                            Column {
                                id: fact
                                required property var modelData
                                width: parent.width
                                Txt { text: fact.modelData.k; color: Ui.subtext; font.pixelSize: 11 }
                                Txt { width: parent.width; text: fact.modelData.v; wrapMode: Text.Wrap; elide: Text.ElideNone }
                            }
                        }
                    }
                }
            }
            Rectangle {          // the folder
                visible: win.strip && !win.full && !win.isPdf && gallery.list.length > 1 && win.height > 500
                Layout.fillWidth: true; implicitHeight: 78
                color: Ui.sunken
                Line { width: parent.width }
                ListView {
                    anchors { fill: parent; margins: 8 }
                    orientation: ListView.Horizontal
                    clip: true
                    spacing: 6
                    model: gallery.list
                    currentIndex: gallery.at
                    highlightMoveDuration: 150
                    preferredHighlightBegin: width / 2 - 31; preferredHighlightEnd: width / 2 + 31
                    highlightRangeMode: ListView.ApplyRange
                    delegate: Rectangle {
                        id: thumb
                        required property string modelData
                        required property int index
                        width: 62; height: 62; radius: 6
                        color: Ui.surface
                        border.width: gallery.at === index ? 2 : 0; border.color: Ui.accent
                        Image { anchors { fill: parent; margins: 3 } asynchronous: true; fillMode: Image.PreserveAspectCrop; clip: true; sourceSize: Qt.size(128, 128); source: "image://thumb/" + encodeURIComponent(thumb.modelData) }
                        MouseArea { id: over; anchors.fill: parent; hoverEnabled: true; onClicked: win.openFile(thumb.modelData) }
                        Tip { text: thumb.modelData.split("/").pop(); when: over.containsMouse }
                    }
                }
            }
        }
        Pop { id: menu; onClosed: win.focusPage() }
        Sure { id: sure; onClosed: win.focusPage() }
        Sheet {          // which pages
            id: tools
            property string what
            function ask(w) { what = w; which.text = pages.current + 1 + "-" + pdf.count; open(); which.forceActiveFocus(); which.selectAll() }
            function run() {
                const stem = gallery.path.replace(/\.pdf$/i, "")
                if (what === "pages") pdf.save(which.text, stem + " (pages " + which.text.replace(/\s/g, "") + ").pdf"); else pdf.pictures(which.text, stem + " (pictures)")
                close()
            }
            title: what === "pages" ? "Some pages to a new PDF" : "Pages as pictures"
            onClosed: win.focusPage()
            UiField { id: which; width: parent.width; implicitHeight: 36; Keys.onReturnPressed: tools.run() }
            Txt { text: "Of 1 to " + pdf.count + ", such as 1-3, 8, 12-. This file stays as it is."; color: Ui.subtext; font.pixelSize: 12 }
            Row { anchors.right: parent.right; spacing: 8; UiButton { label: "Cancel"; onClicked: tools.close() } UiButton { label: "Make it"; primary: true; onClicked: tools.run() } }
        }
        Sheet {
            id: smaller
            title: "A smaller copy"
            onClosed: win.focusPage()
            Txt { width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.subtext; text: "Beside this one, which stays as it is. The longest side, now " + Math.max(picture.full.width, picture.full.height) + ":" }
            Flow { width: parent.width; spacing: 6; Repeater { model: [3840, 2560, 1920, 1280, 800]; UiButton { required property int modelData; label: String(modelData); enabledBtn: modelData < Math.max(picture.full.width, picture.full.height); onClicked: { smaller.close(); const dot = win.name.lastIndexOf("."), dir = gallery.path.slice(0, gallery.path.lastIndexOf("/") + 1); gallery.save(picture.turn, picture.flip, picture.crop, picture.tune, modelData, dir + win.name.slice(0, dot) + " (" + modelData + ")" + (/\.(png|jpe?g|webp)$/i.test(win.name) ? win.name.slice(dot) : ".jpg")); picture.reset() } } } }
        }
        Sheet {          // the signature: drawn here, or on paper in a photo
            id: signing
            width: 560
            title: "Your signature"
            property var strokes: []
            onOpened: { strokes = []; pad.requestPaint() }
            onClosed: win.focusPage()
            Txt { width: parent.width; wrapMode: Text.Wrap; elide: Text.ElideNone; color: Ui.subtext; text: "Draw it, or sign a white paper and take a photo of it: the paper is taken away. It is kept only on this machine." }
            Rectangle {
                width: parent.width; height: 190; radius: 8; color: "white"
                Rectangle { x: 30; y: 142; width: parent.width - 60; height: 1; color: "#c8c8c8" }
                Canvas {
                    id: pad
                    anchors.fill: parent
                    onPaint: { const c = getContext("2d"); c.clearRect(0, 0, width, height); c.strokeStyle = "#101c5c"; c.lineWidth = 3; c.lineCap = c.lineJoin = "round"; for (const s of signing.strokes) { c.beginPath(); c.moveTo(s[0].x, s[0].y); for (const p of s) c.lineTo(p.x, p.y); if (s.length === 1) c.lineTo(s[0].x + 0.1, s[0].y); c.stroke() } }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.CrossCursor; onPressed: e => { signing.strokes.push([{ x: e.x, y: e.y }]); signing.strokesChanged(); pad.requestPaint() } onPositionChanged: e => { signing.strokes[signing.strokes.length - 1].push({ x: e.x, y: e.y }); pad.requestPaint() } }
                }
            }
            Row {
                anchors.right: parent.right; spacing: 8
                UiButton { label: "From a photo…"; onClicked: { signing.close(); Sys.pick({ title: "A photo of the signature", folder: Sys.home() + "/Pictures", filters: [{ name: "Pictures", only: ["image/*"] }], filter: 0 }, p => { if (p.length) { pdf.signFrom(p[0]); pages.tool = "sign" } }) } }
                UiButton { label: "Clear"; enabledBtn: signing.strokes.length > 0; onClicked: { signing.strokes = []; pad.requestPaint() } }
                UiButton { label: "Keep it"; primary: true; enabledBtn: signing.strokes.length > 0; onClicked: { pdf.sign(signing.strokes, 3); pages.tool = "sign"; signing.close() } }
            }
        }
        Phone { id: phone; onClosed: win.focusPage() }
        Toast { id: toast; lift: 100 }
    }
}
