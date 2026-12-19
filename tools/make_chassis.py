#!/usr/bin/env python3
# Boîtier d'Octopus d'après le rendu livré (design/handoff_v1, 3310 x 2476, lumière à 45° en haut à gauche).
#   background.png : calque 01 (boîtier, écran) + calque 02 (sérigraphie) SANS la sérigraphie du bas :
#                    lettres A-D et marquages E / F / accordeur sont dessinés par le plugin (ils s'allument)
#   fs_off.png     : footswitch du calque 03 (ombres comprises), 330 x 330 autour de l'écrou A
#   fs_on.png      : le même avec un léger reflet clair sur les flancs tournés vers la lettre lumineuse
#   ChassisMarks.h : contours vectoriels exacts des marquages (unités du plugin) et boîtes des lettres
import os, math
import numpy as np
from PIL import Image
from skimage import measure

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
H = os.path.join(ROOT, "design", "handoff_v1")
W_PX, H_PX = 3310, 2476
KW, KH = 1249.0, 934.0
SX, SY = W_PX / KW, H_PX / KH
BOTTOM = 2100                                   # sous l'écran (bas de l'écran : 2087,87)

l1 = Image.open(os.path.join(H, "layers", "01_chassis_screen.png")).convert("RGBA")
l2 = np.array(Image.open(os.path.join(H, "layers", "02_silkscreen.png")).convert("RGBA"))
l3 = np.array(Image.open(os.path.join(H, "layers", "03_footswitches_with_shadows.png")).convert("RGBA"))

silk_top = l2.copy(); silk_top[BOTTOM:, :, 3] = 0
bg = Image.alpha_composite(l1, Image.fromarray(silk_top, "RGBA"))
bg.save(os.path.join(ROOT, "background.png"))
print("background.png", bg.size)

# footswitch : écrou A centré en (530 ; 2301,45)
FS_C = (530.0, 2301.45); N = 330
x0, y0 = int(FS_C[0]) - N // 2, int(round(FS_C[1])) - N // 2
spr = l3[y0:y0 + N, x0:x0 + N].astype(np.float64)
Image.fromarray(spr.astype(np.uint8), "RGBA").save(os.path.join(ROOT, "fs_off.png"))
yy, xx = np.mgrid[0:N, 0:N].astype(np.float64)
cx, cy = FS_C[0] - x0, FS_C[1] - y0
rr = np.hypot(xx - cx, yy - cy)
uy = np.clip(-(yy - cy) / (45.0 * SX), 0, 1)
w = uy ** 2 * (spr[..., :3].mean(2) / 255.0) * np.clip((rr - 88.0) / 3.0, 0, 1)    # écrou et bague, pas le bouton
on = spr.copy()
on[..., :3] = np.clip(spr[..., :3] + (w * 46.0)[..., None] * np.array([1.0, 0.97, 0.92]), 0, 255)
Image.fromarray(on.astype(np.uint8), "RGBA").save(os.path.join(ROOT, "fs_on.png"))
print("fs sprite", N, "origine", x0, y0, "centre écrou dans le sprite", cx, cy)

# sérigraphie du bas : contours à 50 % de couverture (bord réel), en unités du plugin
a = l2[:, :, 3].astype(np.float64) / 255.0
a[:BOTTOM] = 0
from scipy import ndimage
lab, n = ndimage.label(a > 0)
objs = ndimage.find_objects(lab)
def rectilinear(c):
    # traits droits : segments presque horizontaux / verticaux remis d'équerre, coins = intersections
    # (le contour à 50 % arrondit les coins anticrénelés d'environ 0,3 px)
    c = measure.approximate_polygon(c, tolerance=0.45)[:-1]
    segs = []
    n_ = len(c)
    for k in range(n_):
        p, q = c[k], c[(k + 1) % n_]
        dy, dx = q[0] - p[0], q[1] - p[1]
        ln = math.hypot(dx, dy)
        if ln < 0.3: continue
        if abs(dy) < 0.2 * ln: segs.append(["H", (p[0] + q[0]) / 2, ln])
        elif abs(dx) < 0.2 * ln: segs.append(["V", (p[1] + q[1]) / 2, ln])
        elif ln < 3.5: continue                                 # biseau d'un coin anticrénelé
        else: return None
    merged = []
    for sg in segs:
        if merged and merged[-1][0] == sg[0]:
            m_ = merged[-1]; t = m_[2] + sg[2]; m_[1] = (m_[1] * m_[2] + sg[1] * sg[2]) / t; m_[2] = t
        else: merged.append(sg)
    if len(merged) > 1 and merged[0][0] == merged[-1][0]:
        m_ = merged.pop(); f_ = merged[0]; t = f_[2] + m_[2]; f_[1] = (f_[1] * f_[2] + m_[1] * m_[2]) / t; f_[2] = t
    if len(merged) % 2: return None
    pts = []
    for k in range(len(merged)):
        s0, s1 = merged[k], merged[(k + 1) % len(merged)]
        y = s0[1] if s0[0] == "H" else s1[1]
        x = s0[1] if s0[0] == "V" else s1[1]
        pts.append((x, y))
    return pts

def contours(ids, straight):
    pad = np.zeros_like(a)
    for i in ids: pad[lab == i + 1] = a[lab == i + 1]
    out = []
    for c in measure.find_contours(pad, 0.5 * 247 / 255):
        pts = rectilinear(c) if straight else None
        if pts is None:
            pts = [(x, y) for (y, x) in measure.approximate_polygon(c, tolerance=0.2)[:-1]]
        out.append("M " + " L ".join("%.3f %.3f" % (x / SX, y / SY) for (x, y) in pts) + " Z")
    return " ".join(out)
comps = sorted(range(n), key=lambda i: (objs[i][0].start, objs[i][1].start))
letters = [i for i in comps if objs[i][0].start < 2200]
marks = [i for i in comps if objs[i][0].start >= 2200]
def cxof(i): return (objs[i][1].start + objs[i][1].stop) / 2
E = [i for i in marks if cxof(i) < 1250]
T = [i for i in marks if 1500 < cxof(i) < 1800]
F = [i for i in marks if cxof(i) > 2000]
assert len(letters) == 4 and len(E) == 2 and len(F) == 2 and len(T) == 5, (len(letters), len(E), len(F), len(T))
boxes = []
for i in sorted(letters, key=cxof):
    pad = np.where(lab == i + 1, a, 0)
    cs = np.vstack(measure.find_contours(pad, 0.5 * 247 / 255))
    boxes.append((cs[:, 1].min() / SX, cs[:, 0].min() / SY, cs[:, 1].max() / SX, cs[:, 0].max() / SY))

# couleur de l'encre : plus claire en haut à gauche (lumière), modèle linéaire sur les pixels pleins
m = l2[BOTTOM:, :, 3] >= 245
ys, xs = np.where(m); ys = ys + BOTTOM
A_ = np.column_stack([np.ones_like(xs), xs, ys]).astype(np.float64)
cr = np.linalg.lstsq(A_, l2[BOTTOM:][m][:, 0].astype(np.float64), rcond=None)[0]
cb = np.linalg.lstsq(A_, l2[BOTTOM:][m][:, 2].astype(np.float64), rcond=None)[0]
g = np.array([cr[1], cr[2]]); u = g / np.linalg.norm(g)         # gradient : vers le haut à gauche, l'encre s'éclaire
p1 = np.array([2780.0, 2380.0]); p0 = p1 + u * 1200.0           # p0 clair, p1 sombre
val = lambda c, p: c[0] + c[1] * p[0] + c[2] * p[1]

with open(os.path.join(ROOT, "ChassisMarks.h"), "w") as f:
    f.write("#pragma once\n// Généré par tools/make_chassis.py depuis design/handoff_v1 (ne pas modifier à la main).\n")
    f.write("// Contours exacts de la sérigraphie du bas (unités du repère 1249 x 934) et boîtes d'encre des lettres A-D.\n")
    f.write("namespace ChassisMarks\n{\n")
    for name, ids, st in (("kE", E, True), ("kTuner", T, False), ("kF", F, True)):
        f.write('    inline const char* %s = "%s";\n' % (name, contours(ids, st)))
    f.write("    // lettres A-D : x0, y0, x1, y1 (encre)\n    inline const float kLetter[4][4] = {\n")
    for b in boxes: f.write("        { %.3ff, %.3ff, %.3ff, %.3ff },\n" % b)
    f.write("    };\n")
    f.write("    // encre : #%02X%02X%02X en (%.1f ; %.1f), #%02X%02X%02X en (%.1f ; %.1f), opacité 247 / 255\n" % (
        round(val(cr, p0)), round(val(cr, p0)), round(val(cb, p0)), p0[0] / SX, p0[1] / SY,
        round(val(cr, p1)), round(val(cr, p1)), round(val(cb, p1)), p1[0] / SX, p1[1] / SY))
    f.write("    inline const float kInk0[5] = { %.1ff, %.1ff, %.1ff, %.3ff, %.3ff };\n" % (val(cr, p0), val(cr, p0), val(cb, p0), p0[0] / SX, p0[1] / SY))
    f.write("    inline const float kInk1[5] = { %.1ff, %.1ff, %.1ff, %.3ff, %.3ff };\n" % (val(cr, p1), val(cr, p1), val(cb, p1), p1[0] / SX, p1[1] / SY))
    f.write("    constexpr float kInkAlpha = 247.0f / 255.0f;\n")
    f.write("    // footswitch : sprite %d px, coin haut gauche (%d ; %d) px\n" % (N, x0, y0))
    f.write("    constexpr float kFsSprX0[4] = { %s };\n" % ", ".join("%.3ff" % ((x0 + 750 * k) / SX) for k in range(4)))
    f.write("    constexpr float kFsSprY0 = %.3ff, kFsSprW = %.3ff, kFsSprH = %.3ff;\n" % (y0 / SY, N / SX, N / SY))
    f.write("    constexpr float kFsX[4] = { %s };\n" % ", ".join("%.3ff" % ((530 + 750 * k) / SX) for k in range(4)))
    f.write("    constexpr float kFsY = %.3ff;\n" % (FS_C[1] / SY))
    f.write("    // écran (calque 01) : x 95, y 177,87, 3120 x 1910 px, coins vifs\n")
    f.write("    constexpr float kGlassX = %.3ff, kGlassY = %.3ff, kGlassW = %.3ff, kGlassH = %.3ff;\n" % (95 / SX, 177.87 / SY, 3120 / SX, 1910 / SY))
    f.write("}\n")
print("ChassisMarks.h écrit")
