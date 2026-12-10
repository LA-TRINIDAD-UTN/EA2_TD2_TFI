#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

/* =========================================================================
 * CONFIGURACIÓN DE TINYUSB (third_party/tinyusb, versión 0.21.0)
 *
 * Dispositivo USB full speed con una sola interfaz CDC-ACM (puerto serie
 * virtual): /dev/ttyACMx en Linux, COMx en Windows 10+ sin driver. La PC le
 * habla SCPI igual que por el conversor USB-TTL; el baudrate que elija la PC
 * no importa, el USB va a 12 Mbit/s igual.
 * ========================================================================= */

#define CFG_TUSB_MCU                OPT_MCU_STM32F1
#define CFG_TUSB_OS                 OPT_OS_FREERTOS
#define CFG_TUSB_DEBUG              0

/* Puerto 0 como dispositivo, full speed (el F103 no tiene otra) */
#define CFG_TUSB_RHPORT0_MODE       (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)
#define CFG_TUD_ENABLED             1
#define CFG_TUD_MAX_SPEED           OPT_MODE_FULL_SPEED

#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN          __attribute__((aligned(4)))

#define CFG_TUD_ENDPOINT0_SIZE      64

/* tud_task_ext() vuelve después de procesar esta cantidad de eventos aunque
 * queden más en cola. Sin tope, con tráfico continuo no volvería nunca y la
 * tarea USB no podría latir para el watchdog. */
#define CFG_TUD_TASK_EVENTS_PER_RUN 16

/* Clases: solo CDC */
#define CFG_TUD_CDC                 1
#define CFG_TUD_MSC                 0
#define CFG_TUD_HID                 0
#define CFG_TUD_MIDI                0
#define CFG_TUD_VENDOR              0

/* FIFOs del CDC. RX: un comando SCPI entra holgado (el parser tiene 128 B).
 * TX: la respuesta más larga (*IDN?, DIAG:CRAS?) entra sin esperar. */
#define CFG_TUD_CDC_RX_BUFSIZE      128
#define CFG_TUD_CDC_TX_BUFSIZE      256
#define CFG_TUD_CDC_EP_BUFSIZE      64

#endif /* TUSB_CONFIG_H */
