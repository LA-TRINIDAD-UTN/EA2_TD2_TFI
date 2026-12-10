#include "usb_cdc.h"
#include "tusb.h"
#include "stm32f1xx.h"
#include "task.h"
#include "app/tasks.h"
#include "app/wdg.h"

static QueueHandle_t s_rx_queue = NULL;
static volatile TickType_t s_last_rx = 0;

TickType_t usb_cdc_last_rx_tick(void) { return s_last_rx; }

/* Prioridad NVIC del USB. Tiene que ser numéricamente >= que
 * configMAX_SYSCALL_INTERRUPT_PRIORITY (5) porque la ISR usa colas de
 * FreeRTOS. Con la prioridad 0 que trae por defecto, corrompería el kernel
 * sin avisar (configASSERT no está definido). */
#define USB_NVIC_PRIORITY 6

/* =========================================================================
 * HARDWARE
 * ========================================================================= */

/* La Blue Pill tiene el pull-up de D+ fijo a 3V3: después de grabar o de un
 * reset el host no ve una desconexión y no vuelve a enumerar. Bajar D+ unos
 * ms simula desenchufar el cable. El periférico USB todavía no está
 * habilitado, así que PA12 es un GPIO común. */
static void usb_force_reenumeration(void) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN;

    taskENTER_CRITICAL();                   // CRH lo comparten otros pines de GPIOA
    GPIOA->CRH = (GPIOA->CRH & ~(GPIO_CRH_MODE12 | GPIO_CRH_CNF12)) | GPIO_CRH_MODE12_1;  // salida PP 2 MHz
    GPIOA->BRR = GPIO_BRR_BR12;
    taskEXIT_CRITICAL();

    vTaskDelay(pdMS_TO_TICKS(20));

    taskENTER_CRITICAL();
    GPIOA->CRH = (GPIOA->CRH & ~(GPIO_CRH_MODE12 | GPIO_CRH_CNF12)) | GPIO_CRH_CNF12_0;   // entrada flotante (reset)
    taskEXIT_CRITICAL();
}

static void usb_hw_init(void) {
    usb_force_reenumeration();

    // USBCLK = PLL / 1,5 = 48 MHz (bit USBPRE en 0). En el GD32 el campo es de
    // dos bits (22-23) pero "00" también es /1,5, y es el valor de reset.
    RCC->CFGR &= ~RCC_CFGR_USBPRE;
    RCC->APB1ENR |= RCC_APB1ENR_USBEN;

    NVIC_SetPriority(USB_HP_CAN1_TX_IRQn,  USB_NVIC_PRIORITY);
    NVIC_SetPriority(USB_LP_CAN1_RX0_IRQn, USB_NVIC_PRIORITY);
    // TinyUSB habilita las IRQ en dcd_init(); la de wakeup no la usa
}

void USB_HP_CAN1_TX_IRQHandler(void)  { tusb_int_handler(0, true); }
void USB_LP_CAN1_RX0_IRQHandler(void) { tusb_int_handler(0, true); }

/* =========================================================================
 * RECEPCIÓN: FIFO del CDC -> cola de SCPI
 *
 * Solo se pasa lo que entra en la cola. Si no entra todo, el resto queda en
 * la FIFO del CDC (y cuando se llena, TinyUSB deja de aceptar paquetes, así
 * que la PC espera: no se pierde nada). Se vuelve a intentar en cada vuelta
 * de la tarea, porque tud_cdc_rx_cb solo se llama cuando llegan datos nuevos.
 * Nunca se bloquea acá: si la tarea USB esperara a la SCPI y la SCPI a la USB
 * (FIFO de TX llena), quedarían trabadas las dos.
 * ========================================================================= */
static void usb_rx_pump(void) {
    if (s_rx_queue == NULL) {
        return;
    }

    uint8_t buf[CFG_TUD_CDC_EP_BUFSIZE];
    while (tud_cdc_available() > 0) {
        UBaseType_t libres = uxQueueSpacesAvailable(s_rx_queue);
        if (libres == 0) {
            return;
        }
        if (libres > sizeof(buf)) {
            libres = sizeof(buf);
        }
        uint32_t n = tud_cdc_read(buf, libres);
        if (n == 0) {
            return;
        }
        s_last_rx = xTaskGetTickCount();
        for (uint32_t i = 0; i < n; i++) {
            xQueueSend(s_rx_queue, &buf[i], 0);   // hay lugar: se chequeó arriba
        }
    }
}

/* La PC abrió el puerto: lo que quedó en la FIFO de salida es viejo */
void tud_cdc_line_state_cb(uint8_t itf, bool dtr, bool rts) {
    (void)itf;
    (void)rts;
    if (dtr) {
        tud_cdc_write_clear();
    }
}

void tud_cdc_rx_cb(uint8_t itf) {
    (void)itf;
    usb_rx_pump();
}

/* =========================================================================
 * TRANSMISIÓN (desde la tarea SCPI)
 *
 * TinyUSB con FreeRTOS protege la FIFO y los endpoints con mutex, así que se
 * puede escribir desde otra tarea. tud_cdc_write() manda solo cuando junta un
 * paquete de 64 B; el resto sale con usb_cdc_flush(), que el parser SCPI
 * llama al terminar cada respuesta.
 *
 * Sin DTR (terminal cerrada) la FIFO de TX se sobreescribe en vez de llenarse,
 * así que escribir sin nadie escuchando no bloquea.
 * ========================================================================= */
void usb_cdc_write(const char *data, size_t len) {
    if (!tud_cdc_connected()) {
        return;
    }

    TickType_t t0 = xTaskGetTickCount();
    while (len > 0) {
        uint32_t n = tud_cdc_write(data, len);
        data += n;
        len  -= n;
        if (len == 0) {
            break;
        }
        // FIFO llena: mandar lo que hay y esperar a que la PC lea
        tud_cdc_write_flush();
        if ((xTaskGetTickCount() - t0) > pdMS_TO_TICKS(USB_TX_TIMEOUT_MS)) {
            return;     // la PC tiene el puerto abierto pero no lee: se descarta
        }
        vTaskDelay(1);
    }
}

void usb_cdc_flush(void) {
    if (tud_cdc_connected()) {
        tud_cdc_write_flush();
    }
}

/* =========================================================================
 * TAREA USB
 *
 * tud_task_ext() vuelve cuando pasan USB_TASK_TIMEOUT_MS sin eventos o
 * después de CFG_TUD_TASK_EVENTS_PER_RUN eventos, así que el latido al
 * watchdog sale como mucho cada ~20 ms, con o sin cable. Si la ISR del USB
 * entrara en tormenta y acaparara la CPU, el watchdog lo ve igual que
 * cualquier otro cuelgue.
 * ========================================================================= */
void usb_task(void *arg) {
    (void)arg;

    usb_hw_init();

    // TinyUSB pide inicializar con el scheduler corriendo y en la misma tarea
    // que después llama a tud_task (la ISR usa la cola de eventos).
    const tusb_rhport_init_t dev_init = {
        .role  = TUSB_ROLE_DEVICE,
        .speed = TUSB_SPEED_FULL,
    };
    tusb_init(0, &dev_init);

    while (1) {
        tud_task_ext(USB_TASK_TIMEOUT_MS, false);
        usb_rx_pump();
        wdg_kick(TASK_USB);
    }
}

void usb_cdc_init(QueueHandle_t rx_queue) {
    s_rx_queue = rx_queue;
}
