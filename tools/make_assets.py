"""Genera Assets/ a partir de tools/reference.png (1344x756, RGBA). Requiere numpy y opencv-python."""
from pathlib import Path
import cv2
import numpy as np

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "Assets"
OUT.mkdir(exist_ok=True)
ref = cv2.imread(str(ROOT / "tools/reference.png"), cv2.IMREAD_UNCHANGED)
X0, Y0, W, H = 24, 26, 1296, 704

# Transparencia: solo la mayor region opaca
n, lab, st, _ = cv2.connectedComponentsWithStats((ref[..., 3] > 60).astype(np.uint8))
main = (lab == 1 + np.argmax(st[1:, cv2.CC_STAT_AREA])).astype(np.uint8)
ref[..., 3] = ref[..., 3] * cv2.dilate(main, np.ones((3, 3), np.uint8))
rgb = ref[..., :3].copy()

# ---- Pantalla vacia: se borra la onda y el glitch dibujados ----
x0, y0, x1, y1 = 455, 273, 888, 487
rows = np.median(rgb[y0:y1, 455:470].astype(np.float32), axis=1, keepdims=True)   # cristal limpio
top = np.median(rgb[y0:y0 + 3, x0:x1].astype(np.float32), axis=(0, 1))
bottom = np.median(rgb[y1 - 3:y1, x0:x1].astype(np.float32), axis=(0, 1))
t = np.linspace(0, 1, y1 - y0)[:, None, None]
fill = np.repeat(top * (1 - t) + bottom * t, x1 - x0, axis=1)
fill += np.random.default_rng(5).normal(0, 0.8, (y1 - y0, x1 - x0, 1))
fill[::3] *= 0.94                                                                 # lineas del cristal
mask = np.zeros((y1 - y0, x1 - x0), np.uint8)
cv2.rectangle(mask, (2, 2), (x1 - x0 - 3, y1 - y0 - 3), 255, -1)
m = cv2.GaussianBlur(mask, (5, 5), 0)[..., None] / 255.0
rgb[y0:y1, x0:x1] = np.clip(rgb[y0:y1, x0:x1] * (1 - m) + fill * m, 0, 255).astype(np.uint8)

# ---- Perillas: se extrae la linea indicadora (vertical, de RANDOM) y se borra de ambas ----
def erase(cx, cy):
    g = cv2.cvtColor(rgb[cy - 46:cy + 8, cx - 30:cx + 30], cv2.COLOR_BGR2GRAY)
    line = (g < 130).astype(np.uint8) * 255
    big = cv2.dilate(line, np.ones((5, 5), np.uint8))
    rgb[cy - 46:cy + 8, cx - 30:cx + 30] = cv2.inpaint(rgb[cy - 46:cy + 8, cx - 30:cx + 30], big, 5, cv2.INPAINT_TELEA)

KS = 96
rc = (796, 622)
patch = ref[rc[1] - KS // 2:rc[1] + KS // 2, rc[0] - KS // 2:rc[0] + KS // 2, :3].astype(np.float32)
g = cv2.cvtColor(patch.astype(np.uint8), cv2.COLOR_BGR2GRAY).astype(np.float32)
a = np.clip((200 - g) / 130.0, 0, 1)
keep = np.zeros_like(a)
keep[KS // 2 - 44:KS // 2 + 2, KS // 2 - 6:KS // 2 + 7] = 1
a *= keep
cv2.imwrite(str(OUT / "indicator.png"),
            np.dstack([np.full((KS, KS, 3), (38, 36, 36), np.float32), a * 255]).astype(np.uint8))
erase(548, 622)
erase(796, 622)

# ---- LEDs: encendido (con halo) y apagado en el fondo ----
for name, (cx, cy) in (("pink", (447, 550)), ("cyan", (897, 550))):
    r = 20
    crop = rgb[cy - r:cy + r, cx - r:cx + r].astype(np.float32)
    yy, xx = np.mgrid[0:2 * r, 0:2 * r]
    d = np.hypot(xx - r + 0.5, yy - r + 0.5)
    core = np.clip(9.5 - d, 0, 1)
    halo = np.clip(1 - d / r, 0, 1) ** 1.5 * 0.7
    tint = np.median(crop[r - 5:r + 5, r - 5:r + 5], axis=(0, 1))
    color = crop * core[..., None] + tint * (1 - core[..., None])
    cv2.imwrite(str(OUT / f"led_{name}.png"),
                np.dstack([color, np.maximum(core, halo) * 255]).astype(np.uint8))
    gray = cv2.cvtColor(crop.astype(np.uint8), cv2.COLOR_BGR2GRAY).astype(np.float32)[..., None]
    dim = (np.repeat(gray, 3, axis=2) * 0.45 + tint * 0.25)
    outer = np.clip(16 - d, 0, 1)[..., None]
    paper = np.median(rgb[cy - 28:cy - 22, cx - 10:cx + 10].astype(np.float32), axis=(0, 1))
    base = crop * (1 - outer) + paper * outer
    rgb[cy - r:cy + r, cx - r:cx + r] = np.clip(base * (1 - core[..., None]) + dim * core[..., None], 0, 255).astype(np.uint8)

out = np.dstack([rgb, ref[..., 3]])
cv2.imwrite(str(OUT / "chassis.png"), out[Y0:Y0 + H, X0:X0 + W])
print("Assets listos")
