#!/usr/bin/env python3
"""Papéis de parede minimalistas, uma versão por paleta do tema, em várias cenas.

Uso: make_wallpapers.py <pasta> [-p PALETA]... [cena ...]
                                 as cenas pedidas (ou todas) nas paletas pedidas (por padrão
                                 dracula e latte, o par inicial do Theme.qml); --all = as 12
     make_wallpapers.py <pasta> boot      imagens da tela de boot (Limine e Plymouth)
     make_wallpapers.py <pasta> lock      só as versões lock/thumb (a partir das já geradas)
     make_wallpapers.py <pasta> list      cenas e paletas disponíveis

As paletas (os 10 tons de cada uma) são lidas do theme/palettes.json do bar, que é a fonte única;
cada cena deriva todas as suas cores desses tons, então uma paleta escura rende a noite (lua,
estrelas) e uma clara rende o dia (sol). Cada cena vai para <pasta>/<paleta>/<cena>/:
  primary.png          3840x2160 (paisagem, AW3225QF)
  secondary.png        2160x3840 (retrato, P2723QE)
  primary-lock.png     960x540, já desfocada (e 10% mais escura nas paletas escuras)
  secondary-lock.png   540x960, idem
  thumb.png            480x270, miniatura do seletor (launcher "b ")
<pasta>/<paleta>/scenes.json lista as cenas prontas daquela paleta e <pasta>/scenes.json o
catálogo (todas as cenas, com label e descrição, e as paletas já renderizadas).

As versões "lock" são o que a tela de bloqueio (quickshell/lock) mostra: desfocar o PNG 4K na
hora custava ~100 ms de decodificação mais o blur na GPU a cada bloqueio; um PNG pequeno já
desfocado decodifica em poucos milissegundos.

O bar (quickshell/wallpaper/Wallpapers.qml) usa a pasta da paleta em uso (Theme.flavor) e manda
gerar aqui, em segundo plano, a de uma paleta que ainda não existe; a cena de cada lado fica em
~/.local/state/quickshell/wallpaper.json ({"desktop": "...", "lock": "..."}).
"""
import argparse
import colorsys
import json
import os
import re
import shutil
import sys
from concurrent.futures import ProcessPoolExecutor

import numpy as np
from PIL import Image, ImageDraw, ImageEnhance, ImageFilter

RNG_SEED = 7
LANDSCAPE = (3840, 2160)
PORTRAIT = (2160, 3840)
PALETTES_JSON = os.path.join(os.path.dirname(os.path.realpath(__file__)), "..", "quickshell", ".config", "quickshell", "theme", "palettes.json")
DEFAULT_PALETTES = ("dracula", "latte")

WHITE = np.array([255, 255, 255], dtype=np.float32)
BLACK = np.array([0, 0, 0], dtype=np.float32)


def hexrgb(h):
    h = h.lstrip("#")
    return np.array([int(h[i:i + 2], 16) for i in (0, 2, 4)], dtype=np.float32)


def mix(a, b, t):
    return a * (1 - t) + b * t


def lighten(c, f):
    """Multiplica a luminosidade (HLS) por f."""
    h, l, s = colorsys.rgb_to_hls(*(np.clip(c, 0, 255) / 255))
    r, g, b = colorsys.hls_to_rgb(h, min(1.0, l * f), s)
    return np.array([r, g, b], dtype=np.float32) * 255


def at_least(c, l, s=0.0):
    """A mesma cor com luminosidade (HLS) de pelo menos l e saturação de pelo menos s: sol e luzes
    nas paletas de amarelo escuro ou acinzentado."""
    h, cl, sat = colorsys.rgb_to_hls(*(np.clip(c, 0, 255) / 255))
    r, g, b = colorsys.hls_to_rgb(h, max(cl, l), max(sat, s))
    return np.array([r, g, b], dtype=np.float32) * 255


def lightness(c):
    return colorsys.rgb_to_hls(*(np.clip(c, 0, 255) / 255))[1]


# ============================================================ paletas (do palettes.json)

TONES = {"crust", "base", "surface", "overlay", "subtext", "text", "accent", "green", "yellow", "red"}


def load_palettes(path=PALETTES_JSON):
    """Lê theme/palettes.json do bar: id → {tom: "#hex", ansi: [8 cores regulares] | None}."""
    with open(path) as f:
        data = json.load(f)
    out = {}
    for pid, q in data.items():
        if not isinstance(q, dict) or not TONES <= set(q):
            continue
        tones = {k: q[k] for k in TONES}
        ansi = q.get("ansi")
        tones["ansi"] = ansi.get("regular") if isinstance(ansi, dict) else None
        out[pid] = tones
    if not out:
        raise SystemExit(f"no palettes in {path}")
    return out


class Pal:
    """Os tons de uma paleta e tudo que as cenas derivam deles (céu, astro, rampas)."""

    def __init__(self, pid, tones, boot=False):
        self.id = pid
        for k in ("crust", "base", "surface", "overlay", "subtext", "text", "accent", "green", "yellow", "red"):
            setattr(self, k, hexrgb(tones[k]))
        self.dark = lightness(self.base) < 0.5
        ansi = tones.get("ansi")
        if ansi and len(ansi) >= 8:
            self.pink, self.cyan = hexrgb(ansi[5]), hexrgb(ansi[6])
        else:
            self.pink = mix(self.red, self.accent, 0.5)
            self.cyan = mix(self.green, self.accent, 0.55)
        self.orange = mix(self.yellow, self.red, 0.45)
        if self.dark:
            self.sky_top = mix(self.crust, BLACK, 0.25)
            self.sky_mid = self.base
            self.sky_horizon = mix(self.surface, self.accent, 0.22)
            self.glow = self.accent
            self.orb = mix(self.text, WHITE, 0.3)
            self.orb_glow = self.accent
            self.stars, self.orb_alpha = True, 0.82
        else:                                   # nas claras, crust é o tom MAIS claro
            self.sky_top = mix(self.surface, self.accent, 0.12)
            self.sky_mid = mix(self.base, WHITE, 0.35)
            self.sky_horizon = mix(self.crust, self.yellow, 0.18)
            sun = lighten(self.yellow, 1.5)                 # os amarelos claros são escuros (contraste)
            self.glow = lighten(self.orange, 1.25)
            self.orb = mix(WHITE, sun, 0.45)
            self.orb_glow = lighten(mix(self.yellow, self.red, 0.3), 1.3)
            self.stars, self.orb_alpha = False, 0.95
        if boot:                                # tela de boot: a mesma noite, mais escura
            for k in ("sky_top", "sky_mid", "sky_horizon"):
                setattr(self, k, mix(getattr(self, k), BLACK, 0.3))
            self.orb = mix(self.orb, BLACK, 0.1)
            self.orb_alpha = 0.7
        self.boot = boot

    def ramp(self, n, far, near):
        return [mix(far, near, i / max(n - 1, 1)) for i in range(n)]

    # ---- rampas por cena: longe → perto ----
    def mountains(self, n=5):
        if self.dark:
            far, near = lighten(mix(self.surface, self.accent, 0.3), 1.15), mix(self.crust, BLACK, 0.25)
            if self.boot:
                far, near = mix(far, BLACK, 0.3), mix(near, BLACK, 0.3)
        else:
            far, near = lighten(mix(self.surface, self.accent, 0.1), 1.04), mix(self.subtext, self.accent, 0.25)
        return self.ramp(n, far, near)

    def water(self):
        """(longe, perto, camadas de onda, crista)"""
        if self.dark:
            far = mix(mix(self.base, self.cyan, 0.25), self.accent, 0.08)
            near = mix(self.crust, BLACK, 0.3)
            layers = self.ramp(7, mix(self.surface, self.cyan, 0.22), mix(self.crust, self.cyan, 0.08))
            return far, near, layers, self.cyan
        far = lighten(mix(self.surface, self.cyan, 0.35), 1.08)
        near = mix(self.text, self.cyan, 0.4)
        return far, near, self.ramp(7, mix(far, self.cyan, 0.1), mix(near, self.cyan, 0.15)), self.crust

    def sand(self):
        if self.dark:
            return self.ramp(4, lighten(mix(self.surface, self.accent, 0.4), 1.2), mix(self.crust, self.accent, 0.1))
        return self.ramp(4, mix(self.crust, self.yellow, 0.3), mix(self.surface, self.orange, 0.5))

    def trees(self):
        if self.dark:
            return self.ramp(4, mix(self.base, self.green, 0.10), mix(self.crust, BLACK, 0.3))
        return self.ramp(4, mix(self.overlay, self.green, 0.15), mix(self.text, self.green, 0.2))

    def far_hills(self, n=2):
        if self.dark:
            return self.ramp(n, mix(self.surface, self.accent, 0.25), mix(self.base, self.accent, 0.15))
        return self.ramp(n, mix(self.surface, self.accent, 0.1), mix(self.overlay, self.accent, 0.15))

    def city(self):
        if self.dark:
            return self.ramp(3, mix(self.surface, self.accent, 0.2), mix(self.crust, BLACK, 0.2))
        return self.ramp(3, mix(self.surface, self.accent, 0.08), mix(self.subtext, self.accent, 0.1))

    def hills(self):
        if self.dark:
            return self.ramp(4, mix(self.surface, self.green, 0.25), mix(self.crust, self.green, 0.08))
        return self.ramp(4, mix(self.crust, self.green, 0.3), mix(self.subtext, self.green, 0.4))

    def mesa(self):
        if self.dark:
            return self.ramp(4, mix(self.surface, self.red, 0.3), mix(self.crust, self.red, 0.08))
        return self.ramp(4, mix(self.crust, self.orange, 0.35), mix(self.subtext, self.orange, 0.55))

    def ground(self, n=2):
        """cume baixo (aurora)"""
        if self.dark:
            return self.ramp(n, mix(self.base, BLACK, 0.2), mix(self.crust, BLACK, 0.4))
        return self.ramp(n, mix(self.surface, self.accent, 0.1), mix(self.overlay, self.accent, 0.1))


# ============================================================ desenho

def value_noise_1d(n, octaves, rng, base_period):
    """Ruído suave 1D (soma de oitavas com interpolação cosseno)."""
    out = np.zeros(n, dtype=np.float64)
    amp, period, total = 1.0, base_period, 0.0
    x = np.arange(n)
    for _ in range(octaves):
        pts = rng.uniform(-1, 1, int(n / period) + 3)
        xi = x / period
        i0 = np.floor(xi).astype(int)
        f = xi - i0
        f = (1 - np.cos(f * np.pi)) / 2
        out += amp * (pts[i0] * (1 - f) + pts[i0 + 1] * f)
        total += amp
        amp *= 0.5
        period /= 2.0
    return out / total


def noise2d(rng, W, H, octaves, base_period):
    """Ruído suave 2D (-1..1): grades aleatórias ampliadas com bicúbica, somadas em oitavas."""
    out = np.zeros((H, W), dtype=np.float32)
    amp, period, total = 1.0, float(base_period), 0.0
    for _ in range(octaves):
        gw, gh = int(W / period) + 2, int(H / period) + 2
        grid = Image.fromarray(rng.uniform(-1, 1, (gh, gw)).astype(np.float32), "F")
        out += amp * np.asarray(grid.resize((W, H), Image.BICUBIC))
        total += amp
        amp *= 0.5
        period /= 2.0
    return out / total


class Canvas:
    """Uma imagem em construção: céu, astro, estrelas e camadas preenchidas até a base."""

    def __init__(self, P, W, H, portrait, horizon):
        self.P = P
        self.dark = P.dark
        self.W, self.H, self.portrait, self.horizon = W, H, portrait, horizon
        self.rng = np.random.default_rng(RNG_SEED)
        self.ys = np.linspace(0, 1, H, dtype=np.float32)[:, None]
        self.xs = np.linspace(0, 1, W, dtype=np.float32)[None, :]
        self.y = np.arange(H, dtype=np.float32)[:, None]     # em pixels
        t1 = np.clip(self.ys / max(horizon, 1e-3), 0, 1)
        sky = np.where(
            (t1 < 0.55)[..., None],
            mix(P.sky_top, P.sky_mid, (t1 / 0.55)[..., None]),
            mix(P.sky_mid, P.sky_horizon, np.clip((t1 - 0.55) / 0.45, 0, 1)[..., None] ** 1.6),
        )
        self.img = np.broadcast_to(sky, (H, W, 3)).copy()

    def flat(self, color):
        self.img = np.broadcast_to(color, self.img.shape).copy()

    def glow(self, strength=None, sigma=0.16, color=None, at=None):
        if strength is None:
            strength = 0.10 if self.dark else 0.07
        gy = np.exp(-((self.ys - (self.horizon if at is None else at)) / sigma) ** 2)
        self.img = mix(self.img, color if color is not None else self.P.glow, (gy * strength)[..., None])

    def stars(self, density=9000, below=None):
        if not self.P.stars:
            return
        W, H, rng = self.W, self.H, self.rng
        n = int(W * H / density)
        sx = rng.integers(0, W, n)
        sy = (rng.beta(1.2, 2.6, n) * H * (self.horizon if below is None else below) * 0.95).astype(int)
        bright = rng.uniform(0.12, 0.55, n) ** 1.5
        for x, y, b in zip(sx, sy, bright):
            r = 1 if b < 0.3 else 2
            y0, y1, x0, x1 = max(0, y - r), min(H, y + r + 1), max(0, x - r), min(W, x + r + 1)
            yy, xx = np.mgrid[y0:y1, x0:x1]
            d = np.sqrt((yy - y) ** 2 + (xx - x) ** 2)
            a = np.clip(1 - d / (r + 0.5), 0, 1)[..., None] * b
            self.img[y0:y1, x0:x1] = mix(self.img[y0:y1, x0:x1], self.P.orb, a)

    def orb(self, cx, cy, radius, halo=None):
        """Lua / sol: raio em fração da altura (paisagem) ou da largura (retrato)."""
        W, H, P = self.W, self.H, self.P
        scale = W if self.portrait else H
        dx = (self.xs - cx) * (W / scale)
        dy = (self.ys - cy) * (H / scale)
        d = np.sqrt(dx ** 2 + dy ** 2) / radius
        if halo is None:
            halo = 0.20 if self.dark else 0.30
        self.img = mix(self.img, P.orb_glow, (np.exp(-np.clip(d - 1, 0, None) * 1.6) * halo)[..., None])
        disc = np.clip((1.0 - d) * radius * scale * 0.6, 0, 1)
        self.img = mix(self.img, P.orb, (disc * P.orb_alpha)[..., None])

    def ridge(self, base, amp, period, octaves=5, wobble=0.0, phase=0.0):
        n = value_noise_1d(self.W, octaves, self.rng, period)
        r = base - amp * (0.55 + n)
        if wobble:
            r = r - self.H * wobble * np.sin(np.linspace(0, np.pi * 1.3, self.W) + phase)
        return r

    def fill(self, ridge, c, fog=0.18, fog_dark=None, haze=0.0, shade=None):
        """Preenche abaixo de `ridge` com a cor c; névoa na base (puxa para a cor do céu no
        horizonte) e `haze` para as camadas distantes. `shade` (por coluna, -1..1) clareia/escurece."""
        y = self.y
        cover = np.clip(y - ridge[None, :] + 0.5, 0, 1)
        col = np.broadcast_to(c, (1, 1, 3))
        if fog:
            if fog_dark is None:
                fog_dark = 0.86 if self.dark else 0.93
            f = np.clip((y - ridge[None, :]) / (self.H * fog), 0, 1)
            col = mix(c, c * fog_dark, f[..., None])
        if shade is not None:
            depth = np.exp(-np.clip(y - ridge[None, :], 0, None) / (self.H * 0.12))
            col = col * (1 + shade[None, :, None] * depth[..., None])
        if haze:
            col = mix(col, self.P.sky_horizon, haze)
        self.img = mix(self.img, col, cover[..., None])

    def finish(self):
        img = self.img + self.rng.uniform(-0.6, 0.6, self.img.shape).astype(np.float32)
        return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), "RGB")


# ============================================================ cenas

def scene_mountains(P, W, H, portrait, horizon=None, orb=None, orb_radius=None):
    """Montanhas em camadas (a cena original; também a da tela de boot)."""
    c = Canvas(P, W, H, portrait, horizon or (0.60 if portrait else 0.52))
    c.glow()
    c.stars()
    cx, cy = orb or ((0.70, 0.22) if portrait else (0.74, 0.24))
    c.orb(cx, cy, orb_radius or (0.085 if portrait else 0.055))
    layers = P.mountains()
    nl = len(layers)
    for i, col in enumerate(layers):
        k = i / (nl - 1)
        base = H * (c.horizon + k * (0.30 if portrait else 0.36))
        amp = H * (0.13 - 0.045 * k) * (0.75 if portrait else 1.0)
        r = c.ridge(base, amp, W * (0.45 - 0.22 * k))
        r = r - H * 0.02 * np.sin(np.linspace(0, np.pi * (1.3 + i * 0.4), W) + i)
        c.fill(r, col, haze=(1 - k) * 0.22)
    return c.finish()


def scene_waves(P, W, H, portrait):
    """Mar aberto: ondas em camadas e o reflexo da lua / do sol na água."""
    c = Canvas(P, W, H, portrait, 0.56 if portrait else 0.50)
    c.glow(0.14 if c.dark else 0.10, sigma=0.10)
    c.stars()
    cx, cy, r = (0.5, 0.26, 0.09) if portrait else (0.62, 0.27, 0.06)
    c.orb(cx, cy, r)
    far, near, layers, crest = P.water()
    water = np.clip((c.ys - c.horizon) / (1 - c.horizon), 0, 1)
    sea = mix(far, near, (water ** 0.8)[..., None])
    c.img = np.where((c.ys >= c.horizon)[..., None], np.broadcast_to(sea, c.img.shape), c.img)
    nl = len(layers)
    for i, col in enumerate(layers):
        k = i / (nl - 1)
        base = H * (c.horizon + 0.004 + (k ** 1.3) * (1 - c.horizon - 0.04))
        amp = H * (0.002 + 0.014 * k)
        rr = c.ridge(base, amp, W * (0.10 - 0.05 * k), octaves=3)
        rr = rr - amp * 0.35 * np.sin(np.linspace(0, 2 * np.pi * (4 + 2 * i), W) * (1 + 0.1 * value_noise_1d(W, 2, c.rng, W * 0.2)) + i * 1.7)
        c.fill(rr, col, fog=0)
        line = np.clip(1 - np.abs(c.y - rr[None, :]) / (1.0 + 2.0 * k), 0, 1) * (0.05 + 0.10 * k)
        c.img = mix(c.img, crest, line[..., None])
    depth = np.clip((c.ys - c.horizon) / (1 - c.horizon), 0, 1)
    width = (0.012 if portrait else 0.018) + 0.10 * depth
    path = np.exp(-((c.xs - cx) / width) ** 2) * np.exp(-depth * 1.4) * (c.ys >= c.horizon)
    shimmer = 0.45 + 0.55 * (0.5 + 0.5 * value_noise_1d(H, 3, c.rng, 24))[:, None]
    c.img = mix(c.img, P.orb_glow if c.dark else P.orb, (path * shimmer * (0.42 if c.dark else 0.38))[..., None])
    return c.finish()


def scene_dunes(P, W, H, portrait):
    """Dunas: poucas curvas largas e suaves, um lado iluminado e outro na sombra."""
    c = Canvas(P, W, H, portrait, 0.52 if portrait else 0.46)
    c.glow(0.12 if c.dark else 0.14, sigma=0.14)
    c.stars()
    c.orb(*((0.30, 0.20, 0.075) if portrait else (0.26, 0.24, 0.055)), halo=0.22 if c.dark else 0.40)
    layers = P.sand()
    nl = len(layers)
    for i, col in enumerate(layers):
        k = i / (nl - 1)
        base = H * (c.horizon + k * (0.30 if portrait else 0.38))
        amp = H * (0.11 - 0.03 * k) * (0.8 if portrait else 1.0)
        period = W * (1.1 - 0.5 * k)
        rr = c.ridge(base, amp, period, octaves=2, wobble=0.03 * (1 - k), phase=i * 2.1)
        slope = np.gradient(rr)
        shade = np.clip(-slope * (period * 0.5 / max(amp, 1)), -1, 1) * (0.16 if c.dark else 0.10)
        c.fill(rr, col, fog=0.25, haze=(1 - k) * 0.25, shade=shade)
    return c.finish()


def scene_forest(P, W, H, portrait):
    """Pinheiros em camadas na névoa, com montanhas distantes."""
    c = Canvas(P, W, H, portrait, 0.58 if portrait else 0.52)
    c.glow()
    c.stars()
    c.orb(*((0.68, 0.20, 0.08) if portrait else (0.72, 0.22, 0.05)))
    for i, col in enumerate(P.far_hills()):
        rr = c.ridge(H * (c.horizon + 0.07 * i), H * (0.10 - 0.03 * i) * (0.75 if portrait else 1), W * (0.4 - 0.1 * i))
        c.fill(rr, col, haze=0.35 - 0.1 * i)
    layers = P.trees()
    nl = len(layers)
    for i, col in enumerate(layers):
        k = i / (nl - 1)
        ground = c.ridge(H * (c.horizon + 0.10 + k * (0.26 if portrait else 0.30)), H * 0.02, W * 0.3, octaves=2)
        h = H * (0.07 + 0.11 * k) * (0.8 if portrait else 1.0)
        top = np.full(W, H * 2.0)
        x = -c.rng.uniform(0, h * 0.3)
        while x < W:
            th = h * c.rng.uniform(0.7, 1.15)
            hw = th * c.rng.uniform(0.26, 0.36)
            cx = x + hw
            x0, x1 = max(0, int(cx - hw)), min(W, int(cx + hw) + 1)
            if x1 > x0:
                xs = np.arange(x0, x1, dtype=np.float32)
                yb = ground[int(min(max(cx, 0), W - 1))]
                for tier in range(3):
                    ay = yb - th + tier * th * 0.26
                    bh = th * 0.42
                    thw = hw * (0.45 + 0.275 * tier)
                    outline = ay + (np.abs(xs - cx) / thw) * bh
                    outline = np.where(np.abs(xs - cx) <= thw, outline, H * 2.0)
                    top[x0:x1] = np.minimum(top[x0:x1], outline)
            x += hw * c.rng.uniform(0.9, 1.5)
        top = np.minimum(top, ground + h * 0.05)
        c.fill(top, col, fog=0.22, haze=(1 - k) * 0.3)
    return c.finish()


def scene_city(P, W, H, portrait):
    """Silhueta de cidade; à noite, janelas acesas."""
    c = Canvas(P, W, H, portrait, 0.62 if portrait else 0.60)
    c.glow(0.16 if c.dark else 0.08, sigma=0.12)
    c.stars(density=14000)
    c.orb(*((0.26, 0.18, 0.07) if portrait else (0.22, 0.20, 0.045)))
    rng = c.rng
    lit_cols = [P.yellow, P.orange, P.text]
    day_win = P.crust
    cols3 = P.city()
    tiers = [  # (base, altura mín/máx, largura mín/máx, cor, névoa, janelas)
        (c.horizon, (0.04, 0.14), (0.010, 0.030), cols3[0], 0.35, False),
        (c.horizon + 0.06, (0.06, 0.24), (0.014, 0.036), cols3[1], 0.15, True),
        (c.horizon + (0.10 if portrait else 0.09), (0.10, 0.36), (0.018, 0.050), cols3[2], 0.0, True),
    ]
    scale = W if portrait else H
    pitch_x, pitch_y = max(6, int(scale * 0.0075)), max(6, int(scale * 0.0085))
    ww, wh = max(2, int(pitch_x * 0.5)), max(3, int(pitch_y * 0.55))
    for base_f, hr, wr, col, haze, windows in tiers:
        base = H * base_f
        top = np.full(W, H * 2.0)
        buildings = []
        x = -rng.uniform(0, W * 0.02)
        while x < W:
            w = W * rng.uniform(*wr)
            h = scale * rng.uniform(*hr)
            x0, x1 = max(0, int(x)), min(W, int(x + w))
            if x1 > x0:
                top[x0:x1] = base - h
                buildings.append((x0, x1, base - h))
                if h > scale * hr[1] * 0.8 and rng.uniform() < 0.3:        # antena
                    ax = (x0 + x1) // 2
                    top[ax:ax + 2] = base - h - scale * 0.02
            x += w + W * rng.uniform(0.001, 0.006)
        top = np.minimum(top, base)                                      # chão entre os prédios
        c.fill(top, col, fog=0, haze=haze)
        if not windows:
            continue
        facade = col
        for x0, x1, t in buildings:
            lit = lit_cols[rng.integers(0, 3)] if c.dark else day_win
            p_on, alpha = (0.30, 0.8) if c.dark else (1.0, 0.16)
            cols = range(x0 + pitch_x // 2, x1 - ww, pitch_x)
            rows = range(int(t) + pitch_y, int(base) - wh, pitch_y)
            if not cols or not rows:
                continue
            on = rng.uniform(size=(len(rows), len(cols))) < p_on
            glow_a = rng.uniform(0.6, 1.0, size=on.shape)
            for ri, yy in enumerate(rows):
                for ci, xx in enumerate(cols):
                    if on[ri, ci]:
                        c.img[yy:yy + wh, xx:xx + ww] = mix(facade, lit, alpha * glow_a[ri, ci])
    return c.finish()


def scene_aurora(P, W, H, portrait):
    """Aurora boreal à noite; raios de sol de dia. Um cume baixo embaixo."""
    c = Canvas(P, W, H, portrait, 0.74 if portrait else 0.70)
    rng = c.rng
    if c.dark:
        c.stars(density=7000)
        c.orb(*((0.80, 0.12, 0.05) if portrait else (0.84, 0.16, 0.035)), halo=0.12)
        bands = [(0.20, P.green, P.accent, 0.62), (0.33, P.green, P.pink, 0.46), (0.46, P.cyan, P.accent, 0.34)]
        for j, (yc_f, lo, hi, a) in enumerate(bands):
            yc = H * (yc_f + 0.10 * value_noise_1d(W, 3, rng, W * 0.5))[None, :]
            fade_up = H * ((0.08 if portrait else 0.11) + 0.03 * j)
            fade_down = H * 0.035
            streak = np.clip(0.35 + 0.65 * value_noise_1d(W, 4, rng, W * 0.07), 0, 1)[None, :] ** 1.5
            above = np.clip(yc - c.y, 0, None)
            prof = np.where(c.y <= yc, np.exp(-above / fade_up), np.exp(-((c.y - yc) / fade_down) ** 2))
            col = mix(lo, hi, np.clip(above / fade_up, 0, 1)[..., None] ** 0.7)
            c.img = mix(c.img, col, (prof * streak * a)[..., None])
    else:
        sx, sy, sr = (0.66, 0.24, 0.09) if portrait else (0.72, 0.22, 0.06)
        scale = W if portrait else H
        dx, dy = (c.xs - sx) * (W / scale), (c.ys - sy) * (H / scale)
        ang = np.arctan2(dy, dx)
        rays = np.zeros_like(ang)
        for n_k in (7, 11, 17, 23):
            rays += rng.uniform(0.3, 1.0) * np.sin(n_k * ang + rng.uniform(0, 2 * np.pi))
        rays = np.clip(rays / 2.5, 0, 1) ** 1.6
        dist = np.sqrt(dx ** 2 + dy ** 2)
        beam = rays * np.exp(-dist / 0.9) * np.clip((c.horizon + 0.08 - c.ys) / 0.25, 0, 1)
        c.img = mix(c.img, P.orb, (beam * 0.36)[..., None])
        c.glow(0.10, sigma=0.12)
        c.orb(sx, sy, sr, halo=0.36)
    for i, col in enumerate(P.ground()):
        rr = c.ridge(H * (c.horizon + 0.10 * i), H * (0.07 - 0.02 * i) * (0.8 if portrait else 1), W * (0.35 - 0.1 * i))
        c.fill(rr, col, haze=0.15 - 0.1 * i)
    return c.finish()


def scene_mesh(P, W, H, portrait):
    """Abstrato: manchas suaves nas cores de destaque da paleta, sem paisagem."""
    c = Canvas(P, W, H, portrait, 1.0)
    rng = c.rng
    a0, a1 = (mix(P.crust, P.base, 0.4), mix(P.base, P.surface, 0.2)) if c.dark else (P.base, P.crust)
    diag = np.clip((c.xs + c.ys) / 2, 0, 1)
    c.img = np.broadcast_to(mix(a0, a1, diag[..., None]), c.img.shape).copy()
    k = 1.0 if c.dark else 0.55
    blobs = [(0.20, 0.25, 0.34, 0.28, P.accent, 0.36 * k), (0.78, 0.28, 0.30, 0.34, P.pink, 0.24 * k),
             (0.60, 0.88, 0.42, 0.30, P.cyan, 0.17 * k), (0.12, 0.86, 0.26, 0.24, P.orange, 0.11 * k)]
    for bx, by, sx, sy, col, alpha in blobs:
        if portrait:
            bx, by, sx, sy = by, bx, sy, sx
        th = rng.uniform(-0.5, 0.5)
        u = (c.xs - bx) * np.cos(th) - (c.ys - by) * np.sin(th)
        v = (c.xs - bx) * np.sin(th) + (c.ys - by) * np.cos(th)
        g = np.exp(-((u / sx) ** 2 + (v / sy) ** 2))
        c.img = mix(c.img, col, (g * alpha)[..., None])
    return c.finish()


def scene_lake(P, W, H, portrait):
    """Montanhas refletidas num lago parado."""
    water = 0.50
    c = Canvas(P, W, H, portrait, water)
    c.glow(sigma=0.12)
    c.stars()
    c.orb(*((0.66, 0.16, 0.08) if portrait else (0.70, 0.18, 0.05)))
    layers = P.mountains()
    nl = len(layers)
    for i, col in enumerate(layers):
        k = i / (nl - 1)
        base = H * (0.30 + k * 0.17) if not portrait else H * (0.32 + k * 0.16)
        amp = H * (0.11 - 0.04 * k) * (0.7 if portrait else 1.0)
        rr = np.minimum(c.ridge(base, amp, W * (0.45 - 0.22 * k)), H * water)
        c.fill(rr, col, fog=0.12, haze=(1 - k) * 0.22)
    hw = int(H * water)
    refl = np.ascontiguousarray(c.img[:hw][::-1][:H - hw])
    shift = (np.sin(np.arange(refl.shape[0]) / 9.0) * 3 * (0.3 + 0.7 * value_noise_1d(refl.shape[0], 2, c.rng, 60))).astype(int)
    for r in range(refl.shape[0]):
        if shift[r]:
            refl[r] = np.roll(refl[r], shift[r], axis=0)
    refl = np.asarray(Image.fromarray(np.clip(refl, 0, 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(2)), dtype=np.float32)
    water_col = mix(P.crust, P.accent, 0.1) if c.dark else lighten(mix(P.surface, P.accent, 0.3), 1.1)
    depth = np.linspace(0, 1, refl.shape[0], dtype=np.float32)[:, None, None]
    c.img[hw:] = mix(refl * (0.8 if c.dark else 0.94), water_col, 0.12 + 0.38 * depth ** 1.5)
    line = np.exp(-((c.y - hw) / 1.5) ** 2) * (0.25 if c.dark else 0.35)
    c.img = mix(c.img, P.orb, np.broadcast_to(line, (H, 1))[..., None] * np.ones((1, W, 1), dtype=np.float32))
    return c.finish()


def scene_hills(P, W, H, portrait):
    """Colinas suaves, em verde discreto."""
    c = Canvas(P, W, H, portrait, 0.56 if portrait else 0.50)
    c.glow()
    c.stars()
    c.orb(*((0.30, 0.20, 0.08) if portrait else (0.28, 0.22, 0.055)))
    layers = P.hills()
    nl = len(layers)
    for i, col in enumerate(layers):
        k = i / (nl - 1)
        base = H * (c.horizon + k * (0.30 if portrait else 0.38))
        amp = H * (0.10 - 0.02 * k) * (0.8 if portrait else 1.0)
        rr = c.ridge(base, amp, W * (0.8 - 0.3 * k), octaves=2, wobble=0.02, phase=i * 1.3)
        slope = np.gradient(rr)
        shade = np.clip(-slope * (W * 0.3 / max(amp, 1)), -1, 1) * (0.10 if c.dark else 0.06)
        c.fill(rr, col, fog=0.3, haze=(1 - k) * 0.28, shade=shade)
    return c.finish()


def scene_clouds(P, W, H, portrait):
    """Céu com nuvens volumosas, iluminadas por cima."""
    c = Canvas(P, W, H, portrait, 0.95)
    c.stars(below=0.6)
    c.orb(*((0.70, 0.14, 0.08) if portrait else (0.76, 0.16, 0.055)), halo=0.3)
    n = noise2d(c.rng, W, H, 6, W * (0.5 if portrait else 0.35))
    band = np.exp(-((c.ys - 0.62) / 0.30) ** 2)
    dens = np.clip((n + 0.05) * 2.2, 0, 1) * band
    dens = np.asarray(Image.fromarray((dens * 255).astype(np.uint8)).filter(ImageFilter.GaussianBlur(6)), dtype=np.float32) / 255
    lit = mix(P.overlay, P.accent, 0.3) if c.dark else WHITE
    shadow = mix(P.surface, P.base, 0.5) if c.dark else mix(P.surface, P.accent, 0.05)
    gy = np.gradient(dens, axis=0)
    shade = np.clip(0.45 + gy * 90, 0, 1)
    cloud = mix(shadow, lit, shade[..., None])
    c.img = mix(c.img, cloud, (np.clip(dens * 1.25, 0, 1) ** 0.9)[..., None])
    return c.finish()


def scene_mesa(P, W, H, portrait):
    """Canyon: mesas em patamares, tons quentes."""
    c = Canvas(P, W, H, portrait, 0.52 if portrait else 0.48)
    c.glow(0.12, sigma=0.14)
    c.stars()
    c.orb(*((0.70, 0.20, 0.075) if portrait else (0.74, 0.22, 0.05)))
    layers = P.mesa()
    nl = len(layers)
    kernel = np.ones(21) / 21
    for i, col in enumerate(layers):
        k = i / (nl - 1)
        base = H * (c.horizon + k * (0.30 if portrait else 0.38))
        amp = H * (0.12 - 0.03 * k) * (0.8 if portrait else 1.0)
        n = value_noise_1d(W, 3, c.rng, W * (0.35 - 0.12 * k))
        steps = np.round((0.55 + n) * 4) / 4
        rr = np.convolve(np.pad(base - amp * steps, 10, mode="edge"), kernel, mode="valid")
        c.fill(rr, col, fog=0.22, haze=(1 - k) * 0.25)
    return c.finish()


def scene_polygons(P, W, H, portrait):
    """Terreno low-poly: triângulos chapados num degradê."""
    rng = np.random.default_rng(RNG_SEED)
    cols, rows = (12, 20) if portrait else (22, 12)
    cw, ch = W / cols, H / rows
    pts = np.zeros((rows + 1, cols + 1, 2))
    for r in range(rows + 1):
        for q in range(cols + 1):
            jx = 0 if q in (0, cols) else rng.uniform(-0.38, 0.38) * cw
            jy = 0 if r in (0, rows) else rng.uniform(-0.38, 0.38) * ch
            pts[r, q] = (q * cw + jx, r * ch + jy)
    if P.dark:
        a, b = lighten(mix(P.surface, P.accent, 0.35), 1.1), mix(P.crust, P.base, 0.5)
    else:
        a, b = mix(P.crust, P.accent, 0.15), mix(P.overlay, P.accent, 0.4)
    img = Image.new("RGB", (W, H))
    draw = ImageDraw.Draw(img)
    for r in range(rows):
        for q in range(cols):
            p00, p01, p10, p11 = pts[r, q], pts[r, q + 1], pts[r + 1, q], pts[r + 1, q + 1]
            tris = [(p00, p01, p11), (p00, p11, p10)] if (r + q) % 2 else [(p00, p01, p10), (p01, p11, p10)]
            for tri in tris:
                cy = sum(t[1] for t in tri) / 3 / H
                cx = sum(t[0] for t in tri) / 3 / W
                t = np.clip(0.65 * cy + 0.35 * cx, 0, 1)
                col = mix(a, b, t) * (1 + rng.uniform(-0.09, 0.09))
                draw.polygon([tuple(p) for p in tri], fill=tuple(int(v) for v in np.clip(col, 0, 255)))
    return img


def scene_retro(P, W, H, portrait):
    """Synthwave: sol listrado no horizonte e grade em perspectiva."""
    c = Canvas(P, W, H, portrait, 0.60 if portrait else 0.58)
    tint = mix(P.base, P.pink, 0.45) if c.dark else mix(P.crust, P.orange, 0.25)
    c.img = mix(c.img, tint, (np.clip((c.ys - 0.15) / (c.horizon - 0.15), 0, 1) ** 2.2 * (0.6 if c.dark else 0.7))[..., None])
    c.stars(density=7000)
    scale = W if portrait else H
    r = 0.16 if portrait else 0.20
    sx, sy = 0.5, c.horizon - r * 0.55 * (scale / H)
    dx = (c.xs - sx) * (W / scale)
    dy = (c.ys - sy) * (H / scale)
    d = np.sqrt(dx ** 2 + dy ** 2) / r
    halo = np.exp(-np.clip(d - 1, 0, None) * 2.2) * (0.35 if c.dark else 0.3)
    c.img = mix(c.img, P.pink if c.dark else P.orange, halo[..., None])
    top, bot = (P.yellow, P.pink) if c.dark else (P.orb, P.orange)
    t = np.clip((c.ys - (sy - r * H / scale)) / (2 * r * H / scale), 0, 1)
    sun = mix(top, bot, t[..., None])
    disc = np.clip((1.0 - d) * r * scale * 0.6, 0, 1)
    stripes = np.where(t > 0.45, (np.sin((t - 0.45) * 95) > -0.2 + (t - 0.45) * 1.8), True)
    c.img = mix(c.img, sun, (disc * stripes * 0.95)[..., None])
    ground = mix(P.crust, P.pink, 0.08) if c.dark else mix(P.base, P.accent, 0.05)
    c.img = np.where((c.ys >= c.horizon)[..., None], ground, c.img)
    below = np.clip(c.ys - c.horizon, 1e-4, None)
    z = 0.03 / below
    vx = (c.xs - 0.5) / below * (0.9 if portrait else 0.35)
    thick = 0.0025 + 0.004 * (c.ys - c.horizon)
    hl = np.exp(-((np.mod(z, 1.0) - 0.5) / (z * 0.02 + 0.03)) ** 2) * 0.9
    vl = np.exp(-((np.mod(vx * 8, 1.0) - 0.5) / (thick / below * 1.6)) ** 2)
    grid = np.clip(hl + vl, 0, 1) * (c.ys >= c.horizon) * np.clip((c.ys - c.horizon) / 0.03, 0, 1)
    c.img = mix(c.img, P.accent, (grid * (0.75 if c.dark else 0.35))[..., None])
    c.img = mix(c.img, P.pink if c.dark else P.orange,
                (np.exp(-((c.ys - c.horizon) / 0.004) ** 2) * (0.8 if c.dark else 0.5))[..., None])
    return c.finish()


def scene_nebula(P, W, H, portrait):
    """Nebulosa: nuvens de cor sobre estrelas (de dia, a versão pastel)."""
    c = Canvas(P, W, H, portrait, 1.0)
    c.flat(mix(P.crust, BLACK, 0.3) if c.dark else P.base)
    rng = c.rng
    if c.dark:
        c.stars(density=4500, below=1.0)
    cols = ([(P.accent, 0.75), (P.pink, 0.55), (P.cyan, 0.30)] if c.dark
            else [(P.accent, 0.34), (P.pink, 0.30), (P.cyan, 0.22)])
    for col, alpha in cols:
        n = noise2d(rng, W, H, 6, W * 0.45)
        warp = noise2d(rng, W, H, 3, W * 0.3)
        a = np.clip(1.7 * n + 0.4 * warp + 0.25, 0, 1) ** 1.4
        c.img = mix(c.img, col, (a * alpha)[..., None])
    if c.dark:
        c.stars(density=12000, below=1.0)
    return c.finish()


def scene_bokeh(P, W, H, portrait):
    """Bokeh: círculos de luz desfocados, grandes ao fundo e nítidos na frente."""
    rng = np.random.default_rng(RNG_SEED)
    a, b = (mix(P.crust, BLACK, 0.1), mix(P.base, P.accent, 0.15)) if P.dark else (P.base, mix(P.surface, P.accent, 0.1))
    ys = np.linspace(0, 1, H, dtype=np.float32)[:, None, None]
    xs = np.linspace(0, 1, W, dtype=np.float32)[None, :, None]
    bg = Image.fromarray(np.clip(mix(a, b, (0.6 * ys + 0.4 * xs)), 0, 255).astype(np.uint8))
    accents = [P.accent, P.pink, P.cyan, P.orange]
    scale = min(W, H)
    groups = ([(14, 0.10, 0.20, 60, 0.20), (22, 0.04, 0.09, 18, 0.30), (30, 0.012, 0.035, 3, 0.55)] if P.dark
              else [(14, 0.10, 0.20, 60, 0.16), (22, 0.04, 0.09, 18, 0.20), (24, 0.012, 0.035, 3, 0.30)])
    for n, rmin, rmax, blur, alpha in groups:
        layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
        draw = ImageDraw.Draw(layer)
        for _ in range(n):
            r = scale * rng.uniform(rmin, rmax)
            x, y = rng.uniform(-r, W + r), rng.uniform(-r, H + r)
            col = accents[rng.integers(0, len(accents))]
            av = int(255 * alpha * rng.uniform(0.6, 1.0))
            draw.ellipse([x - r, y - r, x + r, y + r], fill=(int(col[0]), int(col[1]), int(col[2]), av))
        layer = layer.filter(ImageFilter.GaussianBlur(blur))
        bg = Image.alpha_composite(bg.convert("RGBA"), layer).convert("RGB")
    return bg


def scene_contours(P, W, H, portrait):
    """Curvas de nível de um relevo imaginário, em linhas finas da cor de destaque."""
    c = Canvas(P, W, H, portrait, 1.0)
    c.flat(mix(P.crust, P.base, 0.6) if c.dark else P.base)
    levels = (noise2d(c.rng, W, H, 4, W * 0.45) + 0.6 * noise2d(c.rng, W, H, 2, W * 0.9)) * 11
    gy, gx = np.gradient(levels)
    g = np.maximum(np.sqrt(gx ** 2 + gy ** 2), 1e-4)
    frac = np.mod(levels, 1.0)
    dist = np.minimum(frac, 1 - frac) / g
    line = np.clip(3.2 - dist, 0, 1)
    major = (np.mod(np.floor(levels), 4) == 0)
    strength = np.where(major, 1.0, 0.55) * line
    glow = np.exp(-((c.xs - 0.3) ** 2 + (c.ys - 0.35) ** 2) / 0.35)
    c.img = mix(c.img, mix(P.base, P.accent, 0.12) if c.dark else mix(P.surface, P.accent, 0.05), (glow * 0.8)[..., None])
    c.img = mix(c.img, P.accent, (strength * (0.55 if c.dark else 0.5) * (0.55 + 0.45 * glow))[..., None])
    return c.finish()


def stretched_noise(rng, W, H, period, stretch, axis="x", octaves=3):
    """Ruído 2D esticado num eixo (-1..1): fibras do papel, rastro do pincel."""
    out = np.zeros((H, W), dtype=np.float32)
    amp, p, total = 1.0, float(period), 0.0
    for _ in range(octaves):
        px, py = (p * stretch, p) if axis == "x" else (p, p * stretch)
        gw, gh = int(W / px) + 2, int(H / py) + 2
        grid = Image.fromarray(rng.uniform(-1, 1, (gh, gw)).astype(np.float32), "F")
        out += amp * np.asarray(grid.resize((W, H), Image.BICUBIC))
        total += amp
        amp *= 0.5
        p /= 2.0
    return out / total


def scene_sumie(P, W, H, portrait):
    """Sumi-e: montanhas a nanquim que se diluem na névoa, sobre papel; sol vermelho ou lua, pássaros."""
    c = Canvas(P, W, H, portrait, 1.0)
    rng = c.rng
    if c.dark:
        paper = mix(P.crust, P.base, 0.55)
        ink = mix(mix(P.text, P.base, 0.10), P.accent, 0.10)
    else:
        paper = mix(mix(P.base, WHITE, 0.30), P.yellow, 0.05)
        ink = mix(mix(P.text, BLACK, 0.25), P.accent, 0.08)
    c.flat(paper)
    mottle = noise2d(rng, W, H, 3, W * 0.25)
    fibers = stretched_noise(rng, W, H, max(W / 900, 2.0), 6, "x", 2)
    c.img *= (1 + 0.025 * mottle + 0.012 * fibers)[..., None]

    scale = W if portrait else H
    ox, oy, orad = (0.68, 0.17, 0.10) if portrait else (0.72, 0.21, 0.065)
    d = np.sqrt(((c.xs - ox) * (W / scale)) ** 2 + ((c.ys - oy) * (H / scale)) ** 2) / orad
    disc = np.clip((1.0 - d) * orad * scale * 0.5, 0, 1)
    wash = 0.86 + 0.14 * stretched_noise(rng, W, H, scale * 0.02, 4, "x", 2)
    if c.dark:
        c.img = mix(c.img, P.accent, (np.exp(-np.clip(d - 1, 0, None) * 2.5) * 0.07)[..., None])
        c.img = mix(c.img, mix(P.text, WHITE, 0.35), (disc * wash * 0.80)[..., None])
    else:
        c.img = mix(c.img, mix(P.red, P.orange, 0.2), (disc * wash * 0.78)[..., None])

    # (base, altura, período, tinta, diluição, pontas); o último leva o penhasco à esquerda
    if portrait:
        layers = [(0.52, 0.16, 0.55, 0.15, 0.09, 2.2), (0.60, 0.15, 0.45, 0.27, 0.08, 2.0),
                  (0.70, 0.13, 0.40, 0.45, 0.07, 1.8), (0.81, 0.10, 0.35, 0.66, 0.06, 1.6),
                  (0.97, 0.08, 0.50, 0.92, 0.09, 1.4)]
    else:
        layers = [(0.50, 0.24, 0.30, 0.15, 0.10, 2.2), (0.58, 0.21, 0.24, 0.27, 0.09, 2.0),
                  (0.68, 0.17, 0.20, 0.45, 0.08, 1.8), (0.80, 0.12, 0.18, 0.66, 0.07, 1.6),
                  (0.97, 0.10, 0.25, 0.92, 0.10, 1.4)]
    xs = np.linspace(0, 1, W, dtype=np.float32)
    for i, (base, amp, period, strength, fade, sharp) in enumerate(layers):
        n = value_noise_1d(W, 5, rng, W * period)
        peaks = np.clip((n + 1) / 2, 0, 1) ** sharp
        r = H * base - H * amp * 2.2 * peaks - H * 0.006 * value_noise_1d(W, 3, rng, W * 0.01)
        if i == len(layers) - 1:
            r = r - H * (0.30 if portrait else 0.36) * np.exp(-((xs - 0.04) / 0.11) ** 2)
        dist = np.clip(c.y - r[None, :], 0, None)
        cover = np.clip(c.y - r[None, :] + 0.5, 0, 1)
        edge = np.exp(-dist / (H * 0.0045))
        body = np.exp(-dist / (H * fade * 0.65))
        strokes = 0.84 + 0.24 * stretched_noise(rng, W, H, scale * 0.016, 4, "y", 3)
        dry = np.clip(1.3 + 1.6 * stretched_noise(rng, W, H, scale * 0.01, 5, "x", 2), 0, 1)
        k = 0.72 if c.dark else 1.0             # tinta clara no escuro pesa mais: dilui
        a = np.clip(k * strength * cover * (0.45 * edge * dry + 0.75 * body * strokes), 0, 1)
        c.img = mix(c.img, ink, a[..., None])

    layer = Image.new("L", (W, H), 0)
    draw = ImageDraw.Draw(layer)
    lw = max(2, int(scale / 650))
    for _ in range(5):
        bx = (ox + rng.uniform(-0.24, -0.08)) * W
        by = (oy + rng.uniform(0.02, 0.12)) * H
        s = scale * rng.uniform(0.007, 0.012)
        draw.arc([bx - 2 * s, by - s, bx, by + s], 200, 330, fill=255, width=lw)
        draw.arc([bx, by - s, bx + 2 * s, by + s], 210, 340, fill=255, width=lw)
    birds = np.asarray(layer.filter(ImageFilter.GaussianBlur(0.8)), dtype=np.float32) / 255
    c.img = mix(c.img, ink, (birds * 0.75)[..., None])

    return c.finish()


def _blur(mask, radius):
    img = Image.fromarray(np.clip(mask * 255, 0, 255).astype(np.uint8), "L")
    return np.asarray(img.filter(ImageFilter.GaussianBlur(radius)), dtype=np.float32) / 255


def _paper_layer(c, mask, col, shadow, lift, light):
    """Uma folha recortada: sombra difusa na folha de trás, a cor chapada e a borda iluminada."""
    H = c.H
    s = _blur(mask, H * 0.010)
    off = int(H * 0.006)
    s = np.vstack([s[off:], np.repeat(s[-1:], off, axis=0)])        # a sombra sobe um pouco (luz de frente)
    c.img = c.img * (1 - shadow * s * (1 - mask))[..., None]
    c.img = mix(c.img, col, mask[..., None])
    edge = np.clip(mask - np.vstack([np.zeros((lift, mask.shape[1]), np.float32), mask[:-lift]]), 0, 1)
    c.img = mix(c.img, light, (edge * 0.35)[..., None])


def scene_papercut(P, W, H, portrait):
    """Papel recortado: colinas em folhas sobrepostas com sombra entre elas, nuvens, sol ou lua."""
    c = Canvas(P, W, H, portrait, 0.62 if portrait else 0.55)
    rng = c.rng
    c.glow(0.10, sigma=0.20)
    c.stars(density=16000)
    shadow = 0.55 if c.dark else 0.30
    light = mix(P.text, WHITE, 0.3) if c.dark else WHITE
    lift = max(2, int(H / 700))
    scale = W if portrait else H

    ox, oy, orad = (0.70, 0.18, 0.085) if portrait else (0.74, 0.20, 0.06)
    d = np.sqrt(((c.xs - ox) * (W / scale)) ** 2 + ((c.ys - oy) * (H / scale)) ** 2) / orad
    orb_col = mix(P.text, WHITE, 0.25) if c.dark else at_least(mix(P.yellow, P.orange, 0.3), 0.62, 0.65)
    _paper_layer(c, np.clip((1 - d) * orad * scale * 0.5, 0, 1), orb_col, shadow, lift, light)

    cloud_col = mix(P.surface, P.accent, 0.25) if c.dark else mix(WHITE, P.crust, 0.3)
    spots = [(0.22, 0.20), (0.55, 0.12), (0.86, 0.34)] if not portrait else [(0.25, 0.30), (0.75, 0.40)]
    for cx, cy in spots:
        w = rng.uniform(0.10, 0.14) * scale                           # largura da nuvem
        base_y = cy * H
        px, py = c.xs * W, c.y
        mask = np.clip(np.minimum(w * 0.5 - np.abs(px - cx * W), base_y - py) + 0.5, 0, 1) \
            * np.clip(py - (base_y - w * 0.12) + 0.5, 0, 1)          # faixa de baixo, reta
        for k, (fx, fr) in enumerate([(-0.28, 0.17), (-0.05, 0.26), (0.20, 0.20), (0.36, 0.12)]):
            r = w * fr * rng.uniform(0.92, 1.08)
            bx, by = cx * W + fx * w, base_y - r * 0.55
            dd = np.sqrt((px - bx) ** 2 + (py - by) ** 2)
            mask = np.maximum(mask, np.clip(r - dd + 0.5, 0, 1) * np.clip(base_y - py + 0.5, 0, 1))
        _paper_layer(c, mask, cloud_col, shadow, lift, light)

    n = 6
    if c.dark:
        far, near = lighten(mix(P.surface, P.accent, 0.45), 1.15), mix(P.crust, P.accent, 0.10)
    else:                                       # de dia: do azul da distância ao verde do campo
        far, near = mix(P.crust, P.accent, 0.18), mix(mix(P.overlay, P.green, 0.55), P.text, 0.05)
    tree_layers = {2, 4}
    for i in range(n):
        k = i / (n - 1)
        col = mix(far, near, k ** 0.8) * (1 + 0.03 * (i % 2))
        base = H * (c.horizon + k * (0.30 if portrait else 0.36))
        amp = H * (0.10 - 0.03 * k) * (0.6 if portrait else 1.0)
        r = base - amp * (0.5 + value_noise_1d(W, 2, rng, W * (0.45 - 0.15 * k))) \
            - H * 0.03 * np.sin(np.linspace(0, np.pi * (1.5 + i * 0.5), W) + i * 1.9)
        if i in tree_layers:
            th = scale * (0.06 + 0.04 * k)
            x = rng.uniform(0, W * 0.1)
            while x < W:
                for _ in range(rng.integers(1, 4)):                     # um grupinho de pinheiros
                    h = th * rng.uniform(0.7, 1.1)
                    hw = h * 0.36
                    cx = int(x)
                    x0, x1 = max(0, int(cx - hw)), min(W, int(cx + hw) + 1)
                    if x1 > x0:
                        xs = np.arange(x0, x1, dtype=np.float32)
                        top = r[min(max(cx, 0), W - 1)] + h * 0.15 - h + (np.abs(xs - cx) / hw) * h
                        r[x0:x1] = np.minimum(r[x0:x1], top)
                    x += hw * rng.uniform(1.7, 2.3)
                x += W * rng.uniform(0.08, 0.22)
        mask = np.clip(c.y - r[None, :] + 0.5, 0, 1)
        _paper_layer(c, mask, col, shadow, lift, light)

    fibers = stretched_noise(rng, W, H, max(W / 900, 2.0), 5, "x", 2)
    c.img *= (1 + 0.018 * fibers + 0.012 * noise2d(rng, W, H, 3, W * 0.2))[..., None]
    return c.finish()


BAYER4 = (np.array([[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]], dtype=np.float32) + 0.5) / 16


def scene_pixel(P, W, H, portrait):
    """Pixel art: a mesma paisagem em 320x180 (blocos de 12 px no 4K), poucas cores e dithering."""
    rng = np.random.default_rng(RNG_SEED)
    s = max(1, min(W, H) // 180)
    w, h = -(-W // s), -(-H // s)
    ys = np.arange(h, dtype=np.float32)[:, None]
    xs = np.arange(w, dtype=np.float32)[None, :]
    bayer = np.tile(BAYER4, (h // 4 + 1, w // 4 + 1))[:h, :w]
    img = np.zeros((h, w, 3), np.float32)

    def ramp(t, cols, where=None):
        """Pinta onde `where` com a rampa `cols`, em degraus com dithering ordenado."""
        n = len(cols)
        idx = np.clip(np.floor(np.clip(t, 0, 1) * (n - 1) + bayer), 0, n - 1).astype(int)
        out = np.stack(cols)[idx]
        if where is None:
            img[:] = out
        else:
            where = np.broadcast_to(where, (h, w))
            img[where] = out[where]

    horizon = int(h * (0.58 if portrait else 0.55))
    ramp(ys / horizon * np.ones_like(xs), [P.sky_top, mix(P.sky_top, P.sky_mid, 0.5), P.sky_mid,
                                           mix(P.sky_mid, P.sky_horizon, 0.5), P.sky_horizon])
    if P.dark:
        for _ in range(int(w * h / 260)):
            x, y = rng.integers(0, w), int(rng.beta(1.2, 2.4) * horizon * 0.9)
            b = rng.uniform() ** 2
            img[y, x] = mix(P.sky_mid, P.orb, 0.30 + 0.65 * b)
            if b > 0.85 and 0 < x < w - 1 and 0 < y < h - 1:
                for dy, dx in ((0, 1), (0, -1), (1, 0), (-1, 0)):
                    img[y + dy, x + dx] = mix(P.sky_top, P.orb, 0.5)

    ox, oy, orad = (int(w * 0.68), int(h * 0.16), 11) if portrait else (int(w * 0.75), int(h * 0.20), 10)
    d = np.sqrt((xs - ox) ** 2 + (ys - oy) ** 2)
    if P.dark:
        halo = (d > orad) & (d < orad + 3)
        img[halo & (bayer < 0.35)] = mix(P.sky_top, P.orb_glow, 0.35)
        img[d <= orad] = P.orb
        img[(d <= orad) & (d > orad - 1.6) & (xs > ox)] = mix(P.orb, P.sky_mid, 0.25)
        for cx, cy, cr in ((-3, -2, 2.2), (3, 3, 1.6), (-1, 4, 1.2)):      # crateras
            img[np.sqrt((xs - ox - cx) ** 2 + (ys - oy - cy) ** 2) <= cr] = mix(P.orb, P.sky_mid, 0.22)
    else:
        sun = at_least(mix(P.yellow, P.orange, 0.3), 0.62, 0.65)
        img[(d > orad) & (d < orad + 4) & (bayer < 0.5 - (d - orad) * 0.1)] = mix(P.sky_mid, sun, 0.55)
        img[d <= orad] = sun
        img[(d <= orad) & (d > orad - 1.6) & (ys > oy)] = mix(sun, P.orange, 0.35)
        cloud_hi, cloud_lo = mix(WHITE, P.sky_mid, 0.1), mix(P.sky_mid, P.surface, 0.35)
        for cx, cy in ((0.22, 0.16), (0.50, 0.30), (0.90, 0.10)):
            cx, cy = int(w * cx), int(h * cy)
            m = np.zeros((h, w), bool)
            for bx, by, br in ((-7, 0, 4), (-2, -2, 5.5), (4, -1, 4.5), (9, 1, 3)):
                m |= np.sqrt((xs - cx - bx) ** 2 + (ys - cy - by) ** 2) <= br
            m &= ys <= cy + 2
            img[m] = cloud_hi
            img[m & (ys >= cy + 1)] = cloud_lo

    def ridge(base, amp, period, octaves=4, step=1):
        r = base - amp * (0.55 + value_noise_1d(w, octaves, rng, period))
        return np.round(r / step) * step

    mts = P.mountains(3)
    snow = mix(P.orb, P.sky_mid, 0.25) if P.dark else WHITE
    for i, col in enumerate(mts[:2]):
        r = ridge(horizon + i * h * 0.05, h * (0.20 - 0.05 * i), w * 0.35)
        cover = ys >= r[None, :]
        t = np.clip((ys - r[None, :]) / (h * 0.25), 0, 1)
        ramp(t, [col, mix(col, P.sky_horizon, 0.25), mix(col, P.sky_horizon, 0.45)], cover)
        if i == 0:                              # neve só nos picos mais altos, borda de baixo irregular
            line = r.min() + h * 0.07 + rng.integers(-2, 3, w)
            img[cover & (ys < line[None, :])] = snow
            img[cover & (ys < line[None, :]) & (ys > line[None, :] - 2) & (bayer < 0.5)] = mix(snow, col, 0.4)

    trees = P.trees()
    hill = ridge(horizon + h * 0.13, h * 0.05, w * 0.5, 2)
    hcol = mix(trees[1], P.green, 0.15) if P.dark else mix(trees[0], P.green, 0.25)
    cover = ys >= hill[None, :]
    ramp(np.clip((ys - hill[None, :]) / (h * 0.15), 0, 1), [hcol, mix(hcol, trees[3], 0.5)], cover)
    lake = int(h * 0.84)
    tuft = mix(hcol, trees[3], 0.6)
    flowers = [at_least(P.yellow, 0.55), at_least(P.pink, 0.55), WHITE]
    for _ in range(int(w * h / 120)):
        x, y = int(rng.integers(1, w - 1)), int(rng.integers(0, h))
        if hill[x] + 6 < y < lake - 1:
            img[y, x - 1:x + 2] = tuft
            img[y - 1, x] = tuft
            if not P.dark and rng.uniform() < 0.35:
                img[y - 2, x] = flowers[rng.integers(0, 3)]
    x = 2
    pine, pine_dark = (trees[2], trees[3])
    cabin_x = int(w * 0.30)
    while x < w - 2:
        if abs(x - cabin_x) > 12 and rng.uniform() < 0.5:
            th = int(rng.integers(8, 15))
            gy = int(hill[x]) + 2
            for k in range(th):
                half = (k * 4) // th + (1 if k % 3 == 2 else 0)
                y = gy - th + k
                if 0 <= y < h:
                    img[y, max(0, x - half):min(w, x + half + 1)] = pine if k % 3 else pine_dark
            img[gy:gy + 2, x] = mix(pine_dark, P.red, 0.25)
            x += int(rng.integers(3, 7))
        else:
            x += int(rng.integers(2, 6))

    gy = int(hill[cabin_x]) + 3
    wall = mix(P.mesa()[2], P.crust, 0.3) if P.dark else mix(P.orange, P.text, 0.35)
    roof = mix(P.red, P.crust, 0.35) if P.dark else mix(P.red, P.text, 0.15)
    img[gy - 6:gy, cabin_x - 6:cabin_x + 6] = wall
    for k in range(5):
        img[gy - 11 + k, cabin_x - 3 - k:cabin_x + 3 + k] = roof
    img[gy - 15:gy - 10, cabin_x + 3:cabin_x + 5] = mix(wall, P.crust, 0.3)
    window = at_least(P.yellow, 0.6) if P.dark else mix(P.sky_mid, P.accent, 0.3)
    img[gy - 4:gy - 2, cabin_x - 4:cabin_x - 1] = window
    img[gy - 4:gy, cabin_x + 2:cabin_x + 4] = mix(wall, P.crust, 0.5)
    if P.dark:
        glow = np.exp(-(((xs - cabin_x + 2.5) / 6) ** 2 + ((ys - gy + 3) / 4) ** 2))
        img[(glow > 0.25 + bayer * 0.5) & (img.sum(axis=2) < window.sum())] = mix(img[gy, cabin_x - 8], window, 0.25)

    far, near, _, crest = P.water()
    water = ys >= lake
    ramp(np.clip((ys - lake) / (h - lake), 0, 1) * np.ones_like(xs), [far, mix(far, near, 0.5), near], water)
    light = P.orb if P.dark else mix(WHITE, at_least(mix(P.yellow, P.orange, 0.3), 0.62, 0.65), 0.35)
    for y in range(lake + 2, h, 2):             # reflexo: traços horizontais que se abrem para perto
        k = (y - lake) / (h - lake)
        half = int(4 + 12 * k)
        x = ox - half + int(rng.integers(-2, 3))
        while x < ox + half:
            ln = int(rng.integers(2, 6))
            if 0 <= x < w - ln and rng.uniform() < 0.75 - 0.35 * k:
                img[y, x:x + ln] = mix(near if P.dark else far, light, (0.70 if P.dark else 0.85) - 0.35 * k)
            x += ln + int(rng.integers(1, 4))
    for _ in range(int(w / 6)):                 # ondinhas no resto do lago
        x, y = int(rng.integers(0, w - 4)), int(rng.integers(lake + 2, h))
        img[y, x:x + 3] = mix(img[y, x], crest, 0.25)
    img[lake, :] = mix(far, crest, 0.3)

    big = Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), "RGB").resize((w * s, h * s), Image.NEAREST)
    return big.crop((0, 0, W, H))


def smoothstep(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def scene_lighthouse(P, W, H, portrait):
    """Farol num penhasco sobre o mar: o facho de luz à noite, gaivotas e o sol de dia."""
    c = Canvas(P, W, H, portrait, 0.64 if portrait else 0.60)
    rng = c.rng
    scale = W if portrait else H
    c.glow(0.12 if c.dark else 0.10, sigma=0.12)
    c.stars(density=11000)
    ox, oy, orad = (0.74, 0.20, 0.07) if portrait else (0.80, 0.22, 0.045)
    c.orb(ox, oy, orad)

    hz = c.horizon
    far, near, layers, crest = P.water()
    depth = np.clip((c.ys - hz) / (1 - hz), 0, 1)
    sea = mix(far, near, (depth ** 0.8)[..., None])
    c.img = np.where((c.ys >= hz)[..., None], np.broadcast_to(sea, c.img.shape), c.img)
    for i, col in enumerate(layers):
        k = i / (len(layers) - 1)
        base = H * (hz + 0.004 + (k ** 1.3) * (1 - hz - 0.04))
        amp = H * (0.002 + 0.012 * k)
        rr = c.ridge(base, amp, W * (0.10 - 0.05 * k), octaves=3)
        c.fill(rr, col, fog=0)
        line = np.clip(1 - np.abs(c.y - rr[None, :]) / (1.0 + 2.0 * k), 0, 1) * (0.05 + 0.10 * k)
        c.img = mix(c.img, crest, line[..., None])
    width = (0.012 if portrait else 0.018) + 0.10 * depth
    path = np.exp(-((c.xs - ox) / width) ** 2) * np.exp(-depth * 1.4) * (c.ys >= hz)
    shimmer = 0.45 + 0.55 * (0.5 + 0.5 * value_noise_1d(H, 3, rng, 24))[:, None]
    c.img = mix(c.img, P.orb_glow if c.dark else P.orb, (path * shimmer * (0.40 if c.dark else 0.36))[..., None])

    # o penhasco: um promontório à esquerda, saindo do mar a meia distância
    x = np.linspace(0, 1, W, dtype=np.float32)
    end = 0.58 if portrait else 0.42
    plateau = H * (hz - (0.12 if portrait else 0.10))
    water_y = H * (hz + (0.09 if portrait else 0.11))
    drop = smoothstep(end - 0.20, end, x) ** 1.4
    top = plateau * (1 - drop) + water_y * drop + H * 0.008 * value_noise_1d(W, 5, rng, W * 0.05) * (1 - 0.7 * drop)
    bottom = water_y + H * 0.004 * value_noise_1d(W, 3, rng, W * 0.03)
    cover = np.clip(c.y - top[None, :] + 0.5, 0, 1) * np.clip(bottom[None, :] - c.y + 0.5, 0, 1) * (x < end)[None, :]
    if c.dark:
        rock, rock_hi = mix(P.crust, P.base, 0.4), mix(P.surface, P.accent, 0.2)
    else:
        rock, rock_hi = mix(mix(P.overlay, P.text, 0.45), P.orange, 0.12), mix(mix(P.surface, P.overlay, 0.3), P.yellow, 0.12)
    strata = np.clip(0.5 + 0.5 * stretched_noise(rng, W, H, scale * 0.012, 14, "x", 3), 0, 1)
    lit = np.exp(-np.clip(c.y - top[None, :], 0, None) / (H * 0.07))
    slope = np.clip(np.gradient(top) / (H * 0.002), 0, 1)[None, :]           # a encosta virada para o mar
    t = np.clip(0.25 + 0.45 * lit + 0.25 * (strata - 0.5) - 0.25 * slope, 0, 1)
    c.img = mix(c.img, mix(rock, rock_hi, t[..., None]), cover[..., None])
    grass = mix(P.green, P.crust, 0.55) if c.dark else mix(P.green, P.text, 0.15)
    band = cover * np.clip(1 - (c.y - top[None, :]) / (H * 0.006 * (1 + strata)), 0, 1) * (1 - drop[None, :]) ** 0.5
    c.img = mix(c.img, grass, band[..., None])
    halo = np.clip(_blur(cover, H * 0.005) - cover, 0, 1)                    # espuma no pé da rocha
    foam = np.clip(halo * 3.5, 0, 1) * (c.ys > hz + 0.01) * np.clip(0.6 + stretched_noise(rng, W, H, scale * 0.006, 3, "x", 2), 0, 1)
    c.img = mix(c.img, mix(crest, WHITE, 0.5), (foam * (0.55 if c.dark else 0.85))[..., None])
    # o farol
    lx = 0.26 if portrait else 0.17
    cx = lx * W
    base_y = top[int(cx)] + H * 0.004
    th = scale * 0.22
    wb, wt = scale * 0.016, scale * 0.011
    t_y = base_y - th
    white = mix(P.surface, P.text, 0.35) if c.dark else mix(WHITE, P.crust, 0.15)
    red = mix(P.red, P.crust, 0.45) if c.dark else P.red
    yy = c.y
    frac = np.clip((base_y - yy) / th, 0, 1)
    half = wb + (wt - wb) * frac
    inside = (np.abs(c.xs * W - cx) <= half) & (yy >= t_y) & (yy <= base_y)
    stripe = (np.floor(frac * 5) % 2 == 1)
    tower = np.where(stripe[..., None], red, white)
    side = np.clip((c.xs * W - cx) / np.maximum(half, 1), -1, 1)
    tower = tower * (1 - 0.18 * np.clip(side, 0, 1))[..., None]
    c.img = np.where(inside[..., None], tower, c.img)
    dark_metal = mix(P.crust, BLACK, 0.3) if c.dark else mix(P.text, P.crust, 0.2)
    gal = (np.abs(c.xs * W - cx) <= wt * 1.5) & (yy >= t_y - scale * 0.006) & (yy <= t_y)
    c.img = np.where(gal[..., None], dark_metal, c.img)
    lh = scale * 0.024
    lamp_top = t_y - scale * 0.006 - lh
    glass = (np.abs(c.xs * W - cx) <= wt * 0.95) & (yy >= lamp_top) & (yy < t_y - scale * 0.006)
    lamp = at_least(P.yellow, 0.72, 0.6) if c.dark else mix(P.sky_mid, P.accent, 0.35)
    c.img = np.where(glass[..., None], lamp, c.img)
    for k in (-0.45, 0.45):                                      # montantes da lanterna
        bar = (np.abs(c.xs * W - cx - k * wt) <= max(1.5, scale * 0.0012)) & glass
        c.img = np.where(bar[..., None], dark_metal, c.img)
    dome_h = scale * 0.016
    dome = (yy < lamp_top) & (yy >= lamp_top - dome_h) & \
        (np.abs(c.xs * W - cx) <= wt * 1.05 * np.sqrt(np.clip((yy - (lamp_top - dome_h)) / dome_h, 0, 1)))
    c.img = np.where(dome[..., None], red * 0.85, c.img)
    ly = lamp_top + lh * 0.5
    for k in range(3):                                           # janelinhas
        wy = base_y - th * (0.25 + 0.25 * k)
        win = (np.abs(c.xs * W - cx) <= wt * 0.28) & (np.abs(yy - wy) <= scale * 0.0045)
        c.img = np.where(win[..., None], lamp * (1.0 if c.dark else 0.8), c.img)

    if c.dark:                                                   # o facho, a lanterna e o brilho dela
        dx, dy = c.xs * W - cx, c.y - ly
        dist = np.sqrt(dx ** 2 + dy ** 2) / scale
        ang = np.arctan2(dy, dx)
        aim = -0.10
        cone = np.exp(-((ang - aim) / 0.075) ** 2) * (dx > 0)
        back = np.exp(-((np.abs(ang) - np.pi + 0.05) / 0.06) ** 2) * (dx < 0) * 0.35
        beam = (cone + back) * np.exp(-dist / 1.1) * np.clip(dist / 0.02, 0, 1)
        beam *= 0.85 + 0.15 * noise2d(rng, W, H, 2, W * 0.2)
        c.img = mix(c.img, lamp, (np.clip(beam, 0, 1) * 0.30)[..., None])
        c.img = mix(c.img, lamp, (np.exp(-(dist / 0.035) ** 2) * 0.55)[..., None])
    else:
        layer = Image.new("L", (W, H), 0)
        draw = ImageDraw.Draw(layer)
        lw = max(2, int(scale / 600))
        for _ in range(6):
            bx = W * rng.uniform(0.32, 0.62)
            by = H * rng.uniform(0.18, 0.40)
            s = scale * rng.uniform(0.008, 0.014)
            draw.arc([bx - 2 * s, by - s, bx, by + s], 200, 330, fill=255, width=lw)
            draw.arc([bx, by - s, bx + 2 * s, by + s], 210, 340, fill=255, width=lw)
        birds = np.asarray(layer.filter(ImageFilter.GaussianBlur(0.8)), dtype=np.float32) / 255
        c.img = mix(c.img, mix(P.text, P.sky_mid, 0.3), (birds * 0.8)[..., None])
    return c.finish()


def scene_flowfield(P, W, H, portrait):
    """Flow field: milhares de linhas finas seguindo um campo de vento, nas cores de destaque."""
    rng = np.random.default_rng(RNG_SEED)
    scale = min(W, H)
    c = Canvas(P, W, H, portrait, 1.0)
    if c.dark:
        c.img = np.broadcast_to(mix(mix(P.crust, BLACK, 0.2), P.base, (0.5 * c.ys + 0.5 * c.xs)[..., None]), c.img.shape).copy()
        cols = [P.accent, P.pink, P.orange, P.cyan]
    else:
        c.img = np.broadcast_to(mix(P.base, mix(P.crust, P.accent, 0.06), (0.5 * c.ys + 0.5 * c.xs)[..., None]), c.img.shape).copy()
        cols = [mix(P.accent, P.text, 0.15), mix(P.pink, P.text, 0.15), mix(P.orange, P.text, 0.2), mix(P.cyan, P.text, 0.2)]
    fw, fh = 64, max(8, int(64 * H / W))
    field = Image.fromarray((noise2d(rng, fw, fh, 3, fw * 0.6) * 2.2).astype(np.float32), "F")
    ang = np.asarray(field.resize((W // 4, H // 4), Image.BICUBIC)) * np.pi + 0.35
    n = int(2600 * (W * H) / (3840 * 2160)) + 400
    steps = 170
    step = scale * 0.0028
    x = rng.uniform(-0.05, 1.05, n) * W
    y = rng.uniform(-0.05, 1.05, n) * H
    paths = np.zeros((steps, n, 2), np.float32)
    for k in range(steps):
        paths[k, :, 0], paths[k, :, 1] = x, y
        a = ang[np.clip((y / 4).astype(int), 0, ang.shape[0] - 1), np.clip((x / 4).astype(int), 0, ang.shape[1] - 1)]
        x = x + np.cos(a) * step
        y = y + np.sin(a) * step
    layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)
    width = max(1, int(scale / 900))
    t0 = (paths[0, :, 0] / W) * 0.65 + (paths[0, :, 1] / H) * 0.35
    for i in range(n):
        t = np.clip(t0[i] + rng.uniform(-0.12, 0.12), 0, 0.999) * (len(cols) - 1)
        j = int(t)
        col = mix(cols[j], cols[min(j + 1, len(cols) - 1)], t - j)
        length = int(rng.integers(steps // 3, steps))
        pts = [tuple(p) for p in paths[:length, i]]
        alpha = int(255 * (rng.uniform(0.25, 0.70) if c.dark else rng.uniform(0.30, 0.65)))
        draw.line(pts, fill=(int(col[0]), int(col[1]), int(col[2]), alpha), width=width)
    base = Image.fromarray(np.clip(c.img, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
    if c.dark:                                                   # um brilho difuso atrás das linhas
        glow = layer.filter(ImageFilter.GaussianBlur(scale * 0.006))
        base = Image.alpha_composite(base, glow)
    out = Image.alpha_composite(base, layer).convert("RGB")
    vign = np.clip(1 - 0.18 * ((c.xs - 0.5) ** 2 + (c.ys - 0.5) ** 2) * 2.5, 0, 1)
    arr = np.asarray(out, dtype=np.float32)
    arr = arr * vign[..., None] if c.dark else mix(arr, P.base, (1 - vign)[..., None] * 0.6)
    return Image.fromarray(np.clip(arr + rng.uniform(-0.6, 0.6, arr.shape), 0, 255).astype(np.uint8), "RGB")


def scene_rain(P, W, H, portrait):
    """Chuva no vidro: luzes da cidade desfocadas atrás de uma janela com gotas e escorridos (só escuro)."""
    rng = np.random.default_rng(RNG_SEED)
    scale = min(W, H)
    ys = np.linspace(0, 1, H, dtype=np.float32)[:, None]
    bg = mix(mix(P.crust, BLACK, 0.3), mix(P.base, P.accent, 0.10), (ys ** 0.8)[..., None]) * np.ones((1, W, 1), np.float32)
    lights = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    draw = ImageDraw.Draw(lights)
    pal = [at_least(P.yellow, 0.6), at_least(P.orange, 0.55), P.pink, P.accent, P.cyan, mix(P.text, WHITE, 0.3)]
    for _ in range(int(170 * W * H / (3840 * 2160)) + 30):
        r = scale * rng.uniform(0.02, 0.085)
        x, y = rng.uniform(0, W), H * (0.35 + 0.65 * rng.beta(2.2, 1.6))
        col = pal[rng.integers(0, len(pal))]
        draw.ellipse([x - r, y - r, x + r, y + r], fill=(int(col[0]), int(col[1]), int(col[2]), int(255 * rng.uniform(0.35, 0.85))))
    for _ in range(int(40 * W / 3840) + 6):                      # janelas de prédios, faixas verticais de luz
        x, w = rng.uniform(0, W), scale * rng.uniform(0.004, 0.012)
        y0 = H * rng.uniform(0.25, 0.6)
        col = pal[rng.integers(0, 2)]
        draw.rectangle([x, y0, x + w, H], fill=(int(col[0]), int(col[1]), int(col[2]), int(255 * rng.uniform(0.06, 0.16))))
    base = Image.fromarray(np.clip(bg, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
    scene = Image.alpha_composite(base, lights).convert("RGB")
    sharp = np.asarray(scene.filter(ImageFilter.GaussianBlur(scale * 0.010)), dtype=np.float32)
    fog = np.asarray(scene.filter(ImageFilter.GaussianBlur(scale * 0.028)), dtype=np.float32)
    fog = mix(fog, mix(P.surface, P.base, 0.5), 0.12)

    hmap = np.zeros((H, W), np.float32)                           # alturas das gotas: lentes no vidro

    def drop(cx, cy, rx, ry, hgt=1.0):
        x0, x1 = max(0, int(cx - rx - 1)), min(W, int(cx + rx + 2))
        y0, y1 = max(0, int(cy - ry - 1)), min(H, int(cy + ry + 2))
        if x1 <= x0 or y1 <= y0:
            return
        yy, xx = np.mgrid[y0:y1, x0:x1].astype(np.float32)
        d = ((xx - cx) / rx) ** 2 + ((yy - cy) / ry) ** 2
        hmap[y0:y1, x0:x1] = np.maximum(hmap[y0:y1, x0:x1], np.sqrt(np.clip(1 - d, 0, 1)) * hgt)

    u = scale / 2160
    for _ in range(int(7000 * W * H / (3840 * 2160))):          # névoa de gotinhas
        r = u * rng.uniform(2, 6)
        drop(rng.uniform(0, W), rng.uniform(0, H), r, r * rng.uniform(0.85, 1.1), 0.6)
    for _ in range(int(1300 * W * H / (3840 * 2160))):          # gotas médias
        r = u * rng.uniform(7, 26)
        drop(rng.uniform(0, W), rng.uniform(0, H), r * rng.uniform(0.85, 1.05), r, 1.0)
    for _ in range(int(26 * W * H / (3840 * 2160)) + 3):        # gotas grandes que escorreram, com o rastro
        x, y = rng.uniform(0, W), rng.uniform(0.1, 0.95) * H
        r = u * rng.uniform(22, 38)
        drop(x, y, r * 0.9, r * 1.1, 1.0)
        tx, ty = x, y - r
        for _ in range(int(rng.integers(12, 40))):
            tx += u * rng.uniform(-2.5, 2.5)
            ty -= u * rng.uniform(8, 16)
            if ty < 0:
                break
            if rng.uniform() < 0.35:
                drop(tx, ty, u * rng.uniform(4, 10), u * rng.uniform(5, 11), 0.8)
            drop(tx, ty, u * rng.uniform(3, 5), u * 10, 0.45)
    gy, gx = np.gradient(hmap)
    k = u * 42
    sy = np.clip((np.arange(H)[:, None] - gy * k * 6 - (hmap > 0) * u * 4).astype(np.int32), 0, H - 1)
    sx = np.clip((np.arange(W)[None, :] - gx * k * 6).astype(np.int32), 0, W - 1)
    refr = sharp[sy, sx]
    inside = np.clip(hmap * 6, 0, 1)
    img = mix(fog, refr * 1.08, inside[..., None])
    shade = np.clip((-gx - gy) * k, -1, 1)                       # luz vindo de cima, à esquerda
    rim = np.clip(1 - hmap * 4, 0, 1) * inside
    img = img * (1 - 0.30 * rim)[..., None]
    img = mix(img, WHITE, (np.clip(shade, 0, 1) ** 4 * 0.30 * inside)[..., None])
    img += rng.uniform(-0.8, 0.8, img.shape).astype(np.float32)
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8), "RGB")


def scene_sunflowers(P, W, H, portrait):
    """Campo de girassóis sob o sol, com colinas ao longe (só claro)."""
    c = Canvas(P, W, H, portrait, 0.50 if portrait else 0.46)
    rng = c.rng
    scale = min(W, H)
    c.glow(0.14, sigma=0.16)
    gh, gl, gs = colorsys.rgb_to_hls(*(np.clip(P.green, 0, 255) / 255))
    green = P.green if 0.17 <= gh <= 0.45 else \
        np.array(colorsys.hls_to_rgb(0.27, gl, max(gs, 0.35)), dtype=np.float32) * 255   # "verdes" azulados
    sun = at_least(mix(P.yellow, P.orange, 0.2), 0.68, 0.7)
    P.orb, P.orb_glow = sun, at_least(mix(P.yellow, P.orange, 0.5), 0.6, 0.6)
    c.orb(*((0.70, 0.16, 0.07) if portrait else (0.78, 0.18, 0.05)), halo=0.40)
    hills = [mix(mix(P.surface, P.accent, 0.12), green, 0.25), mix(P.overlay, green, 0.45)]
    for i, col in enumerate(hills):
        rr = c.ridge(H * (c.horizon + 0.03 * i), H * (0.07 - 0.02 * i), W * (0.6 - 0.15 * i), octaves=2)
        c.fill(rr, col, fog=0.2, haze=0.25 - 0.1 * i)
    field_top = H * (c.horizon + 0.05)
    field_far = mix(mix(green, P.yellow, 0.45), P.surface, 0.2)
    field_near = mix(green, P.text, 0.35)
    t = np.clip((c.y - field_top) / (H - field_top), 0, 1)
    c.img = np.where((c.y >= field_top)[..., None], mix(field_far, field_near, (t ** 0.7)[..., None]), c.img)

    hh, ll, ss = colorsys.rgb_to_hls(*(np.clip(P.yellow, 0, 255) / 255))
    petal = np.array(colorsys.hls_to_rgb(max(hh, 0.125), max(ll, 0.58), max(ss, 0.8)), dtype=np.float32) * 255
    petal2 = mix(petal, at_least(P.orange, 0.5, 0.7), 0.25)
    disk = mix(mix(P.text, P.orange, 0.30), BLACK, 0.15)
    stem = mix(green, P.text, 0.30)
    leaf = mix(green, P.text, 0.20)
    layer = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    draw = ImageDraw.Draw(layer)

    def rgba(col, a=255):
        return (int(col[0]), int(col[1]), int(col[2]), a)

    flowers = []
    rows = 24
    for row in range(rows):                                     # de longe para perto
        k = row / (rows - 1)
        y = field_top + (H * 1.10 - field_top) * k ** 1.7
        r = scale * (0.004 + 0.070 * k ** 2.4)
        spacing = r * (2.6 + 1.6 * k)
        x = rng.uniform(-spacing, 0)
        while x < W + spacing:
            flowers.append((x + rng.uniform(-0.5, 0.5) * spacing, y + rng.uniform(-0.35, 0.35) * r, r * rng.uniform(0.85, 1.15)))
            x += spacing * rng.uniform(0.8, 1.2)
    for fx, fy, r in flowers:
        if r < scale * 0.006:                                   # longe: só um ponto amarelo
            draw.ellipse([fx - r, fy - r, fx + r, fy + r], fill=rgba(mix(petal, field_far, 0.25)))
            continue
        draw.line([(fx, fy), (fx + r * 0.1, fy + r * 3.2)], fill=rgba(stem), width=max(1, int(r * 0.14)))
        for side in (-1, 1):
            for lk in range(2):
                lx, ly = fx + side * r * 0.1, fy + r * (1.3 + 0.9 * lk) * rng.uniform(0.9, 1.1)
                sz = r * (1.0 - 0.2 * lk)
                pts = [(lx, ly), (lx + side * sz * 0.6, ly - sz * 0.45), (lx + side * sz * 1.4, ly - sz * 0.1),
                       (lx + side * sz * 0.9, ly + sz * 0.3), (lx + side * sz * 0.3, ly + sz * 0.2)]
                draw.polygon(pts, fill=rgba(leaf * (0.9 + 0.12 * lk)))
        npet = 16
        tilt = rng.uniform(0, np.pi)
        for j in range(npet):
            a = tilt + 2 * np.pi * j / npet
            ca, sa = np.cos(a), np.sin(a)
            pl, pw = r * rng.uniform(0.95, 1.1), r * 0.24
            pts = []
            for q in np.linspace(0, np.pi, 7):
                px, py = np.cos(q) * pl * 0.5 + pl * 0.5, np.sin(q) * pw
                pts.append((fx + ca * px - sa * py, fy + (sa * px + ca * py) * 0.92))
            for q in np.linspace(np.pi, 2 * np.pi, 7):
                px, py = np.cos(q) * pl * 0.5 + pl * 0.5, np.sin(q) * pw
                pts.append((fx + ca * px - sa * py, fy + (sa * px + ca * py) * 0.92))
            draw.polygon(pts, fill=rgba(petal if j % 2 else petal2))
        dr = r * 0.42
        draw.ellipse([fx - dr, fy - dr * 0.92, fx + dr, fy + dr * 0.92], fill=rgba(disk))
        if r > scale * 0.02:                                    # sementes no miolo dos de perto
            for q in range(int(40 * r / (scale * 0.05))):
                a, d = q * 2.39996, dr * 0.9 * np.sqrt((q + 0.5) / max(1, int(40 * r / (scale * 0.05))))
                sx, sy = fx + np.cos(a) * d, fy + np.sin(a) * d * 0.92
                sr = max(1, r * 0.025)
                draw.ellipse([sx - sr, sy - sr, sx + sr, sy + sr], fill=rgba(mix(disk, P.orange, 0.35)))
    base = Image.fromarray(np.clip(c.img, 0, 255).astype(np.uint8), "RGB").convert("RGBA")
    c.img = np.asarray(Image.alpha_composite(base, layer).convert("RGB"), dtype=np.float32)
    c.img = mix(c.img, P.sky_horizon, (np.exp(-((c.ys - c.horizon - 0.06) / 0.05) ** 2) * 0.25)[..., None])
    return c.finish()


# id → (label, descrição, função); a ordem é a do seletor
SCENES = {
    "mountains": ("Mountains", "Layered ridges under the moon or the sun", scene_mountains),
    "waves": ("Waves", "Open sea with the light on the water", scene_waves),
    "dunes": ("Dunes", "Soft desert ridges", scene_dunes),
    "forest": ("Forest", "Pine treelines in the mist", scene_forest),
    "city": ("City", "Skyline, windows lit at night", scene_city),
    "aurora": ("Aurora", "Northern lights at night, sun rays by day", scene_aurora),
    "lake": ("Lake", "Mountains mirrored in still water", scene_lake),
    "hills": ("Hills", "Rolling green hills", scene_hills),
    "clouds": ("Clouds", "Big clouds lit from above", scene_clouds),
    "mesa": ("Mesa", "Canyon terraces in warm tones", scene_mesa),
    "retro": ("Retro", "Synthwave sun and perspective grid", scene_retro),
    "polygons": ("Polygons", "Low-poly terrain", scene_polygons),
    "mesh": ("Mesh", "Soft color blobs, no landscape", scene_mesh),
    "nebula": ("Nebula", "Clouds of color over the stars", scene_nebula),
    "bokeh": ("Bokeh", "Out-of-focus lights", scene_bokeh),
    "contours": ("Contours", "Contour lines of an imaginary relief", scene_contours),
    "sumie": ("Sumi-e", "Ink-wash mountains fading into the mist", scene_sumie),
    "papercut": ("Papercut", "Layered paper hills with soft shadows", scene_papercut),
    "pixel": ("Pixel", "Pixel-art valley with a cabin by the lake", scene_pixel),
    "lighthouse": ("Lighthouse", "A lighthouse on the cliffs, its beam at night", scene_lighthouse),
    "flowfield": ("Flow field", "Thousands of fine lines following the wind", scene_flowfield),
    "rain": ("Rain", "Raindrops on the window, city lights behind", scene_rain),
    "sunflowers": ("Sunflowers", "A field of sunflowers under the sun", scene_sunflowers),
}

# cenas de um lado só: id → (lado, par). Na paleta do outro lado a pasta da cena recebe o par (a chuva
# de noite vira os girassóis de dia), então quem a escolheu continua com papel de parede ao virar o
# modo, sem ninguém (barra, lock, Windows) procurar um arquivo que não existe; o seletor não a lista.
SIDES = {"rain": ("dark", "sunflowers"), "sunflowers": ("light", "rain")}


def fits(scene, dark):
    side = SIDES.get(scene, (None,))[0]
    return side is None or side == ("dark" if dark else "light")

LOCK_SCALE = 4          # 3840x2160 -> 960x540
LOCK_BLUR = 4           # raio gaussiano na imagem reduzida (~16 px em 4K, como o blur antigo da tela)
THUMB = (480, 270)

PALETTES = {}           # preenchido em main() (e nos processos filhos, via initializer)


def init_palettes(p):
    global PALETTES
    PALETTES = p


def boot(out, palettes):
    """Imagens da tela de boot: Limine (4K) e Plymouth (1080p, vai dentro do initramfs)."""
    P = Pal("boot", palettes["dracula"], boot=True)
    img = scene_mountains(P, 3840, 2160, False, horizon=0.66, orb=(0.80, 0.20), orb_radius=0.035)
    img.save(f"{out}/boot-limine.png")
    img.resize((1920, 1080), Image.LANCZOS).save(f"{out}/boot-plymouth.png")
    print("ok boot")


def render_job(out, pid, scene, portrait):
    P = Pal(pid, PALETTES[pid])
    W, H = PORTRAIT if portrait else LANDSCAPE
    name = "secondary" if portrait else "primary"
    img = SCENES[scene][2](P, W, H, portrait)
    img.save(f"{out}/{pid}/{scene}/{name}.png")
    return f"{pid}/{scene}/{name}"


def derive(out, pid, scene, dark):
    """Versões lock (pequenas, desfocadas) e a miniatura, a partir das imagens já geradas."""
    for name in ("primary", "secondary"):
        src = f"{out}/{pid}/{scene}/{name}.png"
        if not os.path.exists(src):
            continue
        img = Image.open(src).convert("RGB")
        if name == "primary":
            img.resize(THUMB, Image.LANCZOS).save(f"{out}/{pid}/{scene}/thumb.png")
        img = img.resize((img.width // LOCK_SCALE, img.height // LOCK_SCALE), Image.LANCZOS)
        img = img.filter(ImageFilter.GaussianBlur(LOCK_BLUR))
        if dark:
            img = ImageEnhance.Brightness(img).enhance(0.9)
        img.save(f"{out}/{pid}/{scene}/{name}-lock.png")


def present(out, pid, dark):
    """As cenas prontas da paleta (as de um lado só, só no seu lado: a pasta do outro guarda o par)."""
    return [s for s in SCENES if fits(s, dark) and os.path.exists(f"{out}/{pid}/{s}/primary.png")]


def alias(out, pid, dark):
    """Na paleta do outro lado, a pasta de uma cena de um lado só recebe uma cópia do par."""
    for s, (_, pair) in SIDES.items():
        src = f"{out}/{pid}/{pair}"
        if fits(s, dark) or not os.path.exists(f"{src}/primary.png"):
            continue
        os.makedirs(f"{out}/{pid}/{s}", exist_ok=True)
        for name in os.listdir(src):
            shutil.copyfile(f"{src}/{name}", f"{out}/{pid}/{s}/{name}")


def manifest(out, palettes):
    """<pasta>/<paleta>/scenes.json por paleta e o catálogo <pasta>/scenes.json."""
    rendered = []
    for pid in palettes:
        scenes = present(out, pid, Pal(pid, palettes[pid]).dark)
        if not scenes:
            continue
        rendered.append(pid)
        with open(f"{out}/{pid}/scenes.json", "w") as f:
            json.dump({"palette": pid, "scenes": scenes}, f, indent=2)
            f.write("\n")
    catalog = {"scenes": [dict({"id": s, "label": SCENES[s][0], "description": SCENES[s][1]},
                               **({"only": SIDES[s][0], "pair": SIDES[s][1]} if s in SIDES else {})) for s in SCENES],
               "palettes": rendered}
    with open(f"{out}/scenes.json", "w") as f:
        json.dump(catalog, f, indent=2)
        f.write("\n")
    print("ok scenes.json:", ", ".join(rendered))


def workers():
    """Processos em paralelo: cada render 4K usa ~1 GB no pico; cuidado em VMs pequenas."""
    try:
        with open("/proc/meminfo") as f:
            kb = int(next(l for l in f if l.startswith("MemAvailable")).split()[1])
    except (OSError, StopIteration, ValueError):
        kb = 8 << 20
    return max(1, min(os.cpu_count() or 1, 8, kb // (1536 << 10)))


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("out")
    ap.add_argument("-p", "--palette", action="append", default=[], help="paleta do Theme.qml (repetível)")
    ap.add_argument("--all", action="store_true", help="todas as paletas")
    ap.add_argument("--theme", default=PALETTES_JSON, help="palettes.json de onde ler as paletas")
    ap.add_argument("what", nargs="*", help="cenas, ou: boot | lock | list")
    a = ap.parse_args(argv[1:])
    palettes = load_palettes(a.theme)
    out = a.out.rstrip("/")
    if a.what == ["list"]:
        print("scenes:")
        print("\n".join(f"  {s:<10} {SCENES[s][0]:<10} {SCENES[s][1]}" for s in SCENES))
        print("palettes:", ", ".join(palettes))
        return 0
    os.makedirs(out, exist_ok=True)
    # um gerador por vez: o bar (Wallpapers.qml) trata 75 como "outro está rodando, espero o
    # catálogo dele" (a trava fica em <pasta>/.lock e cai sozinha com o processo)
    lock = open(os.path.join(out, ".lock"), "w")
    try:
        if os.name == "nt":     # Windows (barch-theme): the same lock, through msvcrt
            import msvcrt
            msvcrt.locking(lock.fileno(), msvcrt.LK_NBLCK, 1)
        else:
            import fcntl
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError:
        print("another make_wallpapers.py is rendering into", out, file=sys.stderr)
        return 75
    if a.what == ["boot"]:
        boot(out, palettes)
        return 0
    wanted = list(palettes) if a.all else (a.palette or list(DEFAULT_PALETTES))
    unknown = [p for p in wanted if p not in palettes]
    if unknown:
        print("unknown palette(s):", ", ".join(unknown), "- see 'list'", file=sys.stderr)
        return 2
    if a.what == ["lock"]:
        for pid in wanted:
            dark = Pal(pid, palettes[pid]).dark
            for s in present(out, pid, dark):
                derive(out, pid, s, dark)
            alias(out, pid, dark)
            print("ok lock", pid)
        manifest(out, palettes)
        return 0
    scenes = a.what or list(SCENES)
    unknown = [s for s in scenes if s not in SCENES]
    if unknown:
        print("unknown scene(s):", ", ".join(unknown), "- see 'list'", file=sys.stderr)
        return 2
    # cada paleta desenha as cenas do seu lado; uma de um lado só pedida no outro vira o seu par
    todo = {}
    for pid in wanted:
        dark = Pal(pid, palettes[pid]).dark
        todo[pid] = list(dict.fromkeys(s if fits(s, dark) else SIDES[s][1] for s in scenes))
        for s in todo[pid]:
            os.makedirs(f"{out}/{pid}/{s}", exist_ok=True)
    jobs = [(out, pid, s, p) for pid in wanted for s in todo[pid] for p in (False, True)]
    with ProcessPoolExecutor(max_workers=workers(), initializer=init_palettes, initargs=(palettes,)) as pool:
        for done in pool.map(render_job, *zip(*jobs)):
            print("ok", done, flush=True)
    for pid in wanted:
        dark = Pal(pid, palettes[pid]).dark
        for s in todo[pid]:
            derive(out, pid, s, dark)
        alias(out, pid, dark)
        print("ok lock+thumb", pid, flush=True)
    manifest(out, palettes)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
