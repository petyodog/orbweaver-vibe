"""Bake Jost and IBM Plex Mono into 4-bit anti-aliased glyph tables for the ORBWEAVER VIBE firmware (Studio geometric).
Output: ft_data.h (fonts) and wordmark.h (the ORBWEAVER wordmark as one bitmap)."""
import io, sys
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont

FS = '/home/claude/fonts/node_modules/@fontsource/'
SRC = {
    'jost400': FS + 'jost/files/jost-latin-400-normal.woff',
    'jost500': FS + 'jost/files/jost-latin-500-normal.woff',
    'mono500': FS + 'ibm-plex-mono/files/ibm-plex-mono-latin-500-normal.woff',
    'mono600': FS + 'ibm-plex-mono/files/ibm-plex-mono-latin-600-normal.woff',
}
def ttf(key):
    f = TTFont(SRC[key]); f.flavor = None; b = io.BytesIO(); f.save(b); b.seek(0); return b

# name, source, px, tracking px (added after every glyph)
FONTS = [
    ('FT_SMALL', 'mono500', 11, 0.4),
    ('FT_LABEL', 'mono600', 12, 0.9),
    ('FT_KEY',   'mono600', 12, 0.4),
    ('FT_MED',   'mono500', 16, 0.0),
    ('FT_BIG',   'mono500', 22, -0.4),
    ('FT_TAB',   'jost500', 14, 1.7),
    ('FT_NAME',  'jost500', 21, 2.6),
    ('FT_NAMES', 'jost500', 17, 1.9),
    ('FT_SUB',   'mono500', 11, 3.5),
    ('FT_SCODE', 'jost500', 40, 4.0),
    ('FT_SNAME', 'jost500', 28, 3.4),
    ('FT_SPAGE', 'jost500', 22, 3.0),
    ('FT_SVAL',  'mono500', 28, -0.4),
]
CHARS = [chr(c) for c in range(32, 127)] + ['\u00b7', '\u2013']   # 95 = '·', 96 = '–'

out = ['/* Jost (SIL OFL 1.1) and IBM Plex Mono (SIL OFL 1.1), baked to 4-bit coverage by tools/bake_fonts.py. */',
       '#ifndef FT_DATA_H', '#define FT_DATA_H', '#include <stdint.h>',
       'typedef struct { uint16_t off; uint8_t w, h; int8_t x, y; uint8_t adv; } ft_glyph;',
       'typedef struct { const ft_glyph *g; const uint8_t *d; uint8_t h, asc; int8_t track16; } ft_font;']
names = []
for name, src, px, track in FONTS:
    font = ImageFont.truetype(ttf(src), px)
    asc, desc = font.getmetrics()
    glyphs, data = [], bytearray()
    for ch in CHARS:
        bbox = font.getbbox(ch)          # relative to the origin at the top of the ascent
        adv = font.getlength(ch)
        if bbox[2] <= bbox[0] or bbox[3] <= bbox[1]:
            glyphs.append((len(data), 0, 0, 0, 0, int(round(adv)))); continue
        w, h = bbox[2] - bbox[0], bbox[3] - bbox[1]
        im = Image.new('L', (w, h), 0); ImageDraw.Draw(im).text((-bbox[0], -bbox[1]), ch, font=font, fill=255)
        px4 = [(v * 15 + 127) // 255 for v in im.getdata()]
        if len(px4) % 2: px4.append(0)
        off = len(data)
        for i in range(0, len(px4), 2): data.append(px4[i] << 4 | px4[i + 1])
        glyphs.append((off, w, h, bbox[0], bbox[1], int(round(adv))))
    if len(data) > 65535: sys.exit('font too big ' + name)
    lname = name.lower()
    out.append('static const ft_glyph %s_g[%d] = {%s};' % (lname, len(glyphs), ','.join('{%d,%d,%d,%d,%d,%d}' % g for g in glyphs)))
    out.append('static const uint8_t %s_d[%d] = {%s};' % (lname, len(data), ','.join(str(b) for b in data)))
    names.append('{%s_g, %s_d, %d, %d, %d}' % (lname, lname, asc + desc, asc, int(round(track * 16))))
    print(name, 'h', asc + desc, 'asc', asc, 'bytes', len(data))
out.append('enum { %s, FT_COUNT };' % ', '.join(n for n, *_ in FONTS))
out.append('static const ft_font FT[FT_COUNT] = {%s};' % ', '.join(names))
out.append('#endif')
open('/home/claude/fonts/ft_data.h', 'w').write('\n'.join(out) + '\n')

# the wordmark: Jost 400, 44 px, letter-spacing 0.24 em, trailing space trimmed
font = ImageFont.truetype(ttf('jost400'), 44)
word, track = 'ORBWEAVER', 44 * 0.24
x, boxes = 0.0, []
for ch in word:
    boxes.append((x, ch)); x += font.getlength(ch) + track
W = int(round(x - track)) + 4; H = 40
im = Image.new('L', (W, H), 0); d = ImageDraw.Draw(im)
asc, _ = font.getmetrics()
capt = font.getbbox('O')[1]
for bx, ch in boxes: d.text((bx + 2, -capt + 2), ch, font=font, fill=255)
bb = im.getbbox(); im = im.crop((0, bb[1], W, bb[3]))
W, H = im.size
px4 = [(v * 15 + 127) // 255 for v in im.getdata()]
if len(px4) % 2: px4.append(0)
data = [px4[i] << 4 | px4[i + 1] for i in range(0, len(px4), 2)]
open('/home/claude/fonts/wordmark.h', 'w').write(
    '/* The ORBWEAVER wordmark, set in Jost Regular (SIL Open Font License 1.1, LICENSES/OFL-1.1.txt), letter-spaced 0.24 em: 4-bit coverage. */\n'
    '#define WM_W %d\n#define WM_H %d\nstatic const uint8_t WM_D[] = {%s};\n' % (W, H, ','.join(map(str, data))))
print('wordmark', W, H)
