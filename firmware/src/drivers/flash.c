#include "flash.h"
#include "stm32f1xx.h"


static void unlock(void) {
    if (FLASH->CR & FLASH_CR_LOCK) {
        FLASH->KEYR = FLASH_KEY1;
        FLASH->KEYR = FLASH_KEY2;
    }
}

static void lock(void) {
    FLASH->CR |= FLASH_CR_LOCK;
}

/* Espera fin de operación. Devuelve < 0 si hubo error de programación o de
 * protección de escritura. */
static int wait_done(void) {
    while (FLASH->SR & FLASH_SR_BSY);
    uint32_t sr = FLASH->SR;
    FLASH->SR = FLASH_SR_EOP | FLASH_SR_PGERR | FLASH_SR_WRPRTERR;   // se borran escribiendo 1
    if (sr & FLASH_SR_PGERR)    return -1;
    if (sr & FLASH_SR_WRPRTERR) return -2;
    return 0;
}

int flash_erase_page(uint32_t addr) {
    if (addr % FLASH_PAGE_SIZE) {
        return -3;
    }
    unlock();
    while (FLASH->SR & FLASH_SR_BSY);
    FLASH->CR |= FLASH_CR_PER;
    FLASH->AR = addr;
    FLASH->CR |= FLASH_CR_STRT;
    int r = wait_done();
    FLASH->CR &= ~FLASH_CR_PER;
    lock();

    // Verificar que quedó en 0xFF
    for (uint32_t a = addr; a < addr + FLASH_PAGE_SIZE && r == 0; a += 4) {
        if (*(volatile uint32_t *)a != 0xFFFFFFFFu) {
            r = -4;
        }
    }
    return r;
}

int flash_program(uint32_t addr, const void *data, size_t len) {
    if ((addr & 1u) || (len & 1u)) {
        return -3;
    }
    const uint16_t *src = (const uint16_t *)data;
    int r = 0;

    unlock();
    while (FLASH->SR & FLASH_SR_BSY);
    FLASH->CR |= FLASH_CR_PG;
    for (size_t i = 0; i < len / 2 && r == 0; i++) {
        *(volatile uint16_t *)(addr + 2 * i) = src[i];     // la escritura dispara el programado
        r = wait_done();
        if (r == 0 && *(volatile uint16_t *)(addr + 2 * i) != src[i]) {
            r = -5;
        }
    }
    FLASH->CR &= ~FLASH_CR_PG;
    lock();
    return r;
}
