# OCTOPUS (NINE HANDS | DSP) - notice PDF en français, illustrée avec les écrans réels du plugin.
# 1. Captures : OctopusNotice design/shots (cible OctopusNotice de tools/render)
# 2. python3 tools/manual.py            -> docs/Octopus_Notice_FR_v<version>.pdf
import os, re, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from reportlab.lib.pagesizes import A4
from reportlab.lib.units import mm
from reportlab.lib import colors
from reportlab.lib.styles import ParagraphStyle
from reportlab.platypus import (BaseDocTemplate, PageTemplate, NextPageTemplate, Frame, Paragraph, Spacer, Image as RLImage,
                                Table, TableStyle, PageBreak, KeepTogether, CondPageBreak)
from reportlab.platypus.tableofcontents import TableOfContents
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHOTS = os.path.join(ROOT, "design", "shots")
VERSION = re.search(r"project\(WigaOctopus VERSION ([0-9.]+)", open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8").read()).group(1)
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "docs", "Octopus_Notice_FR_v" + VERSION + ".pdf")
TMP = os.path.join("/tmp", "octopus_notice"); os.makedirs(TMP, exist_ok=True); os.makedirs(os.path.dirname(os.path.abspath(OUT)), exist_ok=True)

for n, f in (("Pop", "Poppins-Regular"), ("PopL", "Poppins-Light"), ("PopM", "Poppins-Medium"), ("PopB", "Poppins-Bold")):
    pdfmetrics.registerFont(TTFont(n, os.path.join(ROOT, "fonts", f + ".ttf")))
pdfmetrics.registerFont(TTFont("Title", os.path.join(ROOT, "tools", "manual_fonts", "BarlowCondensed-ExtraBold.ttf")))
pdfmetrics.registerFontFamily("Pop", normal="Pop", bold="PopM", italic="PopL", boldItalic="PopM")

ACC, ACC_L = colors.HexColor("#1E9BD0"), colors.HexColor("#6FC8FF")
DARK, GREY, LIGHT, RULE = colors.HexColor("#1A1C22"), colors.HexColor("#5E6570"), colors.HexColor("#EDF6FB"), colors.HexColor("#D5DDE5")
W = A4[0] - 40 * mm

# ------------------------------------------------------------------ images
def jpg(im, name, q=90):
    p = os.path.join(TMP, name + ".jpg"); im.convert("RGB").save(p, quality=q, subsampling=0); return p

def shot(name): return Image.open(os.path.join(SHOTS, name + ".png")).convert("RGB")

def screen(name):                                    # l'écran seul (zone de la vitre, repère 1249 x 934)
    im = shot(name); k = im.height / 934.0
    return jpg(im.crop((round(35 * k), round(66 * k), round(1214 * k), round(789 * k))), "scr_" + name)

def crop(name, x0, y0, x1, y1):                      # détail d'une capture (repère 1249 x 934)
    im = shot(name); k = im.height / 934.0; return jpg(im.crop((round(x0 * k), round(y0 * k), round(x1 * k), round(y1 * k))), "crop_" + name)

def menu(name):                                      # menu clic droit : fond sombre rogné au plus juste
    im = shot(name); a = np.asarray(im).astype(int); m = (np.abs(a - np.array([8, 9, 12])).max(axis=2) > 6)
    ys, xs = np.where(m); im = im.crop((max(0, xs.min() - 8), max(0, ys.min() - 8), xs.max() + 9, ys.max() + 9))
    return jpg(im, "menu_" + name)

def annotated():                                     # vue d'ensemble numérotée (repère 1249 x 934)
    im = shot("preset"); k = im.height / 934.0; d = ImageDraw.Draw(im)
    f = ImageFont.truetype(os.path.join(ROOT, "fonts", "Poppins-Bold.ttf"), round(17 * k))
    for n, x, y in MARKS:
        r = 14 * k; x *= k; y *= k
        d.ellipse((x - r, y - r, x + r, y + r), fill=(255, 255, 255), outline=(30, 155, 208), width=round(3 * k))
        d.text((x, y + k), str(n), font=f, fill=(10, 80, 120), anchor="mm")
    return jpg(im, "annotated", 92)

def cover():                                         # pédale détourée, reflet au sol, halo très doux de la couleur d'accent
    im = shot("preset"); a = Image.open(os.path.join(ROOT, "background.png")).split()[-1].resize(im.size, Image.LANCZOS)
    cut = Image.new("RGBA", im.size, (0, 0, 0, 0)); cut.paste(im, (0, 0), a); cut = cut.crop(cut.getbbox())
    w, h = cut.size; pad = int(w * 0.16)
    cv = Image.new("RGBA", (w + 2 * pad, h + pad + int(h * 0.2)), (0, 0, 0, 255))
    yy, xx = np.mgrid[0:cv.height, 0:cv.width].astype(np.float64)
    g = np.exp(-(((xx - cv.width / 2) / (w * 0.50)) ** 2 + ((yy - pad - h * 0.45) / (h * 0.46)) ** 2)) * 42
    g *= np.clip(np.minimum.reduce([xx, cv.width - 1 - xx, yy, cv.height - 1 - yy]) / (pad * 0.9), 0, 1) ** 2
    cv = Image.alpha_composite(cv, Image.fromarray(np.dstack([g * 0.18, g * 0.62, g, np.full_like(g, 255)]).astype(np.uint8), "RGBA"))
    r = np.array(cut.transpose(Image.FLIP_TOP_BOTTOM)).astype(np.float64)
    r[..., 3] *= (np.clip(1 - np.arange(h) / (h * 0.18), 0, 1) ** 1.6 * 0.20)[:, None]
    cv.alpha_composite(Image.fromarray(r.astype(np.uint8), "RGBA").crop((0, 0, w, int(h * 0.19))), (pad, pad + h + 4)); cv.alpha_composite(cut, (pad, pad))
    return jpg(cv, "cover", 93), w, h, pad, cv.size

def img(path, width):
    w, h = Image.open(path).size; return RLImage(path, width=width, height=width * h / w)

# ------------------------------------------------------------------ styles
def ps(name, **k): return ParagraphStyle(name, **k)
S = {
    "h1": ps("h1", fontName="PopB", fontSize=19, leading=24, textColor=ACC, spaceBefore=16, spaceAfter=7, keepWithNext=1),
    "h2": ps("h2", fontName="PopM", fontSize=12.5, leading=16.5, textColor=DARK, spaceBefore=9, spaceAfter=3, keepWithNext=1),
    "p": ps("p", fontName="Pop", fontSize=10, leading=14.6, textColor=DARK, spaceAfter=5),
    "li": ps("li", fontName="Pop", fontSize=10, leading=14.6, textColor=DARK, spaceAfter=3, leftIndent=11, bulletIndent=1),
    "num": ps("num", fontName="Pop", fontSize=10, leading=14.6, textColor=DARK, spaceAfter=3.5, leftIndent=16, bulletIndent=0),
    "cap": ps("cap", fontName="Pop", fontSize=8.4, leading=11.4, textColor=GREY, spaceBefore=3, spaceAfter=6),
    "cell": ps("cell", fontName="Pop", fontSize=9.2, leading=12.6, textColor=DARK),
    "cellb": ps("cellb", fontName="PopM", fontSize=9.2, leading=12.6, textColor=DARK),
    "note": ps("note", fontName="Pop", fontSize=9.6, leading=13.8, textColor=DARK),
    "toc": ps("toc", fontName="Pop", fontSize=11, leading=20, textColor=DARK),
}
def P(t, s="p", **k): return Paragraph(t, S[s], **k)
def H1(t): p = P(t, "h1"); p.toc = t; return p
def H2(t): return P(t, "h2")
def ul(*items): return [P(i, "li", bulletText="•") for i in items]
def ol(*items): return [P(i, "num", bulletText=f"{n}.") for n, i in enumerate(items, 1)]
def note(t):
    b = Table([[P(t, "note")]], colWidths=[W]); b.setStyle(TableStyle([("BACKGROUND", (0, 0), (-1, -1), LIGHT), ("LEFTPADDING", (0, 0), (-1, -1), 9), ("RIGHTPADDING", (0, 0), (-1, -1), 9),
        ("TOPPADDING", (0, 0), (-1, -1), 6), ("BOTTOMPADDING", (0, 0), (-1, -1), 7), ("LINEBEFORE", (0, 0), (0, -1), 2.4, ACC)]))
    return KeepTogether([Spacer(1, 2 * mm), b, Spacer(1, 3 * mm)])
def table(rows, widths, header=True):
    t = Table([[P(c, "cellb" if (header and r == 0) or (not header and i == 0) else "cell") for i, c in enumerate(row)] for r, row in enumerate(rows)], colWidths=widths, repeatRows=1 if header else 0)
    st = [("VALIGN", (0, 0), (-1, -1), "TOP"), ("LINEBELOW", (0, 0), (-1, -1), 0.3, RULE), ("TOPPADDING", (0, 0), (-1, -1), 3.4), ("BOTTOMPADDING", (0, 0), (-1, -1), 4), ("LEFTPADDING", (0, 0), (-1, -1), 5)]
    if header: st += [("BACKGROUND", (0, 0), (-1, 0), LIGHT), ("LINEBELOW", (0, 0), (-1, 0), 0.8, ACC)]
    t.setStyle(TableStyle(st)); return t
def fig(path, cap, width=1.0): return KeepTogether([Spacer(1, 1.5 * mm), img(path, W * width), P(cap, "cap")])
def side(left, path, w_img=0.42, cap=None):          # texte à gauche, image à droite
    g = 6 * mm; wi = W * w_img; r = [img(path, wi)] + ([P(cap, "cap")] if cap else [])
    t = Table([[left, r]], colWidths=[W - wi - g, wi + g]); t.setStyle(TableStyle([("VALIGN", (0, 0), (-1, -1), "TOP"), ("LEFTPADDING", (0, 0), (0, 0), 0), ("RIGHTPADDING", (0, 0), (0, 0), 0),
        ("LEFTPADDING", (1, 0), (1, 0), g), ("RIGHTPADDING", (1, 0), (1, 0), 0), ("TOPPADDING", (0, 0), (-1, -1), 0), ("BOTTOMPADDING", (0, 0), (-1, -1), 2)]))
    return t
def pair(a, b, cap):
    t = Table([[img(a, W * 0.487), img(b, W * 0.487)]], colWidths=[W * 0.513, W * 0.487]); t.setStyle(TableStyle([("LEFTPADDING", (0, 0), (-1, -1), 0), ("RIGHTPADDING", (0, 0), (-1, -1), 0), ("TOPPADDING", (0, 0), (-1, -1), 0), ("BOTTOMPADDING", (0, 0), (-1, -1), 0)]))
    return KeepTogether([Spacer(1, 1.5 * mm), t, P(cap, "cap")])

exec(open(os.path.join(ROOT, "tools", "manual_text.py"), encoding="utf-8").read())      # textes : MARKS, COVER_SUB, story()

# ------------------------------------------------------------------ pages
class Doc(BaseDocTemplate):
    def afterFlowable(self, f):
        if hasattr(f, "toc"):
            key = "s" + f.toc.split(".")[0]; self.canv.bookmarkPage(key); self.canv.addOutlineEntry(f.toc, key, 0)
            self.notify("TOCEntry", (0, f.toc, self.page, key))

def deco(c, doc):
    c.saveState()
    c.setFillColor(DARK); c.rect(0, A4[1] - 6 * mm, A4[0], 6 * mm, stroke=0, fill=1)
    c.setFillColor(ACC); c.rect(0, A4[1] - 6.8 * mm, A4[0], 0.8 * mm, stroke=0, fill=1)
    c.setFont("Pop", 7.5); c.setFillColor(GREY)
    c.drawString(20 * mm, 10 * mm, "Octopus (NINE HANDS | DSP) · v" + VERSION); c.drawRightString(A4[0] - 20 * mm, 10 * mm, str(doc.page))
    c.restoreState()

# Couverture « minimale » : gabarit fixe commun à toutes les notices (mesures depuis le haut de la page A4, logo depuis le bas)
PEDAL_H, PEDAL_MAXW, PEDAL_TOP = 82 * mm, 115 * mm, 84 * mm
COV, cw, ch, cpad, (iw, ih) = cover()
def cover_bg(c, doc):
    c.saveState(); c.setFillColor(colors.black); c.rect(0, 0, A4[0], A4[1], stroke=0, fill=1)
    c.setFillColor(ACC); c.rect(0, 0, A4[0], 3 * mm, stroke=0, fill=1)
    def line(text, top, font, size, cs, col):
        w = pdfmetrics.stringWidth(text, font, size) + cs * (len(text) - 1)
        t = c.beginText((A4[0] - w) / 2, A4[1] - top - size * 0.8); t.setFont(font, size); t.setCharSpace(cs); t.setFillColor(col); t.textOut(text); c.drawText(t)
    line("FRANÇAIS", 18 * mm, "PopM", 8.5, 0, ACC_L)
    k = min(PEDAL_H / ch, PEDAL_MAXW / cw); y0 = A4[1] - (PEDAL_TOP + (PEDAL_H - ch * k) / 2) + cpad * k
    c.drawImage(COV, (A4[0] - iw * k) / 2, y0 - ih * k, iw * k, ih * k)
    line("OCTOPUS", 194 * mm - 0.6, "Title", 30, 15, colors.white)
    line(COVER_SUB, 208 * mm, "Pop", 10, 1.5, colors.HexColor("#BDC4B8"))
    logo = os.path.join(ROOT, "design", "logo", "NineHandsLogoWhite.png"); lw, lh = Image.open(logo).size
    c.drawImage(logo, (A4[0] - 38 * mm) / 2, 22 * mm, 38 * mm, 38 * mm * lh / lw, mask="auto")
    c.restoreState()

doc = Doc(OUT, pagesize=A4, leftMargin=20 * mm, rightMargin=20 * mm, topMargin=17 * mm, bottomMargin=18 * mm, title="Octopus - Notice v" + VERSION, author="NINE HANDS | DSP", lang="fr")
fr = lambda i: [Frame(doc.leftMargin, doc.bottomMargin, doc.width, doc.height, leftPadding=0, rightPadding=0, id=i)]
doc.addPageTemplates([PageTemplate(id="cover", frames=fr("c"), onPage=cover_bg), PageTemplate(id="p", frames=fr("p"), onPage=deco)])
toc = TableOfContents(); toc.levelStyles = [S["toc"]]; toc.dotsMinLevel = 0
doc.multiBuild([NextPageTemplate("p"), Spacer(1, 1), PageBreak(), P("Sommaire", "h1"), toc, PageBreak()] + story())
print(OUT)
