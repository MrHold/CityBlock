"""Генерация процедурных текстур для сцены «Городской квартал».

Запуск: python tools/gen_textures.py
Результат: assets/textures/*.png и assets/sky/*.png
"""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
TEX = os.path.join(ROOT, "assets", "textures")
SKY = os.path.join(ROOT, "assets", "sky")
os.makedirs(TEX, exist_ok=True)
os.makedirs(SKY, exist_ok=True)
rng = np.random.default_rng(745)


def noise(h, w, scale, octaves=4):
    """Сумма октав сглаженного шума (value noise), значения 0..1."""
    acc = np.zeros((h, w))
    amp, total = 1.0, 0.0
    for o in range(octaves):
        s = max(1, int(scale / (2 ** o)))
        small = rng.random((h // s + 2, w // s + 2))
        img = Image.fromarray((small * 255).astype(np.uint8)).resize(
            ((w // s + 2) * s, (h // s + 2) * s), Image.BICUBIC)
        acc += amp * (np.asarray(img)[:h, :w] / 255.0)
        total += amp
        amp *= 0.5
    return acc / total


def save(arr, name, folder=TEX):
    arr = np.clip(arr, 0, 255).astype(np.uint8)
    mode = "RGBA" if arr.shape[2] == 4 else "RGB"
    Image.fromarray(arr, mode).save(os.path.join(folder, name))
    print("saved", name)


def tint(gray, color):
    return np.stack([gray * c for c in color], axis=-1)


# --- асфальт и разметка -------------------------------------------------
def asphalt(h, w):
    n = noise(h, w, 32) * 0.5 + rng.random((h, w)) * 0.5
    g = 55 + n * 40
    return tint(g, (1.0, 1.0, 1.03))


def road():
    h, w = 512, 256
    a = asphalt(h, w)
    # сплошные линии по краям, прерывистая по центру
    for x0 in (8, w - 14):
        a[:, x0:x0 + 6] = 215
    a[0:300, w // 2 - 3:w // 2 + 3] = 225
    save(a, "road.png")


def plain_asphalt():
    save(asphalt(512, 512), "asphalt.png")


# --- тротуарная плитка ---------------------------------------------------
def sidewalk():
    h = w = 512
    n = noise(h, w, 16)
    base = 150 + n * 35
    img = tint(base, (1.0, 0.97, 0.92))
    tile = 64
    for i in range(0, w, tile):
        img[:, i:i + 3] *= 0.6
        img[i:i + 3, :] *= 0.6
    # лёгкие различия оттенка плиток
    for ty in range(0, h, tile):
        for tx in range(0, w, tile):
            img[ty:ty + tile, tx:tx + tile] *= 0.92 + rng.random() * 0.12
    save(img, "sidewalk.png")


# --- трава -------------------------------------------------------------
def grass():
    h = w = 512
    n = noise(h, w, 24)
    fine = rng.random((h, w))
    g = 0.55 + 0.3 * n + 0.15 * fine
    img = np.stack([60 * g, 125 * g, 45 * g], axis=-1)
    save(img, "grass.png")


# --- фасады: альфа = 0 там, где стекло окна ------------------------------
def facade(name, wall_fn, win_color, frame_color, win_rect, mullion=False):
    h, w = 256, 512  # одна плитка = 1 этаж (3 м) x 2 окна (6 м)
    img = np.zeros((h, w, 4))
    img[..., :3] = wall_fn(h, w)
    img[..., 3] = 255
    x0, y0, ww, wh = win_rect
    for k in range(2):
        ox = k * w // 2
        fx0, fy0 = ox + x0 - 8, y0 - 8
        img[fy0:fy0 + wh + 16, fx0:fx0 + ww + 16, :3] = frame_color
        glass = np.zeros((wh, ww, 3))
        grad = np.linspace(1.15, 0.75, wh)[:, None]
        glass[:] = np.array(win_color) * grad[..., None] if False else np.array(win_color)
        glass *= grad[..., None]
        img[y0:y0 + wh, ox + x0:ox + x0 + ww, :3] = glass
        img[y0:y0 + wh, ox + x0:ox + x0 + ww, 3] = 0
        # переплёт
        cx = ox + x0 + ww // 2
        img[y0:y0 + wh, cx - 3:cx + 3, :3] = frame_color
        img[y0:y0 + wh, cx - 3:cx + 3, 3] = 255
        if mullion:
            cy = y0 + wh // 3
            img[cy - 3:cy + 3, ox + x0:ox + x0 + ww, :3] = frame_color
            img[cy - 3:cy + 3, ox + x0:ox + x0 + ww, 3] = 255
        # подоконник
        img[y0 + wh + 8:y0 + wh + 16, fx0 - 6:fx0 + ww + 22, :3] = np.array(frame_color) * 0.8
    save(img, name)


def brick_wall(h, w):
    img = np.zeros((h, w, 3))
    n = noise(h, w, 8)
    bh, bw = 16, 48
    for row in range(0, h, bh):
        off = (row // bh) % 2 * (bw // 2)
        for col in range(-bw, w, bw):
            c = np.array([150, 62, 45]) * (0.8 + rng.random() * 0.35)
            x0, x1 = max(0, col + off), min(w, col + off + bw)
            if x1 > x0:
                img[row:row + bh, x0:x1] = c
        img[row:row + 2, :] = (190, 180, 165)
    for col in range(0, w, bw):
        for row in range(0, h, bh):
            off = (row // bh) % 2 * (bw // 2)
            x = (col + off) % w
            img[row:row + bh, x:x + 2] = (190, 180, 165)
    img *= (0.85 + 0.3 * n)[..., None]
    return img


def panel_wall(h, w):
    n = noise(h, w, 16)
    img = tint(190 + n * 30, (1.0, 0.95, 0.85))
    img[h - 4:h, :] *= 0.55
    img[:, 0:3] *= 0.6
    img[:, w // 2:w // 2 + 3] *= 0.6
    img[110:116, :] *= 0.75  # межпанельный шов
    return img


def glass_wall(h, w):
    n = noise(h, w, 16)
    return tint(70 + n * 20, (0.75, 0.82, 0.9))


def facades():
    facade("facade_brick.png", brick_wall, (60, 80, 105), (235, 235, 230), (56, 60, 144, 140))
    facade("facade_panel.png", panel_wall, (70, 90, 110), (245, 245, 245), (60, 70, 136, 120), mullion=True)
    facade("facade_glass.png", glass_wall, (55, 95, 130), (60, 66, 72), (12, 12, 232, 232))


# --- крыша, кора, листва, двускатная крыша -----------------------------
def roof():
    h = w = 256
    n = noise(h, w, 8) * 0.6 + rng.random((h, w)) * 0.4
    save(tint(70 + n * 40, (1.0, 1.0, 1.0)), "roof.png")


def roof_tiles():
    h = w = 256
    img = np.zeros((h, w, 3))
    for row in range(0, h, 32):
        shade = np.linspace(1.0, 0.65, 32)[:, None]
        img[row:row + 32] = np.array([140, 55, 40]) * shade[..., None]
        off = (row // 32) % 2 * 16
        for x in range(off, w, 32):
            img[row:row + 32, x:x + 2] *= 0.5
    img *= (0.85 + 0.3 * noise(h, w, 8))[..., None]
    save(img, "roof_tiles.png")


def bark():
    h, w = 256, 128
    n = noise(h, w * 4, 8)[:, ::4]
    stripes = np.sin(np.linspace(0, 40, w))[None, :] * 0.15
    g = 0.6 + 0.4 * n + stripes
    save(np.stack([90 * g, 65 * g, 45 * g], axis=-1), "bark.png")


def leaves():
    h = w = 256
    img = Image.new("RGB", (w, h), (40, 85, 35))
    d = ImageDraw.Draw(img)
    for _ in range(1400):
        x, y = rng.integers(0, w), rng.integers(0, h)
        r = int(rng.integers(3, 8))
        g = int(rng.integers(80, 160))
        d.ellipse([x - r, y - r // 2, x + r, y + r // 2], fill=(int(g * 0.45), g, int(g * 0.3)))
    img = img.filter(ImageFilter.GaussianBlur(0.6))
    save(np.asarray(img).astype(float), "leaves.png")


def tire():
    h, w = 64, 256
    img = np.full((h, w, 3), 28.0)
    for x in range(0, w, 16):
        img[:, x:x + 5] = 45
    save(img, "tire.png")


def metal():
    h = w = 256
    n = noise(h, w, 4)
    brushed = rng.random((h, 1)) * np.ones((1, w))
    save(tint(150 + 40 * n + 25 * brushed, (0.95, 0.97, 1.0)), "metal.png")


def poster():
    """Рекламный плакат на остановке."""
    img = Image.new("RGB", (256, 512), (30, 120, 190))
    d = ImageDraw.Draw(img)
    for i in range(12):
        y = 40 * i
        d.rectangle([0, y, 256, y + 18], fill=(40 + i * 10, 140, 210))
    d.ellipse([48, 140, 208, 300], fill=(250, 200, 60))
    d.rectangle([30, 380, 226, 420], fill=(255, 255, 255))
    d.rectangle([30, 435, 180, 455], fill=(255, 255, 255))
    save(np.asarray(img).astype(float), "poster.png")


# --- кубическая карта неба ---------------------------------------------
def sky_cubemap():
    size = 512
    faces = {
        "px": lambda u, v: (np.ones_like(u), -v, -u),
        "nx": lambda u, v: (-np.ones_like(u), -v, u),
        "py": lambda u, v: (u, np.ones_like(u), v),
        "ny": lambda u, v: (u, -np.ones_like(u), -v),
        "pz": lambda u, v: (u, -v, np.ones_like(u)),
        "nz": lambda u, v: (-u, -v, -np.ones_like(u)),
    }
    lin = (np.arange(size) + 0.5) / size * 2 - 1
    u, v = np.meshgrid(lin, lin)
    cloud_tex = noise(1024, 1024, 128, octaves=5)
    for name, f in faces.items():
        x, y, z = f(u, v)
        l = np.sqrt(x * x + y * y + z * z)
        x, y, z = x / l, y / l, z / l
        t = np.clip(y, -1, 1)
        horizon = np.array([200, 222, 240])
        zenith = np.array([70, 130, 210])
        ground = np.array([120, 125, 120])
        k = np.clip(t, 0, 1) ** 0.5
        col = horizon * (1 - k)[..., None] + zenith * k[..., None]
        col = np.where((t < 0)[..., None], horizon * 0.8 + (ground - horizon * 0.8) * np.clip(-t * 4, 0, 1)[..., None], col)
        # облака: проекция направления на плоскость облаков
        up = np.clip(y, 0.02, 1)
        cu = ((x / up) * 90 + 512).astype(int) % 1024
        cv = ((z / up) * 90 + 512).astype(int) % 1024
        c = cloud_tex[cv, cu]
        c = np.clip((c - 0.5) * 4, 0, 1) * np.clip(y * 6, 0, 1)
        col = col * (1 - c[..., None] * 0.85) + np.array([250, 250, 252]) * c[..., None] * 0.85
        save(col, name + ".png", SKY)


if __name__ == "__main__":
    road()
    plain_asphalt()
    sidewalk()
    grass()
    facades()
    roof()
    roof_tiles()
    bark()
    leaves()
    tire()
    metal()
    poster()
    sky_cubemap()
