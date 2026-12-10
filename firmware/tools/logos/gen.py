import re, sys
from PIL import Image
FONTS_C = sys.argv[1]
OUT_C = sys.argv[2]
LOGO_H = 56

def load_font(name, w, h):
    src = open(FONTS_C).read()
    m = re.search(r'static const uint16_t %s \[\] = \{(.*?)\};' % name, src, re.S)
    vals = [int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]+', re.sub(r'//.*', '', m.group(1)))]
    return w, h, vals

def draw_text(fb, x, y, s, font):
    w, h, d = font
    for ch in s:
        base = (ord(ch) - 32) * h
        for r in range(h):
            row = d[base + r]
            for c in range(w):
                if (row << c) & 0x8000 and 0 <= x + c < 128 and 0 <= y + r < 64:
                    fb[y + r][x + c] = 1
        x += w

def logo_bits(png):
    im = Image.open(png).convert('L')
    w = round(im.width * LOGO_H / im.height)
    im = im.resize((w, LOGO_H), Image.LANCZOS)
    return [[1 if im.getpixel((x, y)) < 170 else 0 for x in range(w)] for y in range(LOGO_H)], w

f6 = load_font('Font6x8', 6, 8)
f11 = load_font('Font11x18', 11, 18)

out = ['/* Generado por tools/logos/gen.py (no editar a mano) a partir de',
       ' * Informe/Imagenes/Logo-UTNa.tex e interfaz/gui/assets/logo_trinidad.svg.',
       ' * 1 bit por píxel, filas de izquierda a derecha, MSB primero (formato de',
       ' * ssd1306_DrawBitmap). */',
       '#include "logos.h"', '']
for nombre, png in (('utn', 'utn_t.png'), ('trinidad', 'trinidad_t.png')):
    bits, w = logo_bits(png)
    bw = (w + 7) // 8
    data = []
    for row in bits:
        for b in range(bw):
            v = 0
            for k in range(8):
                x = b * 8 + k
                v = (v << 1) | (row[x] if x < w else 0)
            data.append(v)
    out.append('static const uint8_t logo_%s_data[] = {' % nombre)
    for i in range(0, len(data), 12):
        out.append('    ' + ', '.join('0x%02X' % v for v in data[i:i+12]) + ',')
    out.append('};')
    out.append('const logo_t logo_%s = { .w = %d, .h = %d, .data = logo_%s_data };' % (nombre, w, LOGO_H, nombre))
    out.append('')
    # vista previa del splash, igual que display.c
    fb = [[0] * 128 for _ in range(64)]
    x0 = (60 - w) // 2
    for y in range(LOGO_H):
        for x in range(w):
            if bits[y][x]: fb[4 + y][x0 + x] = 1
    draw_text(fb, 62, 2, 'CEP', f11)
    draw_text(fb, 62, 24, 'La', f6)
    draw_text(fb, 62, 33, 'Trinidad', f6)
    draw_text(fb, 62, 46, 'v0.4', f6)
    draw_text(fb, 62, 55, '871aa39', f6)
    im = Image.new('RGB', (128, 64), (0, 0, 0))
    for y in range(64):
        for x in range(128):
            if fb[y][x]: im.putpixel((x, y), (120, 200, 255))
    im.resize((512, 256), Image.NEAREST).save('preview_%s.png' % nombre)
    print(nombre, w, 'x', LOGO_H, len(data), 'B')
open(OUT_C, 'w').write('\n'.join(out))
