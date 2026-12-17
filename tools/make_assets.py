#!/usr/bin/env python3
"""TEEpy Blobs - erzeugt alle Grafiken, die Schrift, Sounds und die Musik.

python tools/make_assets.py   (Windows oder Linux, braucht Pillow + numpy)

Schreibt:
  assets/USRDIR/gfx/atlas.png, font.png, nebula.png
  assets/ICON0.PNG, assets/PIC1.PNG
  source/assets_gen.h (Atlas-Rechtecke, Schrift-Metriken)

Alles ist hier selbst gezeichnet (Musik und Sounds: tools/make_audio.py); die Schrift ist Ubuntu Bold
(Ubuntu Font Licence 1.0, legal/ubuntu-font-copyright.txt).
"""
import math
import os
import random
import struct

import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "assets")
USR = os.path.join(OUT, "USRDIR")
FONT_TTF = os.path.join(ROOT, "tools", "fonts", "Ubuntu-B.ttf")
SS = 4  # Supersampling fuer weiche Kanten

random.seed(1234)
np.random.seed(1234)


def mkdirs():
    for d in ("gfx", "sfx", "music"):
        os.makedirs(os.path.join(USR, d), exist_ok=True)


# --------------------------------------------------------------------------- Bildbausteine

def radial(n, cx=None, cy=None):
    """Abstand jedes Pixels zur Mitte, 0..1 am Rand (n x n)."""
    cx = (n - 1) / 2 if cx is None else cx
    cy = (n - 1) / 2 if cy is None else cy
    y, x = np.mgrid[0:n, 0:n].astype(np.float32)
    return np.sqrt((x - cx) ** 2 + (y - cy) ** 2) / (n / 2), x, y


def to_img(rgb, a):
    arr = np.zeros(rgb.shape[:2] + (4,), np.uint8)
    arr[..., :3] = np.clip(rgb * 255 + 0.5, 0, 255).astype(np.uint8)
    arr[..., 3] = np.clip(a * 255 + 0.5, 0, 255).astype(np.uint8)
    return Image.fromarray(arr, "RGBA")


def down(img, n):
    return img.resize((n, n), Image.LANCZOS)


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0, 1)
    return t * t * (3 - 2 * t)


def ball_body(n=256, rainbow=False):
    """Weisse Kugel mit Schattierung (Licht oben links) und dunklem Rand.
    Wird zur Laufzeit eingefaerbt; der Rand bleibt dunkel."""
    N = n * SS
    d, x, y = radial(N)
    inside = 1 - smoothstep(0.96, 0.985, d)
    outline = smoothstep(0.86, 0.885, d)
    # Licht: Richtung oben links
    nx = (x - (N - 1) / 2) / (N / 2)
    ny = (y - (N - 1) / 2) / (N / 2)
    nz = np.sqrt(np.clip(1 - nx * nx - ny * ny, 0, 1))
    lx, ly, lz = -0.45, -0.6, 0.66
    lam = np.clip(nx * lx + ny * ly + nz * lz, 0, 1)
    shade = 0.55 + 0.45 * lam
    # Randabdunklung (Kugel wirkt runder), weicher Unterlicht-Saum
    shade *= 1 - 0.25 * smoothstep(0.55, 0.88, d)
    rim = smoothstep(0.7, 0.86, d) * np.clip(ny * 0.8 + nx * 0.3, 0, 1) * 0.35
    shade = np.clip(shade + rim, 0, 1)
    if rainbow:
        ang = np.arctan2(ny, nx)
        h = (ang / (2 * math.pi) + 0.5 + d * 0.35) % 1.0
        rgb = hsv_to_rgb(h, np.full_like(h, 0.75), np.ones_like(h))
        rgb = rgb * shade[..., None]
    else:
        rgb = np.repeat(shade[..., None], 3, axis=2)
    out_col = np.array([0.06, 0.05, 0.1])
    rgb = rgb * (1 - outline[..., None]) + out_col * outline[..., None]
    return down(to_img(rgb, inside), n)


def hsv_to_rgb(h, s, v):
    i = np.floor(h * 6).astype(int) % 6
    f = h * 6 - np.floor(h * 6)
    p = v * (1 - s)
    q = v * (1 - f * s)
    t = v * (1 - (1 - f) * s)
    r = np.choose(i, [v, q, p, p, t, v])
    g = np.choose(i, [t, v, v, q, p, p])
    b = np.choose(i, [p, p, t, v, v, q])
    return np.stack([r, g, b], axis=-1)


def ball_shine(n=256):
    """Glanzlicht oben links + kleiner Funkelpunkt, weiss mit Alpha."""
    N = n * SS
    _, x, y = radial(N)
    c = (N - 1) / 2
    # grosser weicher Glanz
    ex = (x - (c - N * 0.17)) / (N * 0.2)
    ey = (y - (c - N * 0.22)) / (N * 0.12)
    rr = np.sqrt(ex * ex + ey * ey)
    a = (1 - smoothstep(0.35, 1.0, rr)) * 0.55
    # kleiner harter Punkt
    px = (x - (c - N * 0.25)) / (N * 0.055)
    py = (y - (c - N * 0.27)) / (N * 0.055)
    pr = np.sqrt(px * px + py * py)
    a = np.maximum(a, (1 - smoothstep(0.6, 1.0, pr)) * 0.95)
    rgb = np.ones((N, N, 3), np.float32)
    return down(to_img(rgb, a), n)


def glow(n=256, power=2.2):
    d, _, _ = radial(n)
    a = np.clip(1 - d, 0, 1) ** power
    return to_img(np.ones((n, n, 3), np.float32), a)


def ring(n=256):
    d, _, _ = radial(n)
    a = np.exp(-((d - 0.86) / 0.06) ** 2) + 0.35 * np.exp(-((d - 0.86) / 0.16) ** 2)
    a = np.clip(a, 0, 1)
    return to_img(np.ones((n, n, 3), np.float32), a)


def spark(n=128):
    """Vierzackiger Funkelstern mit weichem Kern (additiv)."""
    d, x, y = radial(n)
    c = (n - 1) / 2
    ax = np.abs(x - c) / (n / 2)
    ay = np.abs(y - c) / (n / 2)
    arm = np.exp(-(ax / 0.05) ** 2) * np.clip(1 - ay, 0, 1) ** 2.5 + np.exp(-(ay / 0.05) ** 2) * np.clip(1 - ax, 0, 1) ** 2.5
    core = np.clip(1 - d / 0.45, 0, 1) ** 2.5
    a = np.clip(arm + core, 0, 1)
    return to_img(np.ones((n, n, 3), np.float32), a)


def disc(n, outline_frac=0.0, fill=(1, 1, 1), outline=(0.06, 0.05, 0.1)):
    N = n * SS
    d, _, _ = radial(N)
    a = 1 - smoothstep(0.95, 0.99, d)
    rgb = np.ones((N, N, 3), np.float32) * np.array(fill, np.float32)
    if outline_frac > 0:
        o = smoothstep(1 - outline_frac - 0.03, 1 - outline_frac, d)
        rgb = rgb * (1 - o[..., None]) + np.array(outline) * o[..., None]
    return down(to_img(rgb, a), n)


def pupil(n=64):
    N = n * SS
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    dr.ellipse([0, 0, N - 1, N - 1], fill=(14, 12, 22, 255))
    k = N * 0.32
    dr.ellipse([N * 0.18, N * 0.14, N * 0.18 + k, N * 0.14 + k], fill=(255, 255, 255, 255))
    k2 = N * 0.14
    dr.ellipse([N * 0.58, N * 0.56, N * 0.58 + k2, N * 0.56 + k2], fill=(255, 255, 255, 200))
    return img.resize((n, n), Image.LANCZOS)


def mouth(kind, w=128, h=80):
    W, H = w * SS, h * SS
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    dark = (24, 14, 26, 255)
    lw = int(H * 0.11)
    if kind == "smile":
        dr.arc([W * 0.2, -H * 0.55, W * 0.8, H * 0.62], 30, 150, fill=dark, width=lw)
    elif kind == "grin":
        dr.chord([W * 0.12, -H * 0.6, W * 0.88, H * 0.92], 0, 180, fill=dark)
        dr.ellipse([W * 0.33, H * 0.4, W * 0.67, H * 0.95], fill=(235, 90, 110, 255))
        dr.chord([W * 0.12, -H * 0.6, W * 0.88, H * 0.92], 0, 180, outline=dark, width=lw // 2)
        # Zaehne
        dr.rectangle([W * 0.3, H * 0.2, W * 0.7, H * 0.34], fill=(255, 255, 255, 255))
    elif kind == "oh":
        dr.ellipse([W * 0.36, H * 0.12, W * 0.64, H * 0.9], fill=dark)
        dr.ellipse([W * 0.42, H * 0.5, W * 0.58, H * 0.86], fill=(235, 90, 110, 255))
    elif kind == "worry":
        pts = []
        for i in range(41):
            t = i / 40
            pts.append((W * (0.22 + 0.56 * t), H * (0.5 + 0.12 * math.sin(t * math.pi * 3))))
        dr.line(pts, fill=dark, width=lw, joint="curve")
    elif kind == "cat":
        pts = []
        for i in range(41):
            t = i / 40
            pts.append((W * (0.22 + 0.56 * t), H * (0.3 + 0.32 * abs(math.sin(t * math.pi * 2)))))
        dr.line(pts, fill=dark, width=lw, joint="curve")
    return img.resize((w, h), Image.LANCZOS)


def blush(w=64, h=32):
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    ex = (x - (w - 1) / 2) / (w / 2)
    ey = (y - (h - 1) / 2) / (h / 2)
    a = np.clip(1 - np.sqrt(ex * ex + ey * ey), 0, 1) ** 1.5 * 0.8
    rgb = np.ones((h, w, 3), np.float32) * np.array([1.0, 0.45, 0.6])
    return to_img(rgb, a)


def glow_line(w=64, h=64):
    """Quer zur Linie gaussfoermig, laengs konstant (Neon-Waende)."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    t = (y - (h - 1) / 2) / (h / 2)
    a = np.exp(-(t / 0.42) ** 2)
    a = np.clip(a - a.min(), 0, 1) / (1 - a.min())
    return to_img(np.ones((h, w, 3), np.float32), a)


def solid_line(w=32, h=32):
    """Harte Linie mit weichen Kanten (Kern der Neonlinie)."""
    y, x = np.mgrid[0:h, 0:w].astype(np.float32)
    t = np.abs((y - (h - 1) / 2) / (h / 2))
    a = 1 - smoothstep(0.55, 0.95, t)
    return to_img(np.ones((h, w, 3), np.float32), a)


def star5(n=128, filled=True):
    N = n * SS
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    pts = []
    for i in range(10):
        ang = -math.pi / 2 + i * math.pi / 5
        r = N * (0.47 if i % 2 == 0 else 0.2)
        pts.append((N / 2 + r * math.cos(ang), N / 2 + 0.03 * N + r * math.sin(ang)))
    if filled:
        dr.polygon(pts, fill=(255, 255, 255, 255))
    else:
        dr.line(pts + [pts[0]], fill=(255, 255, 255, 255), width=int(N * 0.05), joint="curve")
    return img.resize((n, n), Image.LANCZOS)


def panel(n=128, r=36):
    """Abgerundetes Rechteck fuer 9-Teilung (Ecken r Texel)."""
    N = n * SS
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    dr.rounded_rectangle([0, 0, N - 1, N - 1], radius=r * SS, fill=(255, 255, 255, 255))
    return img.resize((n, n), Image.LANCZOS)


def panel_edge(n=128, r=36, wline=5):
    N = n * SS
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    dr.rounded_rectangle([wline * SS / 2, wline * SS / 2, N - 1 - wline * SS / 2, N - 1 - wline * SS / 2],
                         radius=r * SS, outline=(255, 255, 255, 255), width=wline * SS)
    return img.resize((n, n), Image.LANCZOS)


def lock_icon(n=96):
    N = n * SS
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    dr.arc([N * 0.27, N * 0.08, N * 0.73, N * 0.6], 180, 360, fill=(255, 255, 255, 255), width=int(N * 0.1))
    dr.line([(N * 0.32, N * 0.34), (N * 0.32, N * 0.48)], fill=(255, 255, 255, 255), width=int(N * 0.1))
    dr.line([(N * 0.68, N * 0.34), (N * 0.68, N * 0.48)], fill=(255, 255, 255, 255), width=int(N * 0.1))
    dr.rounded_rectangle([N * 0.18, N * 0.44, N * 0.82, N * 0.94], radius=N * 0.1, fill=(255, 255, 255, 255))
    dr.ellipse([N * 0.44, N * 0.58, N * 0.56, N * 0.7], fill=(0, 0, 0, 0))
    dr.rectangle([N * 0.475, N * 0.64, N * 0.525, N * 0.82], fill=(0, 0, 0, 0))
    return img.resize((n, n), Image.LANCZOS)


def ps_button(kind, n=80):
    """Runde PS-Taste mit Symbol (eigene Zeichnung)."""
    N = n * SS
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    dr.ellipse([0, 0, N - 1, N - 1], fill=(30, 30, 44, 255))
    dr.ellipse([N * 0.04, N * 0.04, N * 0.96, N * 0.96], outline=(90, 90, 120, 255), width=int(N * 0.04))
    w = int(N * 0.085)
    c = N / 2
    s = N * 0.22
    if kind == "cross":
        col = (124, 178, 232, 255)
        dr.line([(c - s, c - s), (c + s, c + s)], fill=col, width=w)
        dr.line([(c - s, c + s), (c + s, c - s)], fill=col, width=w)
    elif kind == "circle":
        col = (255, 102, 102, 255)
        dr.ellipse([c - s, c - s, c + s, c + s], outline=col, width=w)
    elif kind == "square":
        col = (255, 105, 248, 255)
        dr.rectangle([c - s * 0.9, c - s * 0.9, c + s * 0.9, c + s * 0.9], outline=col, width=w)
    elif kind == "triangle":
        col = (64, 226, 160, 255)
        h = s * 1.05
        dr.polygon([(c, c - h), (c + h * 1.1, c + h * 0.75), (c - h * 1.1, c + h * 0.75)], outline=col, width=w)
    return img.resize((n, n), Image.LANCZOS)


def pill_button(label, n_h=80, n_w=160):
    W, H = n_w * SS, n_h * SS
    img = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    dr.rounded_rectangle([0, H * 0.1, W - 1, H * 0.9], radius=H * 0.4, fill=(30, 30, 44, 255))
    dr.rounded_rectangle([W * 0.02, H * 0.13, W * 0.98, H * 0.87], radius=H * 0.37, outline=(90, 90, 120, 255),
                         width=int(H * 0.04))
    f = ImageFont.truetype(FONT_TTF, int(H * 0.42))
    tw = dr.textlength(label, font=f)
    dr.text(((W - tw) / 2, H * 0.27), label, font=f, fill=(230, 230, 240, 255))
    return img.resize((n_w, n_h), Image.LANCZOS)


def stick_icon(n=80):
    N = n * SS
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    dr.ellipse([0, 0, N - 1, N - 1], fill=(30, 30, 44, 255))
    dr.ellipse([N * 0.2, N * 0.2, N * 0.8, N * 0.8], fill=(70, 70, 96, 255))
    dr.ellipse([N * 0.3, N * 0.3, N * 0.7, N * 0.7], fill=(110, 110, 140, 255))
    col = (230, 230, 240, 255)
    dr.polygon([(N * 0.04, N / 2), (N * 0.16, N * 0.4), (N * 0.16, N * 0.6)], fill=col)
    dr.polygon([(N * 0.96, N / 2), (N * 0.84, N * 0.4), (N * 0.84, N * 0.6)], fill=col)
    return img.resize((n, n), Image.LANCZOS)


def dpad_icon(n=80):
    N = n * SS
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    col = (200, 200, 215, 255)
    w = N * 0.3
    dr.rounded_rectangle([N / 2 - w / 2, N * 0.06, N / 2 + w / 2, N * 0.94], radius=N * 0.05, fill=(30, 30, 44, 255))
    dr.rounded_rectangle([N * 0.06, N / 2 - w / 2, N * 0.94, N / 2 + w / 2], radius=N * 0.05, fill=(30, 30, 44, 255))
    dr.polygon([(N * 0.12, N / 2), (N * 0.26, N * 0.4), (N * 0.26, N * 0.6)], fill=col)
    dr.polygon([(N * 0.88, N / 2), (N * 0.74, N * 0.4), (N * 0.74, N * 0.6)], fill=col)
    dr.polygon([(N / 2, N * 0.12), (N * 0.4, N * 0.26), (N * 0.6, N * 0.26)], fill=(120, 120, 140, 255))
    dr.polygon([(N / 2, N * 0.88), (N * 0.4, N * 0.74), (N * 0.6, N * 0.74)], fill=(120, 120, 140, 255))
    return img.resize((n, n), Image.LANCZOS)


def icon_bolt(n=96):
    N = n * SS
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    pts = [(0.58, 0.04), (0.2, 0.56), (0.46, 0.56), (0.36, 0.96), (0.8, 0.4), (0.53, 0.4), (0.66, 0.04)]
    dr.polygon([(x * N, y * N) for x, y in pts], fill=(255, 255, 255, 255))
    return img.resize((n, n), Image.LANCZOS)


def icon_swap(n=96):
    N = n * SS
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    w = int(N * 0.1)
    dr.arc([N * 0.12, N * 0.12, N * 0.88, N * 0.88], 200, 340, fill=(255, 255, 255, 255), width=w)
    dr.arc([N * 0.12, N * 0.12, N * 0.88, N * 0.88], 20, 160, fill=(255, 255, 255, 255), width=w)
    dr.polygon([(N * 0.86, N * 0.2), (N * 0.94, N * 0.46), (N * 0.66, N * 0.4)], fill=(255, 255, 255, 255))
    dr.polygon([(N * 0.14, N * 0.8), (N * 0.06, N * 0.54), (N * 0.34, N * 0.6)], fill=(255, 255, 255, 255))
    return img.resize((n, n), Image.LANCZOS)


def icon_quake(n=96):
    N = n * SS
    img = Image.new("RGBA", (N, N), (0, 0, 0, 0))
    dr = ImageDraw.Draw(img)
    w = int(N * 0.08)
    for k, yy in enumerate((0.3, 0.5, 0.7)):
        pts = []
        for i in range(31):
            t = i / 30
            pts.append((N * (0.08 + 0.84 * t), N * (yy + 0.07 * math.sin(t * math.pi * 4 + k))))
        dr.line(pts, fill=(255, 255, 255, 255), width=w, joint="curve")
    return img.resize((n, n), Image.LANCZOS)


# --------------------------------------------------------------------------- Atlas

class Atlas:
    def __init__(self, size=2048, pad=3):
        self.size = size
        self.img = Image.new("RGBA", (size, size), (0, 0, 0, 0))
        self.pad = pad
        self.x = pad
        self.y = pad
        self.row_h = 0
        self.rects = []

    def add(self, name, img):
        w, h = img.size
        if self.x + w + self.pad > self.size:
            self.x = self.pad
            self.y += self.row_h + self.pad * 2
            self.row_h = 0
        if self.y + h + self.pad > self.size:
            raise SystemExit("Atlas voll")
        # Rand: Kantenpixel wiederholen (bilinear sauber)
        big = Image.new("RGBA", (w + 2, h + 2))
        big.paste(img.resize((w + 2, h + 2), Image.NEAREST), (0, 0))
        big.paste(img, (1, 1))
        self.img.paste(big, (self.x - 1, self.y - 1))
        self.rects.append((name, self.x, self.y, w, h))
        self.x += w + self.pad * 2
        self.row_h = max(self.row_h, h)


def build_atlas():
    at = Atlas(2048)
    at.add("BODY", ball_body(256))
    at.add("RAINBOW", ball_body(256, rainbow=True))
    at.add("SHINE", ball_shine(256))
    at.add("GLOW", glow(256))
    at.add("RING", ring(256))
    at.add("PANEL", panel(128))
    at.add("PANEL_EDGE", panel_edge(128))
    at.add("SPARK", spark(128))
    at.add("EYE", disc(96, outline_frac=0.12))
    at.add("PUPIL", pupil(64))
    at.add("DOT", glow(64, power=1.6))
    at.add("DISC", disc(64))
    for k in ("smile", "grin", "oh", "worry", "cat"):
        at.add("MOUTH_" + k.upper(), mouth(k))
    at.add("BLUSH", blush())
    at.add("LINE_GLOW", glow_line())
    at.add("LINE_CORE", solid_line())
    at.add("STAR", star5(128, True))
    at.add("STAR_OUT", star5(128, False))
    at.add("LOCK", lock_icon(96))
    for k in ("cross", "circle", "square", "triangle"):
        at.add("BTN_" + k.upper(), ps_button(k))
    at.add("BTN_START", pill_button("START"))
    at.add("BTN_SELECT", pill_button("SELECT"))
    at.add("BTN_R1", pill_button("R1", n_w=110))
    at.add("BTN_L1", pill_button("L1", n_w=110))
    at.add("BTN_STICK", stick_icon())
    at.add("BTN_DPAD", dpad_icon())
    at.add("ICON_BOLT", icon_bolt())
    at.add("ICON_SWAP", icon_swap())
    at.add("ICON_QUAKE", icon_quake())
    # Atlas so klein wie moeglich (Hoehe auf Zweierpotenz)
    used_h = max(y + h for _, _, y, _, h in at.rects) + at.pad
    hh = 1
    while hh < used_h:
        hh *= 2
    img = at.img.crop((0, 0, at.size, hh))
    img.save(os.path.join(USR, "gfx", "atlas.png"), optimize=True)
    return at.rects, (at.size, hh)


# --------------------------------------------------------------------------- Schrift

FONT_PX = 72
FONT_PAD = 10
import strings as TXT   # alle Texte in 12 Sprachen (tools/strings.py)


def font_chars():
    chars = set(chr(c) for c in range(32, 127)) | set("ÄÖÜäöüßéèàçñ„“”…–—×·°«»’")
    for v in TXT.S.values():
        for t in v:
            chars |= set(t)
    for t in TXT.LANG_NAMES:
        chars |= set(t)
    chars.discard("\n")
    return sorted(chars)


FONT_CHARS = font_chars()


def build_font():
    f = ImageFont.truetype(FONT_TTF, FONT_PX)
    asc, desc = f.getmetrics()
    W = 2048
    img = Image.new("L", (W, 2048), 0)
    x = y = FONT_PAD
    row_h = asc + desc + 2 * FONT_PAD
    glyphs = []
    for ch in FONT_CHARS:
        bbox = f.getbbox(ch)  # relativ zum Ursprung oben (Ascender-Linie)
        adv = f.getlength(ch)
        if ch == " ":
            glyphs.append((ord(ch), 0, 0, 0, 0, 0, 0, adv))
            continue
        gw = bbox[2] - bbox[0] + 2 * FONT_PAD
        gh = bbox[3] - bbox[1] + 2 * FONT_PAD
        if x + gw > W:
            x = FONT_PAD
            y += row_h
        g = Image.new("L", (gw, gh), 0)
        ImageDraw.Draw(g).text((FONT_PAD - bbox[0], FONT_PAD - bbox[1]), ch, font=f, fill=255)
        img.paste(g, (x, y))
        # xoff/yoff: Lage der Glyphen-Box relativ zum Stift (oben = Ascender-Linie)
        glyphs.append((ord(ch), x, y, gw, gh, bbox[0] - FONT_PAD, bbox[1] - FONT_PAD, adv))
        x += gw + 2
    used = y + row_h
    hh = 1
    while hh < used:
        hh *= 2
    core = img.crop((0, 0, W, hh))
    blur = core.filter(ImageFilter.GaussianBlur(5.5))
    # Leuchten verstaerken (sonst zu schwach)
    blur = blur.point(lambda v: min(255, int(v * 2.4)))
    # Weisse Texel, Alpha = Glyph; unten die weichgezeichnete Fassung
    full = Image.new("RGBA", (W, hh * 2), (255, 255, 255, 0))
    a = Image.new("L", (W, hh * 2), 0)
    a.paste(core, (0, 0))
    a.paste(blur, (0, hh))
    full.putalpha(a)
    full.save(os.path.join(USR, "gfx", "font.png"), optimize=True)
    return glyphs, asc, desc, (W, hh * 2), hh


# --------------------------------------------------------------------------- Hintergrund

def build_nebula(w=1024, h=576):
    rng = np.random.default_rng(7)
    acc = np.zeros((h, w, 3), np.float32)
    cols = [(0.35, 0.15, 0.75), (0.1, 0.35, 0.85), (0.75, 0.15, 0.55), (0.1, 0.6, 0.7)]
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    for i in range(26):
        cx, cy = rng.uniform(0, w), rng.uniform(0, h)
        sx, sy = rng.uniform(60, 260), rng.uniform(40, 180)
        c = np.array(cols[i % len(cols)], np.float32) * rng.uniform(0.35, 0.9)
        g = np.exp(-(((xx - cx) / sx) ** 2 + ((yy - cy) / sy) ** 2))
        acc += g[..., None] * c
    # feines Rauschen gegen Banding
    noise = rng.normal(0, 0.012, (h, w, 1)).astype(np.float32)
    acc = np.clip(acc * 0.55 + noise, 0, 1)
    img = Image.fromarray((acc * 255).astype(np.uint8), "RGB").filter(ImageFilter.GaussianBlur(3))
    img = img.convert("RGBA")
    img.putalpha(255)
    img.save(os.path.join(USR, "gfx", "nebula.png"), optimize=True)


# --------------------------------------------------------------------------- XMB-Bilder

BALL_COLORS = [
    (0x36, 0xD6, 0xFF), (0x3C, 0x7B, 0xFF), (0x9B, 0x5C, 0xFF), (0xFF, 0x5C, 0xD1),
    (0xFF, 0x3B, 0x3B), (0xFF, 0x8A, 0x1F), (0xFF, 0xD2, 0x1F), (0x7C, 0xFF, 0x4F),
    (0xF0, 0xF0, 0xFF), (0xFF, 0xC6, 0x40), None,
]


def tint(img, col):
    a = np.asarray(img).astype(np.float32) / 255
    a[..., 0] *= col[0] / 255
    a[..., 1] *= col[1] / 255
    a[..., 2] *= col[2] / 255
    return Image.fromarray((a * 255).astype(np.uint8), "RGBA")


def face_ball(size, col, mood="smile", rainbow=False):
    base = ball_body(256, rainbow=rainbow)
    if not rainbow:
        base = tint(base, col)
    im = base.copy()
    im.alpha_composite(ball_shine(256))
    e = disc(96, outline_frac=0.12).resize((80, 80), Image.LANCZOS)
    p = pupil(64).resize((40, 40), Image.LANCZOS)
    for ex in (128 - 44, 128 + 44):
        im.alpha_composite(e, (ex - 40, 98 - 40))
        im.alpha_composite(p, (ex - 20 + 6, 98 - 20 + 6))
    m = mouth(mood).resize((96, 60), Image.LANCZOS)
    im.alpha_composite(m, (128 - 48, 150))
    return im.resize((size, size), Image.LANCZOS)


def glow_under(canvas, cx, cy, r, col):
    g = glow(256).resize((int(r * 4.2), int(r * 4.2)), Image.LANCZOS)
    g = tint(g, col)
    arr = np.asarray(g).astype(np.float32)
    arr[..., 3] *= 0.7
    g = Image.fromarray(arr.astype(np.uint8), "RGBA")
    canvas.alpha_composite(g, (int(cx - g.size[0] / 2), int(cy - g.size[1] / 2)))


def build_xmb_images():
    # PIC1: 1920x1080 Hintergrund mit Kugeln
    w, h = 1920, 1080
    yy = np.linspace(0, 1, h, dtype=np.float32)[:, None]
    top = np.array([0.03, 0.04, 0.12], np.float32)
    bot = np.array([0.09, 0.04, 0.18], np.float32)
    bg = top + (bot - top) * yy[..., None]
    bg = np.broadcast_to(bg, (h, w, 3)).copy()
    pic = to_img(bg, np.ones((h, w), np.float32))
    neb = Image.open(os.path.join(USR, "gfx", "nebula.png")).convert("RGB").resize((w, h), Image.BICUBIC)
    pic = Image.fromarray(np.clip(np.asarray(pic.convert("RGB")).astype(np.int32) + np.asarray(neb).astype(np.int32) // 2,
                                  0, 255).astype(np.uint8), "RGB").convert("RGBA")
    dr = ImageDraw.Draw(pic)
    for gx in range(0, w, 64):
        dr.line([(gx, 0), (gx, h)], fill=(60, 110, 200, 40))
    for gy in range(0, h, 64):
        dr.line([(0, gy), (w, gy)], fill=(60, 110, 200, 40))
    rng = random.Random(3)
    spots = [(1380, 760, 230, 10, "grin"), (1620, 860, 150, 6, "smile"), (1210, 900, 120, 4, "oh"),
             (1500, 560, 120, 8, "cat"), (1745, 640, 95, 3, "smile"), (1130, 700, 80, 1, "smile"),
             (1300, 470, 70, 5, "grin"), (1650, 420, 60, 0, "smile"), (1820, 960, 70, 2, "smile")]
    for cx, cy, r, lv, mood in spots:
        col = BALL_COLORS[lv] or (255, 255, 255)
        glow_under(pic, cx, cy, r, col)
    for cx, cy, r, lv, mood in spots:
        b = face_ball(int(r * 2), BALL_COLORS[lv], mood, rainbow=(lv == 10))
        pic.alpha_composite(b, (int(cx - r), int(cy - r)))
    sp = spark(128)
    for i in range(70):
        s = rng.uniform(14, 60)
        x, y = rng.uniform(0, w), rng.uniform(0, h)
        g = sp.resize((int(s), int(s)), Image.LANCZOS)
        arr = np.asarray(g).astype(np.float32)
        arr[..., 3] *= rng.uniform(0.3, 1.0)
        pic.alpha_composite(Image.fromarray(arr.astype(np.uint8), "RGBA"), (int(x - s / 2), int(y - s / 2)))
    pic.convert("RGB").save(os.path.join(OUT, "PIC1.PNG"), optimize=True)

    # ICON0: 320x176
    iw, ih = 320, 176
    icon = to_img(np.broadcast_to(top + (bot - top) * np.linspace(0, 1, ih, dtype=np.float32)[:, None, None], (ih, iw, 3)).copy(),
                  np.ones((ih, iw), np.float32))
    for cx, cy, r, lv, mood in [(70, 112, 52, 10, "grin"), (250, 120, 44, 4, "smile"), (160, 140, 30, 1, "oh"),
                                (210, 62, 22, 6, "smile"), (32, 44, 18, 3, "smile")]:
        glow_under(icon, cx, cy, r, BALL_COLORS[lv] or (255, 255, 255))
        b = face_ball(int(r * 2), BALL_COLORS[lv], mood, rainbow=(lv == 10))
        icon.alpha_composite(b, (int(cx - r), int(cy - r)))
    f = ImageFont.truetype(FONT_TTF, 50)
    txt = Image.new("RGBA", (iw, ih), (0, 0, 0, 0))
    td = ImageDraw.Draw(txt)
    t1 = "TEEpy Blobs"
    tw = td.textlength(t1, font=f)
    td.text(((iw - tw) / 2, 14), t1, font=f, fill=(255, 255, 255, 255))
    glowt = txt.filter(ImageFilter.GaussianBlur(5))
    garr = np.asarray(glowt).astype(np.float32)
    garr[..., 0] = 90
    garr[..., 1] = 220
    garr[..., 2] = 255
    garr[..., 3] = np.clip(garr[..., 3] * 2.5, 0, 255)
    icon.alpha_composite(Image.fromarray(garr.astype(np.uint8), "RGBA"))
    icon.alpha_composite(txt)
    icon.save(os.path.join(OUT, "ICON0.PNG"), optimize=True)


# Ton: tools/make_audio.py (nur Stimmen, a cappella)


# --------------------------------------------------------------------------- C-Header

def c_str(t):
    return '"' + t.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def write_lang_header():
    TXT.check()
    keys = list(TXT.S.keys())
    lines = ["/* erzeugt von tools/make_assets.py aus tools/strings.py - nicht von Hand aendern */",
             "#ifndef BLOBS_LANG_GEN_H", "#define BLOBS_LANG_GEN_H", "",
             "#define LANG_COUNT %d" % len(TXT.LANGS), "", "enum {"]
    lines += ["\tS_%s," % k for k in keys] + ["\tS_COUNT", "};", ""]
    lines.append("static const char *const g_lang_name[LANG_COUNT] = { %s };" % ", ".join(c_str(n) for n in TXT.LANG_NAMES))
    lines.append("static const char g_lang_sep[LANG_COUNT] = { %s };" % ", ".join("'%s'" % c for c in TXT.LANG_SEP))
    lines.append("")
    lines.append("static const char *const g_str[LANG_COUNT][S_COUNT] = {")
    for li, code in enumerate(TXT.LANGS):
        lines.append("\t{   /* %s */" % code)
        for k in keys:
            lines.append("\t\t%s," % c_str(TXT.S[k][li]))
        lines.append("\t},")
    lines += ["};", "", "#endif", ""]
    with open(os.path.join(ROOT, "source", "lang_gen.h"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print("lang_gen.h: %d Texte x %d Sprachen" % (len(keys), len(TXT.LANGS)))


def write_header(rects, atlas_size, glyphs, asc, desc, font_size, font_half):
    lines = ["/* erzeugt von tools/make_assets.py - nicht von Hand aendern */",
             "#ifndef BLOBS_ASSETS_GEN_H", "#define BLOBS_ASSETS_GEN_H", "",
             "#define ATLAS_W %d" % atlas_size[0], "#define ATLAS_H %d" % atlas_size[1], "",
             "typedef struct { float x, y, w, h; } atlas_rect;", "", "enum {"]
    for name, *_ in rects:
        lines.append("\tA_%s," % name)
    lines.append("\tA_COUNT")
    lines.append("};")
    lines.append("")
    lines.append("static const atlas_rect atlas_rects[A_COUNT] = {")
    for name, x, y, w, h in rects:
        lines.append("\t{ %d, %d, %d, %d },   /* %s */" % (x, y, w, h, name))
    lines.append("};")
    lines.append("")
    lines.append("#define FONT_PX %d" % FONT_PX)
    lines.append("#define FONT_ASC %d" % asc)
    lines.append("#define FONT_DESC %d" % desc)
    lines.append("#define FONT_TEX_W %d" % font_size[0])
    lines.append("#define FONT_TEX_H %d" % font_size[1])
    lines.append("#define FONT_GLOW_DY %d   /* weichgezeichnete Fassung liegt so viel tiefer */" % font_half)
    lines.append("#define FONT_GLYPHS %d" % len(glyphs))
    lines.append("")
    lines.append("typedef struct { unsigned cp; short x, y, w, h, xo, yo; float adv; } font_glyph;")
    lines.append("")
    lines.append("/* nach cp sortiert */")
    lines.append("static const font_glyph font_glyphs[FONT_GLYPHS] = {")
    for g in sorted(glyphs, key=lambda g: g[0]):
        lines.append("\t{ %d, %d, %d, %d, %d, %d, %d, %.3ff }," % g)
    lines.append("};")
    lines.append("")
    lines.append("#endif")
    with open(os.path.join(ROOT, "source", "assets_gen.h"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


def main():
    mkdirs()
    rects, asz = build_atlas()
    print("atlas", asz, len(rects), "Teile")
    glyphs, asc, desc, fsz, fhalf = build_font()
    print("font", fsz, len(glyphs), "Zeichen")
    build_nebula()
    write_header(rects, asz, glyphs, asc, desc, fsz, fhalf)
    write_lang_header()
    build_xmb_images()
    print("XMB-Bilder fertig")


if __name__ == "__main__":
    main()
