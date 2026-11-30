#include "i2c.h"
#include "stm32f1xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#define I2C_TIMEOUT 50000

static SemaphoreHandle_t xI2CMutex = NULL;

void i2c1_init(void) {
    // 1. Habilitar reloj para GPIOB y el periférico I2C2
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C2EN;

    // 2. Configurar PB10 (SCL) y PB11 (SDA) como Salida Función Alternativa Open-Drain (50 MHz)
    GPIOB->CRH &= ~(GPIO_CRH_MODE10 | GPIO_CRH_CNF10 | GPIO_CRH_MODE11 | GPIO_CRH_CNF11);
    GPIOB->CRH |=  (GPIO_CRH_MODE10 | GPIO_CRH_CNF10 | GPIO_CRH_MODE11 | GPIO_CRH_CNF11);

    // 3. Crear mutex para sincronizar accesos concurrentes (OLED y DAC)
    if (xI2CMutex == NULL) {
        xI2CMutex = xSemaphoreCreateMutex();
    }

    // 4. Reset del periférico I2C2 para asegurar un estado limpio
    I2C2->CR1 |= I2C_CR1_SWRST;
    for (volatile int i = 0; i < 1000; i++);
    I2C2->CR1 &= ~I2C_CR1_SWRST;

    // 5. Obtener frecuencia del reloj APB1 (PCLK1)
    SystemCoreClockUpdate();
    uint32_t ppre1 = (RCC->CFGR & RCC_CFGR_PPRE1) >> RCC_CFGR_PPRE1_Pos;
    uint32_t pclk1 = SystemCoreClock >> APBPrescTable[ppre1];
    uint32_t freq_mhz = pclk1 / 1000000U;
    if (freq_mhz < 2) {
        freq_mhz = 2; // Mínimo exigido por la especificación STM32 I2C
    }

    // Configurar la frecuencia periférica en CR2
    I2C2->CR2 = (freq_mhz & I2C_CR2_FREQ);

    // 6. Configurar velocidad: 400 kHz (Modo Rápido) para refresco ágil de pantalla
    I2C2->CCR = I2C_CCR_FS | (pclk1 / (3 * 400000U));
    I2C2->TRISE = ((freq_mhz * 300U) / 1000U) + 1;

    // 7. Habilitar el periférico I2C2
    I2C2->CR1 |= I2C_CR1_PE;
}

int i2c1_write(uint8_t dev_addr, uint8_t reg, const uint8_t *data, size_t size) {
    uint32_t timeout;
    BaseType_t mutex_tomado = pdFALSE;

    // Si el scheduler de FreeRTOS ya arrancó, tomar el mutex
    if (xI2CMutex != NULL && xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) {
        if (xSemaphoreTake(xI2CMutex, pdMS_TO_TICKS(100)) == pdPASS) {
            mutex_tomado = pdTRUE;
        } else {
            return -10; // Timeout esperando el bus I2C
        }
    }

    int ret = 0;

    // 1. Esperar a que el bus esté libre
    timeout = I2C_TIMEOUT;
    while (I2C2->SR2 & I2C_SR2_BUSY) {
        if (--timeout == 0) {
            // Si el bus quedó colgado, reiniciar periférico
            I2C2->CR1 |= I2C_CR1_SWRST;
            for (volatile int i = 0; i < 100; i++);
            I2C2->CR1 &= ~I2C_CR1_SWRST;
            i2c1_init();
            ret = -1;
            goto salir;
        }
    }

    // 2. Generar condición de START
    I2C2->CR1 |= I2C_CR1_START;
    timeout = I2C_TIMEOUT;
    while (!(I2C2->SR1 & I2C_SR1_SB)) {
        if (--timeout == 0) { ret = -2; goto salir; }
    }

    // 3. Enviar dirección del esclavo (modo escritura, bit 0 en 0)
    I2C2->DR = (dev_addr & ~0x01);
    timeout = I2C_TIMEOUT;
    while (!(I2C2->SR1 & I2C_SR1_ADDR)) {
        if (I2C2->SR1 & I2C_SR1_AF) {
            // NACK recibido: limpiar AF y enviar STOP
            I2C2->SR1 &= ~I2C_SR1_AF;
            I2C2->CR1 |= I2C_CR1_STOP;
            ret = -3;
            goto salir;
        }
        if (--timeout == 0) { ret = -3; goto salir; }
    }

    // 4. Limpiar bandera ADDR leyendo SR1 y luego SR2
    (void)I2C2->SR1;
    (void)I2C2->SR2;

    // 5. Enviar byte de registro/control (0x00 para comandos, 0x40 para datos)
    timeout = I2C_TIMEOUT;
    while (!(I2C2->SR1 & I2C_SR1_TXE)) {
        if (--timeout == 0) { ret = -4; goto salir; }
    }
    I2C2->DR = reg;

    // 6. Enviar búfer de datos
    for (size_t i = 0; i < size; i++) {
        timeout = I2C_TIMEOUT;
        while (!(I2C2->SR1 & I2C_SR1_TXE)) {
            if (--timeout == 0) { ret = -5; goto salir; }
        }
        I2C2->DR = data[i];
    }

    // 7. Esperar a que la transferencia termine (BTF: Byte Transfer Finished)
    timeout = I2C_TIMEOUT;
    while (!(I2C2->SR1 & I2C_SR1_BTF)) {
        if (--timeout == 0) { ret = -6; goto salir; }
    }

    // 8. Generar condición de STOP
    I2C2->CR1 |= I2C_CR1_STOP;

salir:
    if (mutex_tomado) {
        xSemaphoreGive(xI2CMutex);
    }
    return ret;
}
