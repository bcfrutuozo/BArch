// pick.js: which wallpaper a mode shows. The bar and the lock screen (another program: lock/pick.js is a link) work it
// out by themselves, and so does Windows (control/src/themetray/scenepick.h, the same rule): nobody has to write the
// current one down for the others.
// choice: a scene's id, or "rotate" (also anything unknown): every scene of the side in turn, `minutes` each, by the clock,
// without the ones the user took out of the rotation (`turn: false`), unless that is all of them.
.pragma library

function side(scenes, dark) { return scenes.filter(s => s.side === (dark ? "dark" : "light")) }

function scene(catalog, choice, dark, ms) {
    const own = side(catalog.scenes || [], dark)
    if (own.length === 0) return ""
    if (own.some(s => s.id === choice)) return choice
    const some = own.filter(s => s.turn !== false), turns = some.length ? some : own
    return turns[Math.floor(ms / 60000 / (catalog.minutes || 30)) % turns.length].id
}

// wallpaper.json: {"desktop": {"dark": choice, "light": choice}, "lock": the same}; what is missing rotates
function choices(text) {
    let o = {}
    try { o = JSON.parse(text) } catch (e) { console.warn("wallpapers: invalid wallpaper.json:", e) }
    const one = v => ({ dark: (v && typeof v.dark === "string" && v.dark) || "rotate", light: (v && typeof v.light === "string" && v.light) || "rotate" })
    return { desktop: one(o.desktop), lock: one(o.lock) }
}
