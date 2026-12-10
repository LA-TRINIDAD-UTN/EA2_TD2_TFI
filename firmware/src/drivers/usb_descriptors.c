#include <string.h>
#include "tusb.h"
#include "stm32f1xx.h"

/* =========================================================================
 * DESCRIPTORES USB: dispositivo, configuración (una interfaz CDC-ACM) y
 * strings.
 *
 * VID/PID: 0x1209/0x0001 es el PID de prueba de pid.codes, pensado para
 * prototipos que no se distribuyen. Si algún día la carga sale del
 * laboratorio, hay que pedir un PID propio (gratis para hardware abierto).
 *
 * El protocolo de la interfaz de comunicaciones es NONE, no AT: así
 * ModemManager no le manda comandos AT al abrir (en Fedora con la política
 * por defecto), que el parser SCPI recibiría como basura.
 * ========================================================================= */

#define USB_VID     0x1209
#define USB_PID     0x0001
#define USB_BCD_DEV 0x0100

/* --------------------------- Dispositivo -------------------------------- */
static const tusb_desc_device_t desc_device = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200,

    /* IAD: Windows carga usbser.sys sin .inf */
    .bDeviceClass       = TUSB_CLASS_MISC,
    .bDeviceSubClass    = MISC_SUBCLASS_COMMON,
    .bDeviceProtocol    = MISC_PROTOCOL_IAD,

    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = USB_VID,
    .idProduct          = USB_PID,
    .bcdDevice          = USB_BCD_DEV,

    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,

    .bNumConfigurations = 0x01,
};

uint8_t const *tud_descriptor_device_cb(void) {
    return (uint8_t const *)&desc_device;
}

/* -------------------------- Configuración -------------------------------- */
enum {
    ITF_NUM_CDC = 0,
    ITF_NUM_CDC_DATA,
    ITF_NUM_TOTAL
};

#define EPNUM_CDC_NOTIF 0x81
#define EPNUM_CDC_OUT   0x02
#define EPNUM_CDC_IN    0x82

#define CONFIG_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN)

static const uint8_t desc_configuration[] = {
    // config, cantidad de interfaces, string, largo total, atributos, consumo (mA)
    // Autoalimentado: la placa no toma energía del VBUS (el LDO de la Blue
    // Pill está sacado), así que se declara el mínimo.
    TUD_CONFIG_DESCRIPTOR(1, ITF_NUM_TOTAL, 0, CONFIG_TOTAL_LEN,
                          TUSB_DESC_CONFIG_ATT_SELF_POWERED, 100),

    // interfaz, string, EP de notificación y tamaño, EP OUT, EP IN, tamaño
    TUD_CDC_DESCRIPTOR(ITF_NUM_CDC, 4, EPNUM_CDC_NOTIF, 8,
                       EPNUM_CDC_OUT, EPNUM_CDC_IN, CFG_TUD_CDC_EP_BUFSIZE),
};

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    return desc_configuration;
}

/* ----------------------------- Strings ----------------------------------- */
enum {
    STRID_LANGID = 0,
    STRID_MANUFACTURER,
    STRID_PRODUCT,
    STRID_SERIAL,
    STRID_CDC,
};

/* Mismos datos que devuelve *IDN? (scpi_server.c), para que en `lsusb` y en el
 * administrador de dispositivos se reconozca qué es. */
static const char *const string_desc[] = {
    [STRID_MANUFACTURER] = "La Trinidad",
    [STRID_PRODUCT]      = "CEP Carga Electronica",
    [STRID_SERIAL]       = NULL,     // UID del micro, se arma en runtime
    [STRID_CDC]          = "CEP SCPI",
};

static uint16_t s_desc_str[32 + 1];

/* Número de serie = UID de 96 bits del micro (misma dirección en STM32 y
 * GD32). Con dos placas enchufadas, udev/Windows las distinguen por esto y
 * se puede fijar un nombre estable: /dev/serial/by-id/usb-La_Trinidad_CEP_Carga_Electronica_<UID>-if00. */
static size_t serial_from_uid(uint16_t *dst) {
    static const char hex[] = "0123456789ABCDEF";
    const uint8_t *uid = (const uint8_t *)UID_BASE;
    size_t n = 0;
    for (size_t i = 0; i < 12; i++) {
        dst[n++] = hex[uid[i] >> 4];
        dst[n++] = hex[uid[i] & 0x0F];
    }
    return n;
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    size_t chr_count;

    if (index == STRID_LANGID) {
        s_desc_str[1] = 0x0409;     // inglés (EE.UU.), el único que piden los hosts
        chr_count = 1;
    } else if (index == STRID_SERIAL) {
        chr_count = serial_from_uid(&s_desc_str[1]);
    } else {
        if (index >= sizeof(string_desc) / sizeof(string_desc[0]) || string_desc[index] == NULL) {
            return NULL;
        }
        const char *str = string_desc[index];
        chr_count = strlen(str);
        if (chr_count > 32) {
            chr_count = 32;
        }
        for (size_t i = 0; i < chr_count; i++) {
            s_desc_str[1 + i] = (uint8_t)str[i];   // ASCII -> UTF-16
        }
    }

    // Primer elemento: largo total en bytes y tipo de descriptor
    s_desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * chr_count + 2));
    return s_desc_str;
}
