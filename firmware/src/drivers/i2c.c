#include "i2c.h"
#include "stm32f1xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"

#define I2C_TIMEOUT 50000

static SemaphoreHandle_t s_mutex = NULL;
static StaticSemaphore_t s_mutex_buf;

static void i2c_hw_reset(void) {
    I2C2->CR1 |= I2C_CR1_SWRST;
    for (volatile int i = 0; i < 1000; i++);
    I2C2->CR1 &= ~I2C_CR1_SWRST;
}

static void i2c_hw_config(void) {
    uint32_t ppre1 = (RCC->CFGR & RCC_CFGR_PPRE1) >> RCC_CFGR_PPRE1_Pos;
    uint32_t pclk1 = SystemCoreClock >> APBPrescTable[ppre1];
    uint32_t freq_mhz = pclk1 / 1000000U;
    if (freq_mhz < 2) {
        freq_mhz = 2;   // mínimo que admite el periférico
    }

    I2C2->CR2   = freq_mhz & I2C_CR2_FREQ;
    I2C2->CCR   = I2C_CCR_FS | (pclk1 / (3 * 400000U));     // 400 kHz, duty 2:1
    I2C2->TRISE = ((freq_mhz * 300U) / 1000U) + 1;          // 300 ns en fast mode
    I2C2->CR1  |= I2C_CR1_PE;
}

void i2c_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPBEN;
    RCC->APB1ENR |= RCC_APB1ENR_I2C2EN;

    // PB10 (SCL) y PB11 (SDA): función alternativa open-drain, 50 MHz
    GPIOB->CRH &= ~(GPIO_CRH_MODE10 | GPIO_CRH_CNF10 | GPIO_CRH_MODE11 | GPIO_CRH_CNF11);
    GPIOB->CRH |=  (GPIO_CRH_MODE10 | GPIO_CRH_CNF10 | GPIO_CRH_MODE11 | GPIO_CRH_CNF11);

    if (s_mutex == NULL) {
        s_mutex = xSemaphoreCreateMutexStatic(&s_mutex_buf);
    }

    i2c_hw_reset();
    i2c_hw_config();
}

/* Espera a que se levante `flag` en SR1. Devuelve 0 si llegó, -1 si hubo NACK
 * (AF) o timeout. */
static int wait_sr1(uint32_t flag) {
    uint32_t timeout = I2C_TIMEOUT;
    while (!(I2C2->SR1 & flag)) {
        if ((I2C2->SR1 & I2C_SR1_AF) || --timeout == 0) {
            return -1;
        }
    }
    return 0;
}

int i2c_write(uint8_t dev_addr, uint8_t reg, const uint8_t *data, size_t size) {
    int tomado = 0;
    int ret = 0;

    if (s_mutex != NULL && xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED) {
        if (xSemaphoreTake(s_mutex, pdMS_TO_TICKS(100)) != pdPASS) {
            return -10;
        }
        tomado = 1;
    }

    // 1. Bus libre. Si quedó colgado, se reinicia el periférico y se aborta.
    uint32_t timeout = I2C_TIMEOUT;
    while (I2C2->SR2 & I2C_SR2_BUSY) {
        if (--timeout == 0) {
            i2c_hw_reset();
            i2c_hw_config();
            ret = -1;
            goto salir;
        }
    }

    // 2. START, dirección (escritura), registro y datos
    I2C2->CR1 |= I2C_CR1_START;
    if (wait_sr1(I2C_SR1_SB))   { ret = -2; goto stop; }

    I2C2->DR = dev_addr & ~0x01;
    if (wait_sr1(I2C_SR1_ADDR)) { ret = -3; goto stop; }
    (void)I2C2->SR1;            // limpiar ADDR: leer SR1 y después SR2
    (void)I2C2->SR2;

    if (wait_sr1(I2C_SR1_TXE))  { ret = -4; goto stop; }
    I2C2->DR = reg;

    for (size_t i = 0; i < size; i++) {
        if (wait_sr1(I2C_SR1_TXE)) { ret = -5; goto stop; }
        I2C2->DR = data[i];
    }

    if (wait_sr1(I2C_SR1_BTF))  { ret = -6; goto stop; }

stop:
    // STOP también después de un error a mitad de la transferencia: si no, el
    // esclavo queda con el bus tomado y la próxima escritura arranca con BUSY.
    I2C2->SR1 &= ~I2C_SR1_AF;
    I2C2->CR1 |= I2C_CR1_STOP;

salir:
    if (tomado) {
        xSemaphoreGive(s_mutex);
    }
    return ret;
}
