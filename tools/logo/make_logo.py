"""Erzeugt das Logo des Ports (eigener Entwurf, keine Grafik aus dem Spiel).

Motiv: eine Kaugummiblase, links aus Pixeln, rechts glatt (vom DOS-Spiel zur Neuauflage), daneben
der Schriftzug. Die Schrift (Noto Sans, SIL Open Font License) wird mit fontTools in Pfade
umgewandelt, die SVGs brauchen also keine installierte Schrift.

Aufruf: make_logo.py <NotoSans-CondensedBlack.ttf> <NotoSans-Black.ttf> <Ausgabeordner>
Ausgabe: logo.svg (Banner 1200×360), icon.svg (512×512), social.svg (1280×640, Vorschau für GitHub)
"""
import os
import sys

from fontTools.pens.svgPathPen import SVGPathPen
from fontTools.pens.transformPen import TransformPen
from fontTools.ttLib import TTFont

BG1, BG2 = "#2b1d4a", "#140d24"
PINK1, PINK2, PINK_DARK = "#ff8cc6", "#e23d8f", "#a3215f"
YELLOW, TEAL, INK = "#ffd23f", "#53e0d0", "#0d0918"


def text_path(font, text, x, y, size, spacing=0.0):
    """Pfad für text, Grundlinie bei y, links bei x; gibt (d, Breite) zurück."""
    gs = font.getGlyphSet()
    cmap = font.getBestCmap()
    scale = size / font["head"].unitsPerEm
    pen = SVGPathPen(gs)
    cx = 0.0
    for ch in text:
        name = cmap[ord(ch)]
        tp = TransformPen(pen, (scale, 0, 0, -scale, x + cx, y))
        gs[name].draw(tp)
        cx += gs[name].width * scale + spacing
    return pen.getCommands(), cx - spacing


def bubble(cx, cy, r, px, uid):
    """Blase: linke Hälfte aus Pixeln (Raster px), rechte glatt, mit Glanz."""
    cells = []
    n = int(r / px) + 1  # Raster an der Mittellinie ausgerichtet, damit keine Fuge bleibt
    for i in range(-n, 0):
        for j in range(-n, n):
            x, y = cx + i * px, cy + j * px
            mx, my = x + px / 2, y + px / 2
            if mx <= cx and (mx - cx) ** 2 + (my - cy) ** 2 <= r * r:
                shade = PINK1 if (mx - cx) + (my - cy) < -r * 0.55 else (PINK_DARK if (my - cy) > r * 0.55 else PINK2)
                cells.append('<rect x="%.1f" y="%.1f" width="%.1f" height="%.1f" fill="%s"/>' % (x, y, px + 0.6, px + 0.6, shade))
    return f'''
  <defs>
    <radialGradient id="g{uid}" cx="0.68" cy="0.32" r="0.8">
      <stop offset="0" stop-color="{PINK1}"/><stop offset="0.6" stop-color="{PINK2}"/><stop offset="1" stop-color="{PINK_DARK}"/>
    </radialGradient>
    <clipPath id="c{uid}"><rect x="{cx:.1f}" y="{cy - r - 2:.1f}" width="{r + 2:.1f}" height="{2 * r + 4:.1f}"/></clipPath>
  </defs>
  <circle cx="{cx + 6:.1f}" cy="{cy + 8:.1f}" r="{r:.1f}" fill="{INK}" opacity="0.45"/>
  <g>{"".join(cells)}</g>
  <circle cx="{cx:.1f}" cy="{cy:.1f}" r="{r:.1f}" fill="url(#g{uid})" clip-path="url(#c{uid})"/>
  <ellipse cx="{cx + r * 0.38:.1f}" cy="{cy - r * 0.42:.1f}" rx="{r * 0.22:.1f}" ry="{r * 0.12:.1f}" fill="#fff" opacity="0.75" transform="rotate(-35 {cx + r * 0.38:.1f} {cy - r * 0.42:.1f})"/>
  <circle cx="{cx + r * 0.62:.1f}" cy="{cy - r * 0.1:.1f}" r="{r * 0.05:.1f}" fill="#fff" opacity="0.6"/>
  <rect x="{cx - r - px * 1.6:.1f}" y="{cy - r * 0.75:.1f}" width="{px * 0.8:.1f}" height="{px * 0.8:.1f}" fill="{YELLOW}"/>
  <rect x="{cx - r - px * 0.4:.1f}" y="{cy + r * 0.85:.1f}" width="{px * 0.6:.1f}" height="{px * 0.6:.1f}" fill="{TEAL}"/>'''


def wordmark(black, cblack, x, y, size):
    d1, w1 = text_path(cblack, "BAZOOKA SUE", x, y, size, spacing=size * 0.02)
    d2, w2 = text_path(black, "REMASTERED", x + 4, y + size * 0.62, size * 0.36, spacing=size * 0.115)
    s = size / 120
    return f'''
  <path d="{d1}" fill="{PINK2}" transform="translate({7 * s:.1f} {7 * s:.1f})"/>
  <path d="{d1}" fill="none" stroke="{INK}" stroke-width="{12 * s:.1f}" stroke-linejoin="round"/>
  <path d="{d1}" fill="{YELLOW}"/>
  <path d="{d2}" fill="{TEAL}"/>''', max(w1, w2)


def svg(w, h, body, title):
    return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" role="img">\n'
            f'  <title>{title}</title>{body}\n</svg>\n')


def background(w, h, rx, uid):
    return f'''
  <defs><linearGradient id="bg{uid}" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{BG1}"/><stop offset="1" stop-color="{BG2}"/></linearGradient></defs>
  <rect width="{w}" height="{h}" rx="{rx}" fill="url(#bg{uid})"/>'''


def main():
    cblack, black, out = TTFont(sys.argv[1]), TTFont(sys.argv[2]), sys.argv[3]
    os.makedirs(out, exist_ok=True)
    title = "Bazooka Sue Remastered"

    # Banner
    wm, ww = wordmark(black, cblack, 330, 200, 130)
    W = int(330 + ww + 70)
    body = background(W, 360, 40, "b") + bubble(175, 178, 112, 16, "b") + wm
    open(os.path.join(out, "logo.svg"), "w").write(svg(W, 360, body, title))

    # Symbol
    body = background(512, 512, 112, "i") + bubble(256, 262, 178, 25, "i")
    open(os.path.join(out, "icon.svg"), "w").write(svg(512, 512, body, title))

    # Vorschau für soziale Netze (GitHub: Settings → Social preview)
    wm, ww = wordmark(black, cblack, 0, 0, 118)
    sub, sw = text_path(black, "Native port for Linux and Windows", 0, 0, 34)
    bx = (1280 - (250 + ww)) / 2
    body = (background(1280, 640, 0, "s") + bubble(bx + 105, 300, 100, 15, "s")
            + f'\n  <g transform="translate({bx + 250:.1f} 322)">{wm}\n  </g>'
            + f'\n  <path d="{sub}" fill="#c9bde6" transform="translate({(1280 - sw) / 2:.1f} 530)"/>')
    open(os.path.join(out, "social.svg"), "w").write(svg(1280, 640, body, title))


if __name__ == "__main__":
    main()
