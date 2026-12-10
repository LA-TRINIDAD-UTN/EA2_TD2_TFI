#include "adc.h"
#include "board.h"

static volatile uint16_t   s_buf[2][ADC_BLOCK_SETS][ADC_CHANNELS];
static volatile TaskHandle_t s_task = NULL;
static volatile uint32_t   s_overruns = 0;
static volatile uint32_t   s_dma_irqs = 0;
static void (*volatile s_awd_cb)(void) = NULL;

void adc_init(void) {
    RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_ADC1EN;
    RCC->APB1ENR |= RCC_APB1ENR_TIM3EN;
    RCC->AHBENR  |= RCC_AHBENR_DMA1EN;

    // ADCCLK = 72 MHz / 6 = 12 MHz (máximo 14 MHz)
    RCC->CFGR &= ~RCC_CFGR_ADCPRE;
    RCC->CFGR |= RCC_CFGR_ADCPRE_DIV6;

    // PA4, PA5 y PA6 como entradas analógicas
    GPIOA->CRL &= ~(GPIO_CRL_MODE4 | GPIO_CRL_CNF4 |
                    GPIO_CRL_MODE5 | GPIO_CRL_CNF5 |
                    GPIO_CRL_MODE6 | GPIO_CRL_CNF6);

    // 239,5 ciclos de muestreo: 3 x (239,5 + 12,5) / 12 MHz = 63 us por juego,
    // muy por debajo de los 500 us entre disparos
    ADC1->SMPR2 |= ADC_SMPR2_SMP4 | ADC_SMPR2_SMP5 | ADC_SMPR2_SMP6;

    // Secuencia de 3 conversiones: I, T, V
    ADC1->SQR1 = (ADC_CHANNELS - 1) << ADC_SQR1_L_Pos;
    ADC1->SQR3 = (ADC_CH_CURRENT << ADC_SQR3_SQ1_Pos) |
                 (ADC_CH_TEMP    << ADC_SQR3_SQ2_Pos) |
                 (ADC_CH_VOLTAGE << ADC_SQR3_SQ3_Pos);
    ADC1->CR1 |= ADC_CR1_SCAN;     // el watchdog analógico se suma en adc_awd_init

    ADC1->CR2 |= ADC_CR2_ADON;
    for (volatile int i = 0; i < 100; i++);     // t_STAB >= 1 us

    ADC1->CR2 |= ADC_CR2_RSTCAL;
    while (ADC1->CR2 & ADC_CR2_RSTCAL);
    ADC1->CR2 |= ADC_CR2_CAL;
    while (ADC1->CR2 & ADC_CR2_CAL);

    // Disparo por SWSTART (EXTSEL = 111) desde la ISR de update del TIM3, con
    // DMA. TIM3_TRGO (EXTSEL = 100) sería sin CPU, pero en el clon de la Blue
    // Pill el ADC nunca arranca con ese disparo: SR queda en 0 y el DMA sin
    // transferencias (probado 2026-12-10). La ISR cuesta unos ciclos a 2 kHz.
    // Escribir ADON con 1 arranca una conversión, salvo que en la misma
    // escritura cambie otro bit del registro, que es el caso.
    ADC1->CR2 |= ADC_CR2_DMA | ADC_CR2_EXTTRIG | (7u << ADC_CR2_EXTSEL_Pos);

    // DMA1 canal 1: ADC1->DR -> s_buf, 16 bits, circular, aviso en mitad y final
    DMA1_Channel1->CCR   = 0;
    DMA1_Channel1->CPAR  = (uint32_t)&ADC1->DR;
    DMA1_Channel1->CMAR  = (uint32_t)s_buf;
    DMA1_Channel1->CNDTR = 2u * ADC_BLOCK_SETS * ADC_CHANNELS;
    DMA1_Channel1->CCR   = DMA_CCR_MINC | DMA_CCR_PSIZE_0 | DMA_CCR_MSIZE_0 |
                           DMA_CCR_CIRC | DMA_CCR_HTIE | DMA_CCR_TCIE;
    NVIC_SetPriority(DMA1_Channel1_IRQn, 6);
    NVIC_EnableIRQ(DMA1_Channel1_IRQn);

    // TIM3: 72 MHz / 72 = 1 MHz, update cada ADC_SAMPLE_US
    TIM3->PSC = 71;
    TIM3->ARR = ADC_SAMPLE_US - 1;
    TIM3->DIER = TIM_DIER_UIE;
    NVIC_SetPriority(TIM3_IRQn, 6);
    NVIC_EnableIRQ(TIM3_IRQn);
}

void TIM3_IRQHandler(void) {
    TIM3->SR = ~TIM_SR_UIF;
    ADC1->CR2 |= ADC_CR2_SWSTART;
}

void adc_awd_init(uint16_t high_counts, void (*cb)(void)) {
    s_awd_cb = cb;
    ADC1->HTR = high_counts & 0x0FFF;
    ADC1->LTR = 0;
    // Un solo canal (AWDSGL) del grupo regular (AWDEN): el de corriente
    ADC1->CR1 = (ADC1->CR1 & ~ADC_CR1_AWDCH) |
                (ADC_CH_CURRENT << ADC_CR1_AWDCH_Pos) | ADC_CR1_AWDSGL | ADC_CR1_AWDEN;
    NVIC_SetPriority(ADC1_2_IRQn, 5);
    NVIC_EnableIRQ(ADC1_2_IRQn);
    adc_awd_arm();
}

void adc_awd_arm(void) {
    ADC1->SR = ~ADC_SR_AWD;         // los flags del SR se borran escribiendo 0
    ADC1->CR1 |= ADC_CR1_AWDIE;
}

void ADC1_2_IRQHandler(void) {
    if ((ADC1->SR & ADC_SR_AWD) && (ADC1->CR1 & ADC_CR1_AWDIE)) {
        ADC1->CR1 &= ~ADC_CR1_AWDIE;
        ADC1->SR = ~ADC_SR_AWD;
        if (s_awd_cb != NULL) {
            s_awd_cb();
        }
    }
}

void adc_start(TaskHandle_t task) {
    s_task = task;
    DMA1_Channel1->CCR |= DMA_CCR_EN;
    TIM3->CNT = 0;
    TIM3->CR1 |= TIM_CR1_CEN;
}

const adc_block_t *adc_block(int half) {
    // Se lee mientras el DMA escribe la otra mitad: el volatile se descarta a
    // propósito, la mitad pedida no cambia hasta dentro de 100 ms
    return (const adc_block_t *)s_buf[half & 1];
}

uint32_t adc_overruns(void) {
    return s_overruns;
}

void adc_debug(uint32_t out[5]) {
    out[0] = TIM3->CNT;
    out[1] = DMA1_Channel1->CNDTR;
    out[2] = ADC1->SR;
    out[3] = ADC1->CR2;
    out[4] = s_dma_irqs;
}

void DMA1_Channel1_IRQHandler(void) {
    s_dma_irqs++;
    uint32_t isr = DMA1->ISR;
    uint32_t ev = 0;

    if (isr & DMA_ISR_HTIF1) ev |= ADC_EVT_HALF0;
    if (isr & DMA_ISR_TCIF1) ev |= ADC_EVT_HALF1;
    DMA1->IFCR = DMA_IFCR_CGIF1;

    if (ev && s_task != NULL) {
        BaseType_t woken = pdFALSE;
        uint32_t previo = 0;
        // eSetBits acumula: si la tarea no leyó la mitad anterior, la otra
        // ya llegó y esa lectura vieja se perdió
        xTaskNotifyAndQueryFromISR(s_task, ev, eSetBits, &previo, &woken);
        if (previo & (ADC_EVT_HALF0 | ADC_EVT_HALF1)) {
            s_overruns++;
        }
        portYIELD_FROM_ISR(woken);
    }
}
