/* system.c - clock, millisecond tick, delays, watchdog, reset (STM32F205). */
#include "system.h"

volatile uint32_t g_ms;
uint32_t g_hclk = 16000000u, g_pclk1 = 16000000u;      /* reset state: HSI 16 MHz */

void SysTick_Handler(void) { g_ms++; }

void clock_init_120mhz(void) {
    /* HSI 16 MHz / M 16 = 1 MHz, x N 240 = 240 MHz VCO, / P 2 = 120 MHz SYSCLK, / Q 5 = 48 MHz */
    RCC_CR |= 1u;                                       /* HSI on (it is after reset) */
    while (!(RCC_CR & 2u)) {}
    RCC_CR &= ~(1u << 24);                              /* PLL off to configure */
    while (RCC_CR & (1u << 25)) {}
    RCC_PLLCFGR = 16u | (240u << 6) | (0u << 16) /* P = 2 */ | (0u << 22) /* src HSI */ | (5u << 24);
    RCC_CR |= 1u << 24;
    while (!(RCC_CR & (1u << 25))) {}
    FLASH_ACR = (1u << 8) | (1u << 9) | (1u << 10) | 3u;        /* prefetch, I/D cache, 3 wait states */
    while ((FLASH_ACR & 7u) != 3u) {}
    RCC_CFGR = (RCC_CFGR & ~0xFCF3u) | (0u << 4) /* AHB /1 */ | (5u << 10) /* APB1 /4 */ | (4u << 13) /* APB2 /2 */;
    RCC_CFGR = (RCC_CFGR & ~3u) | 2u;                   /* SYSCLK = PLL */
    while (((RCC_CFGR >> 2) & 3u) != 2u) {}
    g_hclk = 120000000u;
    g_pclk1 = 30000000u;
}

void systick_init(void) {
    SYST_RVR = g_hclk / 1000u - 1u;
    SYST_CVR = 0;
    SYST_CSR = 7;                                       /* core clock, interrupt, enable */
}

void delay_ms(uint32_t ms) {
    uint32_t t0 = g_ms;
    while ((uint32_t)(g_ms - t0) < ms) {}
}

void delay_us(uint32_t us) {
    volatile uint32_t n = us * (g_hclk / 4000000u) + 1u;   /* ~4 cycles per iteration */
    while (n--) {}
}

void system_reset(void) {
    __asm volatile("dsb");
    SCB_AIRCR = 0x05FA0004u;                            /* SYSRESETREQ */
    __asm volatile("dsb");
    for (;;) {}
}

void wdt_init(void) {
    IWDG_KR = 0xCCCCu;                                  /* start (LSI ~32 kHz) */
    IWDG_KR = 0x5555u;
    IWDG_PR = 4;                                        /* /64: 2 ms per count */
    IWDG_RLR = 1000;                                    /* ~2 s */
    IWDG_KR = 0xAAAAu;
}

void chip_serial(char out[21]) {
    const volatile uint32_t *u = (const volatile uint32_t *)UID_BASE;
    /* as the test firmware: UID0, UID1 in hex, then the low 16 bits of UID2 */
    uint32_t w[3] = {u[0], u[1], u[2] << 16};
    static const char hx[] = "0123456789ABCDEF";
    for (int i = 0; i < 20; i++) out[i] = hx[(w[i / 8] >> (28 - 4 * (i % 8))) & 15u];
    out[20] = 0;
}
