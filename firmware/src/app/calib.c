#include <stddef.h>
#include <string.h>
#include "calib.h"
#include "load.h"
#include "drivers/flash.h"
#include "FreeRTOS.h"
#include "task.h"

/* Página reservada en el linker script (sección CALIB) */
extern const uint8_t _calib_start[];
#define CALIB_ADDR      ((uint32_t)_calib_start)

#define CALIB_MAGIC     0x43414C31u     // "CAL1"
#define CALIB_VERSION   1u

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t size;          // sizeof(calib_t) al grabar
    calib_t  data;
    uint32_t crc;           // CRC-32 de todo lo anterior
} calib_record_t;

static calib_t s_cal;
static bool    s_from_flash = false;
static bool    s_dirty = false;

/* CRC-32 (polinomio 0xEDB88320), bit a bit: son 40 bytes una vez por arranque */
static uint32_t crc32(const void *data, size_t len) {
    const uint8_t *p = data;
    uint32_t crc = 0xFFFFFFFFu;
    while (len--) {
        crc ^= *p++;
        for (int k = 0; k < 8; k++) {
            crc = (crc >> 1) ^ (0xEDB88320u & (uint32_t)-(int32_t)(crc & 1u));
        }
    }
    return ~crc;
}

void calib_defaults(calib_t *c) {
    c->volt_gain   = VOLT_CAL_GAIN;
    c->volt_offset = VOLT_CAL_OFFSET;
    c->curr_gain   = CURR_CAL_GAIN;
    c->curr_offset = CURR_CAL_OFFSET;
    c->temp_offset = TEMP_CAL_OFFSET;
    c->dac_gain    = DAC_CAL_GAIN;
    c->dac_offset  = DAC_CAL_OFFSET;
}

static bool in_range(float v, float lo, float hi) {
    return v >= lo && v <= hi;      // NaN da falso
}

static bool valid(const calib_t *c) {
    return in_range(c->volt_gain, CAL_GAIN_MIN, CAL_GAIN_MAX) &&
           in_range(c->curr_gain, CAL_GAIN_MIN, CAL_GAIN_MAX) &&
           in_range(c->dac_gain,  CAL_GAIN_MIN, CAL_GAIN_MAX) &&
           in_range(c->volt_offset, -CAL_VOLT_OFFSET_MAX, CAL_VOLT_OFFSET_MAX) &&
           in_range(c->curr_offset, -CAL_CURR_OFFSET_MAX, CAL_CURR_OFFSET_MAX) &&
           in_range(c->dac_offset,  -CAL_CURR_OFFSET_MAX, CAL_CURR_OFFSET_MAX) &&
           in_range(c->temp_offset, -CAL_TEMP_OFFSET_MAX, CAL_TEMP_OFFSET_MAX);
}

void calib_init(void) {
    const calib_record_t *r = (const calib_record_t *)CALIB_ADDR;

    calib_defaults(&s_cal);
    s_from_flash = false;

    if (r->magic == CALIB_MAGIC && r->version == CALIB_VERSION &&
        r->size == sizeof(calib_t) &&
        r->crc == crc32(r, offsetof(calib_record_t, crc)) &&
        valid(&r->data)) {
        s_cal = r->data;
        s_from_flash = true;
    }
    s_dirty = false;
}

void calib_get(calib_t *c) {
    taskENTER_CRITICAL();
    *c = s_cal;
    taskEXIT_CRITICAL();
}

bool calib_set(const calib_t *c) {
    if (!valid(c)) {
        return false;
    }
    taskENTER_CRITICAL();
    s_cal = *c;
    s_dirty = true;
    taskEXIT_CRITICAL();
    return true;
}

bool calib_from_flash(void) { return s_from_flash; }
bool calib_dirty(void)      { return s_dirty; }

int calib_save(void) {
    if (!load_is_idle()) {
        return -1;
    }

    calib_record_t r;
    memset(&r, 0xFF, sizeof(r));
    r.magic   = CALIB_MAGIC;
    r.version = CALIB_VERSION;
    r.size    = sizeof(calib_t);
    calib_get(&r.data);
    r.crc     = crc32(&r, offsetof(calib_record_t, crc));

    // Con el scheduler suspendido nadie puede encender la salida mientras la
    // CPU está frenada por el borrado. Las interrupciones siguen (se frenan
    // igual que la CPU, pero no se pierden).
    vTaskSuspendAll();
    int res = flash_erase_page(CALIB_ADDR);
    if (res == 0) {
        res = flash_program(CALIB_ADDR, &r, sizeof(r));
    }
    (void)xTaskResumeAll();

    if (res != 0) {
        return res - 10;
    }
    s_from_flash = true;
    s_dirty = false;
    return 0;
}
