#!/usr/bin/env python3
"""
Fonts for the game: every font in the game's assets/font becomes an atlas
texture with the width of each character, for every platform. Run by
`make textures` (from the game project's folder, like tex2c.py).

    assets/font/<name>.ttf  (or .otf)   drawn here at the size in <name>.json
    assets/font/<name>.json (optional)  {"size": 24, "spacing": 0, "lineHeight": 1.0, "antialias": true}
    assets/font/<name>.png              an atlas drawn by hand: 16 x 7 cells, the
                                        characters of CHARSET in order (tex2c.py
                                        converts it; the widths are measured here)

The fonts are in the game in name order: a HUD item's font number is its place
in that order. Output: build/assets/font/<name>.inc.c (TTF) and
build/assets/font/font_table.inc.c, read by src/code/font.c.

    font2c.py --debug FONT.ttf SIZE OUT.inc   the engine's debug font (src/boot)

A pixel font is only sharp at its own size: Press Start 2P at 8, 16, 24 ...
"""
import json
import os
import sys

from PIL import Image, ImageDraw, ImageFont

# The characters of every font, in this order (src/code/font.c: kFontCharset)
CHARSET = (" !\"#$%&'()*+,-./"
           "0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZÆØÅ[\\]^_`"
           "abcdefghijklmnopqrstuvwxyzæøå{|}~")
COLS, ROWS = 16, 7
assert len(CHARSET) == 101

FONT_DIR = os.path.join("assets", "font")
OUT_DIR = os.path.join("build", "assets", "font")


def write_if_changed(path, text):
    os.makedirs(os.path.dirname(path) or ".", exist_ok=True)
    old = None
    if os.path.exists(path):
        with open(path, "r", encoding="utf-8") as f:
            old = f.read()
    if old != text:  # unchanged: keep the timestamp, so nothing recompiles
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)


def round_up(v, m):
    return (v + m - 1) // m * m


def texture_c(img):
    """The nTex fields of an RGBA image, as tex2c.py writes them."""
    w, h = img.size
    data = img.tobytes()
    lines = [".width = %d," % w, ".height = %d," % h, ".data = (const unsigned char[]){"]
    for i in range(0, len(data), 16):
        lines.append("    " + ", ".join("0x%02X" % b for b in data[i:i + 16]) + ",")
    lines.append("}")
    return "\n".join(lines) + "\n"


def render_ttf(path, size, spacing=0, line_factor=1.0, antialias=True):
    """(atlas RGBA image, cellW, cellH, baseline, lineHeight, advances)"""
    font = ImageFont.truetype(path, size)
    ascent, descent = font.getmetrics()
    boxes = [font.getbbox(ch, anchor="ls") for ch in CHARSET]
    left = min(b[0] for b in boxes)
    top = min(b[1] for b in boxes)
    bottom = max(b[3] for b in boxes)
    xoff = max(0, -left)                 # a glyph that starts left of its origin (j)
    baseline = max(ascent, -top)         # room for Å above the ascent
    cell_h = baseline + max(descent, bottom)
    advances = [max(0, round(font.getlength(ch)) + spacing) for ch in CHARSET]
    cell_w = max(max(b[2] for b in boxes) + xoff, max(advances)) + 1

    # Wii/3DS textures: sides a multiple of 8 (the cells stay where they are)
    img = Image.new("L", (round_up(COLS * cell_w, 8), round_up(ROWS * cell_h, 8)), 0)
    draw = ImageDraw.Draw(img)
    if not antialias:
        draw.fontmode = "1"
    missing = [ch for ch in CHARSET if ch != " " and font.getmask(ch).getbbox() is None]
    if missing:
        print("font2c: %s has no %s: they are blank" % (os.path.basename(path), " ".join(missing)))
    for i, ch in enumerate(CHARSET):
        x = (i % COLS) * cell_w + xoff
        y = (i // COLS) * cell_h + baseline
        draw.text((x, y), ch, font=font, fill=255, anchor="ls")
    white = Image.new("L", img.size, 255)
    atlas = Image.merge("RGBA", (white, white, white, img))  # coverage in alpha: the text color tints it
    line_h = max(1, round((ascent + descent) * line_factor))
    return atlas, cell_w, cell_h, baseline, line_h, advances


def measure_png(path):
    """(width, height, cellW, cellH, baseline, lineHeight, advances) of a hand-drawn atlas."""
    img = Image.open(path).convert("RGBA")
    w, h = img.size
    cell_w, cell_h = w // COLS, h // ROWS
    alpha = img.getchannel("A").load()
    advances = []
    for i, ch in enumerate(CHARSET):
        cx, cy = (i % COLS) * cell_w, (i // COLS) * cell_h
        right = -1
        for x in range(cell_w):
            if any(alpha[cx + x, cy + y] > 0 for y in range(cell_h)):
                right = x
        if ch == " " or right < 0:
            advances.append(max(1, cell_w * 2 // 5))
        else:
            advances.append(min(255, right + 2))  # the ink and one pixel of space
    # old atlases leave room around each line: the lines overlap that much
    return w, h, cell_w, cell_h, cell_h * 3 // 4, max(1, round(cell_h * 0.7)), advances


def c_ident(name):
    return "".join(c if c.isalnum() else "_" for c in name)


def settings_of(name):
    path = os.path.join(FONT_DIR, name + ".json")
    if not os.path.exists(path):
        return {}
    with open(path, "r", encoding="utf-8") as f:
        return json.load(f)


def game_fonts():
    if not os.path.isdir(FONT_DIR):
        write_table([])
        return
    found = {}
    for f in sorted(os.listdir(FONT_DIR)):
        name, ext = os.path.splitext(f)
        ext = ext.lower()
        if ext in (".ttf", ".otf"):
            if name in found and found[name][1] == ".png":
                print("font2c: %s: %s and %s.png, the %s is used" % (name, f, name, ext))
            found[name] = (f, ext)
        elif ext == ".png" and name not in found:
            found[name] = (f, ext)

    fonts = []
    for name in sorted(found):
        f, ext = found[name]
        path = os.path.join(FONT_DIR, f)
        inc = "build/assets/font/%s.inc.c" % c_ident(name)
        if ext == ".png":
            w, h, cw, ch, base, line_h, adv = measure_png(path)
        else:
            s = settings_of(name)
            atlas, cw, ch, base, line_h, adv = render_ttf(path, int(s.get("size", 24)), int(s.get("spacing", 0)),
                                                         float(s.get("lineHeight", 1.0)), bool(s.get("antialias", True)))
            write_if_changed(inc, texture_c(atlas))
        if cw > 255 or ch > 255:
            sys.exit("font2c: %s: cells of %dx%d pixels are too big (255 at most): use a smaller size" % (name, cw, ch))
        fonts.append((name, inc, cw, ch, base, line_h, adv))
        print("Font: %s (%s), cell %dx%d" % (name, f, cw, ch))
    write_table(fonts)


def write_table(fonts):
    lines = ["/* Generated by font2c.py: the fonts in assets/font. Do not edit. */", ""]
    for name, inc, cw, ch, base, line_h, adv in fonts:
        ident = c_ident(name)
        lines += ["static nTex sFontTex_%s = {" % ident, '#include "%s"' % inc, "};"]
        lines.append("static const u8 sFontAdv_%s[FONT_GLYPH_COUNT] = { %s };" % (ident, ", ".join(map(str, adv))))
        lines.append("")
    lines.append("#define FONT_TABLE_COUNT %d" % len(fonts))
    lines.append("static nFont sFontTable[FONT_TABLE_COUNT + 1] = {")
    for name, inc, cw, ch, base, line_h, adv in fonts:
        ident = c_ident(name)
        lines.append('    { "%s", &sFontTex_%s, %d, %d, %d, %d, sFontAdv_%s },' % (name, ident, cw, ch, base, line_h, ident))
    lines.append("    { 0 },")
    lines.append("};")
    write_if_changed(os.path.join(OUT_DIR, "font_table.inc.c"), "\n".join(lines) + "\n")


def debug_font(ttf, size, out):
    atlas, cw, ch, base, line_h, adv = render_ttf(ttf, size, antialias=False)  # a pixel font
    text = ["/* Generated by font2c.py --debug from %s at %d px. Do not edit. */" % (os.path.basename(ttf), size),
            "static nTex sDebugFontTex = {", texture_c(atlas).rstrip(), "};",
            "static const u8 sDebugFontAdv[FONT_GLYPH_COUNT] = { %s };" % ", ".join(map(str, adv)),
            'static nFont sDebugFont = { "debug", &sDebugFontTex, %d, %d, %d, %d, sDebugFontAdv };' % (cw, ch, base, line_h),
            ""]
    write_if_changed(out, "\n".join(text))


if __name__ == "__main__":
    if len(sys.argv) == 5 and sys.argv[1] == "--debug":
        debug_font(sys.argv[2], int(sys.argv[3]), sys.argv[4])
    else:
        game_fonts()
