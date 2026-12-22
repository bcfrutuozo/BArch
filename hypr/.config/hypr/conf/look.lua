-- Aparência estrutural: espaçamento, layout, animações.
-- Cores, bordas, sombra e blur ficam em themes/.
-- https://wiki.hypr.land/Configuring/Basics/Variables/

hl.config({
    general = {
        gaps_in  = 5,
        gaps_out = 20,

        -- true permite redimensionar arrastando bordas e gaps
        resize_on_border = false,

        -- Ver https://wiki.hypr.land/Configuring/Advanced-and-Cool/Tearing/ antes de ligar
        allow_tearing = false,

        layout = "dwindle",
    },

    animations = {
        enabled = true,
    },

    -- Wobble: windows deform like jelly while being dragged or resized (Hyprland 0.57+).
    -- Defaults are shown; raise intensity for more wobble, damping to settle faster.
    decoration = {
        wobble = {
            enabled   = true,
            mesh      = 12,     -- vertices per edge
            stiffness = 200,
            damping   = 12,
            mass      = 1,
            intensity = 0.2,    -- impulse multiplier (0 to 2)
        },
    },
})

-- Curvas e animações
-- https://wiki.hypr.land/Configuring/Advanced-and-Cool/Animations/
hl.curve("easeOutQuint",   { type = "bezier", points = { {0.23, 1},    {0.32, 1}    } })
hl.curve("easeInOutCubic", { type = "bezier", points = { {0.65, 0.05}, {0.36, 1}    } })
hl.curve("linear",         { type = "bezier", points = { {0, 0},       {1, 1}       } })
hl.curve("almostLinear",   { type = "bezier", points = { {0.5, 0.5},   {0.75, 1}    } })
hl.curve("quick",          { type = "bezier", points = { {0.15, 0},    {0.1, 1}     } })

hl.curve("easy",           { type = "spring", mass = 1, stiffness = 238.1191, damping = 24.21279333 })

hl.animation({ leaf = "global",        enabled = true,  speed = 10,   bezier = "default" })
hl.animation({ leaf = "border",        enabled = true,  speed = 5.39, bezier = "easeOutQuint" })
hl.animation({ leaf = "windows",       enabled = true,  speed = 4.79, spring = "easy" })
hl.animation({ leaf = "windowsIn",     enabled = true,  speed = 4.1,  spring = "easy",         style = "popin 87%" })
hl.animation({ leaf = "windowsOut",    enabled = true,  speed = 1.49, bezier = "linear",       style = "popin 87%" })
hl.animation({ leaf = "fadeIn",        enabled = true,  speed = 1.73, bezier = "almostLinear" })
hl.animation({ leaf = "fadeOut",       enabled = true,  speed = 1.46, bezier = "almostLinear" })
hl.animation({ leaf = "fade",          enabled = true,  speed = 3.03, bezier = "quick" })
hl.animation({ leaf = "layers",        enabled = true,  speed = 3.81, bezier = "easeOutQuint" })
hl.animation({ leaf = "layersIn",      enabled = true,  speed = 4,    bezier = "easeOutQuint", style = "fade" })
hl.animation({ leaf = "layersOut",     enabled = true,  speed = 1.5,  bezier = "linear",       style = "fade" })
hl.animation({ leaf = "fadeLayersIn",  enabled = true,  speed = 1.79, bezier = "almostLinear" })
hl.animation({ leaf = "fadeLayersOut", enabled = true,  speed = 1.39, bezier = "almostLinear" })
hl.animation({ leaf = "workspaces",    enabled = true,  speed = 1.94, bezier = "almostLinear", style = "fade" })
hl.animation({ leaf = "workspacesIn",  enabled = true,  speed = 1.21, bezier = "almostLinear", style = "fade" })
hl.animation({ leaf = "workspacesOut", enabled = true,  speed = 1.94, bezier = "almostLinear", style = "fade" })
hl.animation({ leaf = "zoomFactor",    enabled = true,  speed = 7,    bezier = "quick" })

-- Layouts
-- https://wiki.hypr.land/Configuring/Layouts/Dwindle-Layout/
hl.config({
    dwindle = {
        preserve_split = true,
    },
})

-- Barra de abas dos grupos (Super+G): o padrão (14 px, fonte 8) some em 4K com escala 2.
-- Cores e texto vêm do tema (theme/Theme.qml); a roda do mouse sobre a barra troca de aba
hl.config({
    group = {
        groupbar = {
            height             = 22,
            font_size          = 11,
            font_weight_active = "bold",
            text_padding       = 8,
            indicator_height   = 0,
            gaps_in            = 4,
            gaps_out           = 4,
            rounding           = 6,
            gradients          = true,
            gradient_rounding  = 6,
            scrolling          = true,
            middle_click_close = true,
        },
    },
})

-- https://wiki.hypr.land/Configuring/Layouts/Master-Layout/
hl.config({
    master = {
        new_status = "master",
    },
})

-- https://wiki.hypr.land/Configuring/Layouts/Scrolling-Layout/
hl.config({
    scrolling = {
        fullscreen_on_one_column = true,
    },
})

-- Misc
hl.config({
    misc = {
        -- Nada do Hyprland atrás do nosso wallpaper (a barra é quem o desenha): ao entrar, até ela abrir, e ao sair,
        -- depois que ela fecha, a tela fica preta. O tema também manda preto (background_color em Theme.qml)
        force_default_wallpaper  = 0,
        disable_hyprland_logo    = true,
        disable_splash_rendering = true,
        background_color         = "rgba(000000ff)",
        font_family = "SF Pro Display",
        -- Se o programa de bloqueio morrer, a sessão continua travada (tela vermelha) e isto
        -- permite subir outro bloqueio no lugar: scripts/lock.sh inicia o lock de novo (Super+Ctrl+Alt+L)
        allow_session_lock_restore = true,
    },
})
