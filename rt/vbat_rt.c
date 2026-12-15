/* vbat_rt.c - battery voltage from the board's own divider (ADC1). Bafang samples channels 3, 4 and 5; which one is
 * the battery isn't known yet, so VBAT_ADC_CH (board.h) is a guess and vbat_raw() lets the INFO page show all three.
 * The ADC runs from its own asynchronous clock, 12 bit, 32-sample hardware average. */
#include "vbat.h"
#include "board.h"
#include "settings.h"
#include "system.h"

static uint32_t filt;
static uint8_t ok;

void vbat_init(void) {
    ccm_gate_on(1, 8);                                  /* ADC1 */
    /* ADACK clock, 12 bit, long sample, ADSTS 3, 32-sample average */
    ADC1_CFG = 3u | (2u << 2) | (1u << 4) | (3u << 8) | (3u << 14);
    ADC1_GC = 1u | (1u << 5);                           /* ADACKEN, AVGE */
    ADC1_GC |= 1u << 7;                                 /* calibrate */
    for (uint32_t t = 0; t < 2000000u && (ADC1_GC & (1u << 7)); t++) {}
    ok = !(ADC1_GS & 2u);                               /* CALF clear */
    ADC1_GS = 2u;
}

uint16_t vbat_raw(unsigned ch) {
    if (!ok && !(ADC1_CFG & 3u)) return 0;
    ADC1_HC0 = ch & 0x1Fu;
    for (uint32_t t = 0; t < 400000u; t++)
        if (ADC1_HS & 1u) return (uint16_t)(ADC1_R0 & 0xFFFu);
    return 0;
}

uint32_t vbat_mv(void) {
    uint32_t raw = vbat_raw(VBAT_ADC_CH);
    filt = filt ? filt - (filt >> 3) + (raw << 1) : raw << 4;
    return ((filt >> 4) * g_set.vbat_cal) / 4095u;
}

uint8_t vbat_percent(uint32_t mv, uint8_t cells) {
    if (!cells) return 0;
    uint32_t cell = mv / cells;
    if (cell <= 3300) return 0;
    if (cell >= 4100) return 100;
    return (uint8_t)((cell - 3300) / 8);
}
