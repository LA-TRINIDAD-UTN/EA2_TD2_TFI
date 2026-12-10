from PIL import Image, ImageDraw
S = 200                                  # px por unidad TikZ (cm)
W, H = 6 * S, 5.6 * S                    # clip (-3,-2.8)-(3,2.8)
img = Image.new('L', (int(W), int(H)), 255)
d = ImageDraw.Draw(img)
X = lambda x: (x + 3) * S
Y = lambda y: (2.8 - y) * S
# barras (line width 0.8 cm, extremos rectos)
d.rectangle([X(-2.3), Y(0.4), X(2.3), Y(-0.4)], fill=0)
d.rectangle([X(-0.4), Y(2.85), X(0.4), Y(-2.85)], fill=0)
# anillos de radio 2 y trazo 0,87 cm, centrados en (0, +-2,8)
for cy in (2.8, -2.8):
    ro, ri = 2 + 0.435, 2 - 0.435
    d.ellipse([X(-ro), Y(cy + ro), X(ro), Y(cy - ro)], fill=0)
    d.ellipse([X(-ri), Y(cy + ri), X(ri), Y(cy - ri)], fill=255)
# las barras pasan por encima de los huecos de los anillos
d.rectangle([X(-0.4), Y(2.85), X(0.4), Y(-2.85)], fill=0)
img.save('utn.png')
