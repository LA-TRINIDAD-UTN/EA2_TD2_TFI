# Logos del arranque

`src/app/logos.c` se genera con estos scripts. El logo que se muestra se elige
con `SPLASH_LOGO` en `src/app/display.h`.

```sh
cd tools/logos
python3 render.py                       # UTN: misma geometría que Logo-UTNa.tex -> utn.png
magick utn.png -trim +repage utn_t.png
magick -density 600 -background none ../../../software/interfaz/gui/assets/logo_trinidad.svg \
       -trim +repage -alpha extract -negate trinidad_t.png
python3 gen.py ../../third_party/ssd1306/ssd1306_fonts.c ../../src/app/logos.c
```

`gen.py` también deja `preview_utn.png` y `preview_trinidad.png`: la pantalla de
arranque completa a 4x, con las fuentes del firmware. Los PNG no se versionan.
