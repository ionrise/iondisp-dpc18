/*
 * eeprom.c - 24C04 on LPI2C3 (polled, 100 kHz from the 24 MHz oscillator).
 * Device address 0x50 | address bit 8; 16-byte pages; ~5 ms write cycle (polled by address acknowledge).
 * Every wait is bounded, so a dead bus returns an error instead of hanging (the fault path relies on it).
 */
#include "eeprom.h"
#include "rt1062.h"
#include "board.h"

#define MSR_TDF  (1u << 0)
#define MSR_RDF  (1u << 1)
#define MSR_EPF  (1u << 8)
#define MSR_SDF  (1u << 9)
#define MSR_NDF  (1u << 10)
#define MSR_ALF  (1u << 11)
#define MSR_FEF  (1u << 12)
#define MSR_MBF  (1u << 24)
#define MSR_ERR  (MSR_NDF | MSR_ALF | MSR_FEF)
#define CMD_TX    (0u << 8)
#define CMD_RX    (1u << 8)
#define CMD_STOP  (2u << 8)
#define CMD_START (4u << 8)

static uint8_t ready;

void eeprom_init(void) {
    ccm_gate_on(2, 5);                                   /* LPI2C3 */
    /* LPI2C root = osc 24 MHz / 1 */
    CCM_CSCDR2 = (CCM_CSCDR2 & ~(0x1F80000u | 0x40000u)) | 0x40000u;
    iomux(0x401F8114u, 1, 0x401F84E0u, 2, 0x401F8304u, PAD_I2C, 1);   /* GPIO_AD_B1_06 = LPI2C3_SDA */
    iomux(0x401F8118u, 1, 0x401F84DCu, 2, 0x401F8308u, PAD_I2C, 1);   /* GPIO_AD_B1_07 = LPI2C3_SCL */
    I2C_MCR = 2u;                                        /* software reset */
    I2C_MCR = 0;
    I2C_MCFGR1 = 2u;                                     /* prescale /4: 6 MHz */
    I2C_MCFGR2 = (2u << 24) | (2u << 16);                /* glitch filters, bus idle off */
    /* SCL ~100 kHz: (CLKLO + CLKHI + 2 + latency) x 4 / 24 MHz ~ 10 us */
    I2C_MCCR0 = 32u | (24u << 8) | (16u << 16) | (8u << 24);
    I2C_MFCR = 0;
    I2C_MCR = 1u;                                        /* MEN */
    ready = 1;
}

static int wait_tx_room(void) {
    for (uint32_t t = 0; t < 200000u; t++) {
        uint32_t s = I2C_MSR;
        if (s & MSR_ERR) return -1;
        if ((I2C_MFSR & 7u) < 4u) return 0;
    }
    return -2;
}

static int finish(void) {
    for (uint32_t t = 0; t < 400000u; t++) {
        uint32_t s = I2C_MSR;
        if (s & MSR_SDF) { I2C_MSR = MSR_SDF | MSR_EPF; return (s & MSR_ERR) ? -1 : 0; }
        if (s & MSR_ERR) break;
    }
    /* error or timeout: clear flags, flush, release the bus */
    I2C_MCR = 1u | (1u << 8) | (1u << 9);               /* MEN, reset TX and RX FIFOs */
    I2C_MSR = 0x00007F00u;
    if (I2C_MSR & MSR_MBF) { I2C_MTDR = CMD_STOP; for (uint32_t t = 0; t < 100000u && (I2C_MSR & MSR_MBF); t++) {} }
    I2C_MSR = 0x00007F00u;
    return -1;
}

static int push(uint32_t w) { if (wait_tx_room()) return -1; I2C_MTDR = w; return 0; }

int eeprom_read(uint16_t addr, void *dst, unsigned len) {
    uint8_t *d = (uint8_t *)dst;
    if (!ready || addr + len > EE_SIZE) return -3;
    while (len) {
        unsigned n = len > 64 ? 64 : len;
        uint8_t dev = (uint8_t)(0x50u | ((addr >> 8) & 1u));
        I2C_MSR = 0x00007F00u;
        if (push(CMD_START | (dev << 1)) || push(CMD_TX | (addr & 0xFFu)) ||
            push(CMD_START | (dev << 1) | 1u) || push(CMD_RX | (n - 1u))) return finish(), -1;
        for (unsigned i = 0; i < n; i++) {
            uint32_t r = 0x4000u;
            for (uint32_t t = 0; t < 400000u && (r & 0x4000u); t++) {
                r = I2C_MRDR;
                if (I2C_MSR & MSR_ERR) return finish(), -1;
            }
            if (r & 0x4000u) return finish(), -2;
            d[i] = (uint8_t)r;
        }
        if (push(CMD_STOP)) return finish(), -1;
        if (finish()) return -1;
        d += n; addr = (uint16_t)(addr + n); len -= n;
    }
    return 0;
}

static int write_page(uint16_t addr, const uint8_t *s, unsigned n) {
    uint8_t dev = (uint8_t)(0x50u | ((addr >> 8) & 1u));
    I2C_MSR = 0x00007F00u;
    if (push(CMD_START | (dev << 1)) || push(CMD_TX | (addr & 0xFFu))) return finish(), -1;
    for (unsigned i = 0; i < n; i++) if (push(CMD_TX | s[i])) return finish(), -1;
    if (push(CMD_STOP) || finish()) return -1;
    delay_us(10000);                                     /* write cycle (5 ms max); cycle-counted (works in a fault handler), long enough at any core clock */
    return 0;
}

int eeprom_write(uint16_t addr, const void *src, unsigned len) {
    const uint8_t *s = (const uint8_t *)src;
    if (!ready || addr + len > EE_SIZE) return -3;
    while (len) {
        unsigned n = 16u - (addr & 15u);                 /* never cross a 16-byte page */
        if (n > len) n = len;
        uint8_t cur[16];
        int same = eeprom_read(addr, cur, n) == 0;
        for (unsigned i = 0; same && i < n; i++) if (cur[i] != s[i]) same = 0;
        if (!same && write_page(addr, s, n)) return -1;
        s += n; addr = (uint16_t)(addr + n); len -= n;
    }
    return 0;
}
