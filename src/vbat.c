/* vbat.c - battery voltage from the display's own divider (PA5, ADC1 channel 5), when the controller doesn't report it. */
#include "vbat.h"
#include "board.h"
#include "settings.h"
#include "system.h"

static uint32_t filt;   /* ADC counts << 4 */

void vbat_init(void) {
    RCC_APB2ENR |= 1u << 8;                        /* ADC1 */
    pin_mode(PIN_VBAT, GPIO_ANALOG);
    ADC_CCR = (ADC_CCR & ~(3u << 16)) | (1u << 16); /* ADC clock = APB2 / 4 = 15 MHz */
    ADC1_CR1 = 0;
    ADC1_SMPR2 = 7u << (3u * VBAT_ADC_CH);         /* 480 cycles: the divider is high-impedance */
    ADC1_SQR1 = 0;                                 /* one conversion */
    ADC1_SQR3 = VBAT_ADC_CH;
    ADC1_CR2 = 1u;                                 /* ADON */
    delay_us(10);
}

static uint16_t adc_read(void) {
    ADC1_SR = 0;
    ADC1_CR2 |= 1u << 30;                          /* SWSTART */
    for (uint32_t t = 100000; !(ADC1_SR & 2u) && t; t--) {}
    return (uint16_t)(ADC1_DR & 0x0FFF);
}

uint32_t vbat_mv(void) {
    uint32_t raw = adc_read();
    filt = filt ? filt - (filt >> 3) + (raw << 1) : raw << 4;  /* IIR, alpha = 1/8 */
    return ((filt >> 4) * g_set.vbat_cal) / 4095u;
}

uint8_t vbat_percent(uint32_t mv, uint8_t cells) {
    if (!cells) return 0;
    uint32_t cell = mv / cells;              /* linear 3.30 V .. 4.10 V per cell */
    if (cell <= 3300) return 0;
    if (cell >= 4100) return 100;
    return (uint8_t)((cell - 3300) / 8);
}
