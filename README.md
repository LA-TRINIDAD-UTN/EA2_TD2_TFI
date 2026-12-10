# Carga Electrónica Programable

> Carga electrónica programable para ensayar fuentes y baterías en modos CC, CR y CP, hasta 5 A, 30 V y 60 W. Se controla desde el panel o desde la PC por SCPI, por USB o por UART.

![Foto del dispositivo](fotos/final.jpg)

**Trabajo Final Integrador · Electrónica Aplicada II + Técnicas Digitales II** Ingeniería Electrónica ·
UTN Facultad Regional Córdoba · 2026

## Integrantes

| Nombre                  | GitHub     |
|-------------------------|------------|
| Alejo López Demichelis  | [@alejolopez-ar](https://github.com/alejolopez-ar) |
| Agustín Suppo Laguia    | [@Agustin-Suppo](https://github.com/Agustin-Suppo) |
| Laureano Reinoso        | [@laurey45](https://github.com/laurey45) |

## Descripción

Un lazo analógico fija la corriente que se absorbe del dispositivo bajo ensayo con un MOSFET en zona lineal. Un STM32 con FreeRTOS genera la consigna, mide tensión, corriente y temperatura, maneja las protecciones y atiende el panel y los comandos SCPI. Una aplicación de PC grafica las lecturas, hace el ensayo de descarga de baterías y carga la calibración, que queda guardada en la flash del microcontrolador.

![Diagrama en bloques](fotos/diag_bloques.png)

## Especificaciones

| Parámetro              | Valor         |
| ---------------------- | ------------- |
| Corriente máxima       | 5 A           |
| Tensión máxima         | 30 V          |
| Tensión mínima         | ≈ 6 V         |
| Potencia máxima        | 60 W          |
| Modos                  | CC, CR, CP    |
| Resolución de consigna | 10 mA         |
| Resolución de lectura  | 10 mV / 10 mA |

## Diseño

- Topología: MOSFET en zona lineal dentro de un lazo de corriente con shunt.
- Cálculos: secciones "Lazo analógico (EA2)" y "Firmware y aplicación de PC (TD2)" del [informe](informe/Informe_TFI_EA2_TD2.pdf).

## Simulación

LTspice: estabilidad del lazo y respuesta al escalón. Los archivos están en [`simulaciones/`](simulaciones/).

## Implementación y mediciones

- Esquemático y PCB en [`hardware/`](hardware/).
- Fotos de las mediciones, capturas del osciloscopio y comparación entre lo diseñado, lo simulado y lo medido en la sección "Ensayos experimentales, calibración y resultados" del [informe](informe/Informe_TFI_EA2_TD2.pdf).

## Demo

[Video del dispositivo funcionando](https://youtu.be/hXrV8SvECPs)

## Informe técnico

[Informe final (PDF)](informe/Informe_TFI_EA2_TD2.pdf)

## Estructura del repositorio

```
simulaciones/   Archivos de simulación LTspice
hardware/       Esquemático y PCB (KiCad), gerbers y piezas mecánicas
firmware/       Firmware del STM32 (FreeRTOS); compilación y comandos en firmware/README.md
software/       Aplicación de PC
informe/        Informe técnico final en PDF
fotos/          Imágenes de este README
```

## Licencia

Copyright © 2026 Alejo López Demichelis, Agustín Suppo Laguia y Laureano Reinoso. Los trabajos derivados y las modificaciones deben publicarse con la misma licencia.

| Carpeta                 | Licencia                                         |
|-------------------------|--------------------------------------------------|
| `firmware/`, `software/`, `simulaciones/` | [GPL-3.0](LICENSE)             |
| `hardware/`             | [CERN-OHL-S-2.0](hardware/LICENSE)               |
| `informe/`, `fotos/`    | [CC BY-SA 4.0](informe/LICENSE)                  |

Código de terceros incluido en `firmware/`, con su licencia original: FreeRTOS (MIT), CMSIS de Arm y ST (Apache-2.0), [stm32-ssd1306](https://github.com/afiskon/stm32-ssd1306) (MIT), [scpi-parser](https://github.com/j123b567/scpi-parser) (BSD-2-Clause) y [TinyUSB](https://github.com/hathach/tinyusb) (MIT).
