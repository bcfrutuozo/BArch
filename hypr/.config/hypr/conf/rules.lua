-- Regras de janela, layer e workspace
-- https://wiki.hypr.land/Configuring/Basics/Window-Rules/
-- https://wiki.hypr.land/Configuring/Basics/Workspace-Rules/

local suppressMaximizeRule = hl.window_rule({
    -- Ignora pedidos de maximizar vindos dos apps
    name  = "suppress-maximize-events",
    match = { class = ".*" },

    suppress_event = "maximize",
})
-- suppressMaximizeRule:set_enabled(false)

hl.window_rule({
    -- Corrige problemas de arrasto no XWayland
    name  = "fix-xwayland-drags",
    match = {
        class      = "^$",
        title      = "^$",
        xwayland   = true,
        float      = true,
        fullscreen = false,
        pin        = false,
    },

    no_focus = true,
})

hl.window_rule({
    name  = "move-hyprland-run",
    match = { class = "hyprland-run" },

    move  = "20 monitor_h-120",
    float = true,
})

hl.window_rule({
    -- Não deixa o hypridle agir enquanto houver janela em tela cheia
    name  = "idle-inhibit-fullscreen",
    match = { class = ".*" },

    idle_inhibit = "fullscreen",
})

hl.window_rule({
    -- Apps que seguram o hypridle (sem bloqueio nem tela apagada) enquanto
    -- tiverem uma janela aberta, em tela cheia ou não: Parsec (sessão remota,
    -- o teclado e o mouse vão pra outra máquina, então o idle daqui não vê uso).
    name  = "idle-inhibit-apps",
    match = { class = "^(parsecd)$" },

    idle_inhibit = "always",
})

hl.window_rule({
    -- Battle.net (launcher e janelas dele, como login e avisos) sempre flutuante.
    -- O WoW tem outra class (wow.exe) e continua no tiling normal.
    name  = "battlenet-float",
    match = { class = "^battle\\.net\\.exe$" },

    float = true,
})

hl.window_rule({
    -- Janela principal do launcher: centralizada e num tamanho confortável
    name  = "battlenet-launcher-size",
    match = { class = "^battle\\.net\\.exe$", title = "^Battle\\.net$" },

    size   = "1280 800",
    center = true,
})

hl.window_rule({
    -- UNIGINE Superposition launcher (Qt5 under XWayland, frameless): floating and
    -- centered. Its giant off-screen window came from Qt scaling, fixed in games/'s
    -- Superposition.desktop; a size here only makes it fight back.
    name  = "superposition-launcher",
    match = { class = "^UNIGINE Superposition" },

    float  = true,
    center = true,
})

hl.window_rule({
    -- Resident Evil 2 (RE:ENHANCE / Classic REbirth): o jogo deixa o alpha do frame
    -- zerado; no monitor HDR (10 bits) o Hyprland respeita esse alpha e a janela some
    -- (fica preta). Forçar opaca faz ignorar o alpha, como no monitor sRGB.
    name  = "re2-opaque",
    match = { class = "^(steam_app_4249110|bio2\\.exe)$" },

    opaque  = true,
    no_blur = true,
})

-- WhatsApp (barch-whatsapp, `barch whatsapp`): nasce escondido na bandeja, sem piscar no login; o
-- serviço o traz para o workspace atual quando você pede (bin/.local/lib/barch/whatsapp.py).
hl.window_rule({
    name  = "whatsapp-tray",
    match = { class = ".*web\\.whatsapp\\.com.*" },

    workspace = "special:minimized silent",
})

-- Chromium browsers blinked in a line under the address bar: at scale 1.5 the seam between toolbar and
-- page falls on half a pixel and comes half transparent, in a window that says it is opaque. Hyprland
-- then draws no wallpaper (nor blur) behind it, so the row was gray, and right only in some frames.
-- Any opacity under 1 makes it always draw what is behind; without blur nothing is left to change between frames.
-- 0.99999 and not 0.999: on the HDR monitor a thousandth of a bright wallpaper still showed over a black page.
hl.window_rule({
    name  = "browser-seam",
    match = { class = "^(brave|chromium|helium).*" },

    opacity = "0.99999 0.99999 1.0",
    no_blur = true,
})

-- Picture-in-Picture (Brave/Chromium e Firefox): flutuando, por cima de tudo,
-- em todos os workspaces, no canto inferior direito.
hl.window_rule({
    name  = "pip",
    match = { title = "^Picture[- ]in[- ][Pp]icture$" },

    float             = true,
    pin               = true,          -- segue você em todos os workspaces
    keep_aspect_ratio = true,
    no_initial_focus  = true,          -- não rouba o foco ao abrir
    size  = "480 270",
    move  = "monitor_w-500 monitor_h-290",
})

-- Os aplicativos do BArch entram no lado a lado como qualquer janela (Super+F solta). Os de control/ têm a classe
-- barch-<nome>, os do Quickshell só o título.
hl.window_rule({
    name  = "barch-programs",
    match = { class = "^barch-(control|files|view|shot|monitor|notes|disks|armory)$" },
    tile  = true,
})
hl.window_rule({
    name  = "barch-programs-quickshell",
    match = { title = "^BArch (Player|Clip|Mixer|palettes)$" },
    tile  = true,
})
-- A capture of BArch Shot kept on the screen: over everything, on every workspace, the size it asks for (control/src/pin)
hl.window_rule({
    name  = "barch-pin",
    match = { class = "^barch-pin$" },
    float            = true,
    pin              = true,
    no_initial_focus = true,
    move             = "max(10,cursor_x-window_w) max(50,cursor_y-window_h)",          -- over the area it was taken from
})
-- BArch Files as another program's "open" or "save" dialog (control/src/files/pick.h)
hl.window_rule({
    name  = "barch-files-picker",
    match = { class = "^barch-files-picker$" },
    float  = true,
    center = true,
    size   = "1200 760",
})
-- Diálogos de arquivo: flutuando e centralizados, num tamanho fixo.
hl.window_rule({
    name  = "file-dialogs",
    match = { title = "^(Open|Save|Open File|Save File|Save As|Open Files|Open Folder|Select Folder|Select File|Choose Files?|File Upload)$" },

    float  = true,
    center = true,
    size   = "1100 700",
})

-- Diálogos que passam pelo portal do GTK (alguns apps abrem o seletor por ele)
hl.window_rule({
    name  = "portal-dialogs",
    match = { class = "^xdg-desktop-portal-gtk$" },

    float  = true,
    center = true,
    size   = "1100 700",
})

-- Layer rules também retornam um handle
-- local overlayLayerRule = hl.layer_rule({
--     name  = "no-anim-overlay",
--     match = { namespace = "^my-overlay$" },
--     no_anim = true,
-- })
-- overlayLayerRule:set_enabled(false)

-- "Smart gaps" (sem gaps com uma janela só). Descomente tudo para usar.
-- hl.workspace_rule({ workspace = "w[tv1]", gaps_out = 0, gaps_in = 0 })
-- hl.workspace_rule({ workspace = "f[1]",   gaps_out = 0, gaps_in = 0 })
-- hl.window_rule({
--     name  = "no-gaps-wtv1",
--     match = { float = false, workspace = "w[tv1]" },
--     border_size = 0,
--     rounding    = 0,
-- })
-- hl.window_rule({
--     name  = "no-gaps-f1",
--     match = { float = false, workspace = "f[1]" },
--     border_size = 0,
--     rounding    = 0,
-- })
