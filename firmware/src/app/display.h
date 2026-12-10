#ifndef APP_DISPLAY_H
#define APP_DISPLAY_H

/* =========================================================================
 * PANTALLA OLED SH1106 128x64 (tarea DISP, 200 ms)
 *
 *   y=0    >MOD: CC             [ON ] / [OFF] / [OTP]...
 *   y=12   >SET: 1.50A          [0.1A] en edición, [REM] en remoto
 *   y=28   V: 12.34V            I: 1.50A
 *   y=44   P: 18.5W             T: 35C
 *
 * Al arrancar muestra 2,5 s el nombre, la versión del firmware y [WDG] si el
 * arranque viene de un reset del watchdog.
 * ========================================================================= */
#define DISPLAY_PERIOD_MS   200
#define DISPLAY_SPLASH_MS   2500

/* Logo de la pantalla de arranque: LOGO_UTN o LOGO_TRINIDAD */
#define LOGO_UTN            1
#define LOGO_TRINIDAD       2
#define SPLASH_LOGO         LOGO_TRINIDAD

void display_init(void);
void display_task(void *arg);

#endif /* APP_DISPLAY_H */
