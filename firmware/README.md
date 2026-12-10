# Firmware de la carga electrónica

STM32F103C8 (GD32F103C8 en la Blue Pill), CMSIS + FreeRTOS, sin HAL.

```sh
make            # compila en build/ e imprime flash y RAM
make flash      # graba con OpenOCD + ST-Link
make clean
```

## Estructura

```
src/
├── main.c            inicialización y arranque del scheduler
├── board.h/.c        mapa de pines y relé de salida
├── sysmem.c          heap de newlib acotado, locks de malloc, assert
├── FreeRTOSConfig.h
├── drivers/          un archivo por periférico, sin lógica de la carga
│   ├── adc           ADC1 por TIM3 + DMA a 2 kHz, watchdog analógico
│   ├── i2c           I2C2 (OLED y DAC), con mutex
│   ├── mcp4725       DAC de la consigna
│   ├── uart          USART1 por interrupción
│   ├── encoder       TIM4 en modo encoder
│   ├── buttons       EXTI de PUSH, OPTION y ON/OFF
│   ├── fan           PWM (TIM1) y tacómetro (TIM2)
│   ├── flash         borrado y programación de la flash interna
│   └── usb_cdc       SCPI por el micro-USB (TinyUSB CDC-ACM) y descriptores
└── app/              tareas y lógica
    ├── tasks         tabla de tareas: prioridad, stack, creación estática
    ├── load          dueño del estado de la carga: DAC, relé, protecciones
    ├── meas          bloques de 100 ms del DMA -> V, I, T
    ├── calib         calibración en la última página de flash (CAL:*)
    ├── ui            panel: encoder y botones
    ├── display       pantalla OLED
    ├── logos         logos del arranque (generados con tools/logos)
    ├── fan_ctrl      curva del ventilador y detección de traba
    ├── scpi_server   tarea SCPI (cola de RX, callbacks de la librería)
    ├── scpi_cmds     tabla de comandos
    ├── wdg           IWDG supervisado y registro de caídas
    └── fmt           números a texto sin printf
third_party/          FreeRTOS, scpi-parser, ssd1306 (sin modificar salvo
                      el include de delay.h e i2c_write en ssd1306.c),
                      TinyUSB 0.21.0 recortado
tools/logos/          generador de los logos del arranque
```

Reglas que sostienen el diseño:

- **Sólo la tarea LOAD escribe el DAC y el relé.** La UI y SCPI piden cosas con
  `load_set_output()`, `load_set_setpoint()`, etc. El corte en frío está en un
  solo lugar (`load.c`). Los únicos que abren el relé por su cuenta son los
  caminos de emergencia (HardFault, desborde de stack).
- **Sin printf.** Los números se formatean con `app/fmt.c`. No volver a agregar
  `-u _printf_float`: son varios KB y `_dtoa_r` usa malloc en cada llamada.
- **Todo estático.** Tareas, colas y mutex usan memoria estática, así que
  `arm-none-eabi-size` dice la RAM real. Prioridades y stacks en `app/tasks.h`.

## Diagnóstico por SCPI

| Comando | Devuelve |
|---|---|
| `DIAGnostic:MEMory?` | stack libre mínimo de cada tarea y pico del heap: `LOAD:<libre>/<total>,...,HEAP:<usado>/<total>` |
| `DIAGnostic:CRASh?` | causa del último reset del watchdog (`NONE`, `STALL`, `HARDFAULT`, `STACK_OVF`) |
| `DIAGnostic:RAW?` | cuentas crudas promediadas del ADC: I, V, T |
| `DIAGnostic:ENCoder?` | cuenta cruda de TIM4 |
| `DIAGnostic:ADC?` | `TIM3_CNT,DMA_CNDTR,ADC_SR,ADC_CR2,IRQs del DMA`: si CNDTR no baja o SR queda en 0, el ADC no dispara |

`DIAGnostic:MEMory?` suma `ADC_OVR:<n>`, las ventanas de 100 ms que MEAS no llegó
a leer (tiene que ser 0).

## Calibración

Los coeficientes viven en la última página de la flash (0x0800FC00, reservada en
el linker script), con CRC. `make flash` no la toca; un borrado completo del chip
(`stm32f1x mass_erase`, o "Erase chip" en otro programador) sí, y la placa vuelve
a los valores por defecto de `app/calib.h`.

| Comando | |
|---|---|
| `CAL:VOLT <gain>,<offset>` / `CAL:VOLT?` | tensión |
| `CAL:CURR <gain>,<offset>` / `CAL:CURR?` | medición de corriente |
| `CAL:DAC <gain>,<offset>` / `CAL:DAC?` | consigna de corriente |
| `CAL:TEMP <offset>` / `CAL:TEMP?` | LM35 |
| `CAL:SAVE` | graba en flash (sólo con la salida apagada) |
| `CAL:DEF` | vuelve a los valores por defecto (sin grabar) |
| `CAL:STAT?` | `FLASH` o `DEFAULT`, y 1 si hay cambios sin grabar |

Un valor fuera de rango (ganancia 0,9-1,1, offsets chicos) da `-224` y no cambia nada.

## Particularidades del clon (GD32)

- El ADC no arranca con el disparo por TIM3_TRGO: se dispara por SWSTART desde la
  ISR del TIM3. EOC queda trabado en 1, pero el DMA no depende de él.
- Flash: 64 KB declarados, la última página es la de calibración.
