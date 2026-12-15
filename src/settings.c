/*
 * Persistent storage for the DPC18 (STM32F205, 16 KB flash sectors).
 *
 * The 4 KB store has four 1 KB blocks: error log (errlog.c), controller profile (ionlink), settings, odometer
 * journal (128 append-only entries {odo, ~odo}). Two copies live in sectors 1 (0x08004000) and 2 (0x08008000);
 * the one with the higher generation word (at +0x3FF8, {gen, ~gen}) is active.
 *  - Appending to erased flash (journal, error log) programs the active copy in place.
 *  - Replacing a block copies the active 4 KB to RAM, changes the block, erases the OTHER sector, writes the
 *    copy and only then its generation word: a power cut at any point leaves the old copy active.
 * Sector 3 (0x0800C000) is spare. The bootloader never touches sectors 1-3.
 */
#include "settings.h"
#include "stm32f2.h"
#include <string.h>
#include <stddef.h>

#define SECT_A     0x08004000UL
#define SECT_B     0x08008000UL
#define GEN_OFF    0x3FF8u
#define STORE_SIZE 0x1000u
#define BLOCK_SIZE 0x400u
#define SET_ADDR   store_addr(STORE_SETTINGS)
#define ODO_ADDR   store_addr(STORE_ODO)
#define ODO_SLOTS  128u
#define SET_MAGIC  0x4C43443CUL  /* bump when defaults/layout change */

settings_t g_set;

static uint32_t gen_of(uint32_t base) {
    const volatile uint32_t *g = (const volatile uint32_t *)(base + GEN_OFF);
    return g[0] == ~g[1] ? g[0] : 0;
}
static uint32_t active_base(void) { return gen_of(SECT_B) > gen_of(SECT_A) ? SECT_B : SECT_A; }

uint32_t store_addr(unsigned block) { return active_base() + block * BLOCK_SIZE; }

static const settings_t defaults = {
    .magic = SET_MAGIC, .wheel_circ_mm = 2075, .max_speed = 25, .wheel_code = 0x18,
    .p1 = 46, .p2 = 1, .p3 = 1, .p4 = 0, .p5 = 12,
    .c1 = 2, .c2 = 0, .c4 = 0, .c5 = 10, .c12 = 4, .c13 = 0, .c14 = 1,
    .cells = 13, .assist = 1, .brightness = 100, .units = 0,
    .proto = PROTO_AUTO, .pas_levels = 5, .level_pct = {40, 55, 70, 85, 95}, .auto_off_min = 0,   /* 0 = stays on (development) */
    .walk_kmh_x10 = 60, .night_pct = 40, .lang = 0, .batt_ah_x10 = 140,
    .ts_gain = 27,       /* ~27 mNm per 12-bit count: a typical 0.75..3.3 V sensor over ~90 Nm, calibrate */
    .vbat_cal = 53500,   /* PA5 divider ~16.2:1 (2.19 V at 35.5 V) x 3.3 V; calibrate in the menu */
    .odo_m = 0,
};

static uint32_t fnv(const void *v, unsigned n) {
    const uint8_t *p = (const uint8_t *)v;
    uint32_t h = 2166136261u;                     /* FNV-1a */
    for (unsigned i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}
static uint32_t calc_crc(const settings_t *s) { return fnv(s, offsetof(settings_t, crc)); }

/* ---- flash primitives: byte programming, interrupts off while the flash is busy ---- */
static void flash_wait(void) { while (FLASH_SR & FLASH_SR_BSY) {} FLASH_SR = FLASH_SR_ERR | 1u; }
static void flash_unlock(void) { irq_disable(); FLASH_KEYR = FLASH_KEY1; FLASH_KEYR = FLASH_KEY2; flash_wait(); }
static void flash_lock(void) { FLASH_CR = FLASH_CR_LOCK; irq_enable(); }
static void sector_erase(uint32_t base) {
    uint32_t snb = base == SECT_A ? 1u : 2u;
    FLASH_CR = FLASH_CR_SER | (snb << 3) | FLASH_CR_PSIZE32;
    FLASH_CR |= FLASH_CR_STRT;
    IWDG_KR = 0xAAAAu;
    flash_wait();
    IWDG_KR = 0xAAAAu;
    FLASH_CR = 0;
}
static void program(uint32_t a, const void *src, unsigned bytes) {
    const uint8_t *s = (const uint8_t *)src;
    FLASH_CR = FLASH_CR_PG;                       /* PSIZE x8 */
    for (unsigned i = 0; i < bytes; i++) {
        if (*(const volatile uint8_t *)(a + i) != s[i]) { *(volatile uint8_t *)(a + i) = s[i]; flash_wait(); }
    }
    FLASH_CR = 0;
}

/* replace block 'blk' of the store with data (rest of the block erased), in the other sector */
static uint8_t copy[STORE_SIZE];
static void store_replace(unsigned blk, const void *data, unsigned len) {
    uint32_t from = active_base(), to = from == SECT_A ? SECT_B : SECT_A, gen = gen_of(from) + 1u;
    if (len > BLOCK_SIZE) len = BLOCK_SIZE;
    memcpy(copy, (const void *)from, STORE_SIZE);
    memset(copy + blk * BLOCK_SIZE, 0xFF, BLOCK_SIZE);
    if (len) memcpy(copy + blk * BLOCK_SIZE, data, len);
    uint32_t g[2] = { gen, ~gen };
    flash_unlock();
    sector_erase(to);
    program(to, copy, STORE_SIZE);
    program(to + GEN_OFF, g, sizeof g);
    flash_lock();
}

/* ---- odometer journal ---- */
static const volatile uint32_t *slot(unsigned i) { return (const volatile uint32_t *)(ODO_ADDR + i * 8u); }

static int journal_last(uint32_t *odo) {          /* returns index of last valid entry or -1 */
    int last = -1;
    for (unsigned i = 0; i < ODO_SLOTS; i++) {
        uint32_t v = slot(i)[0], c = slot(i)[1];
        if (v == 0xFFFFFFFFu && c == 0xFFFFFFFFu) break;
        if (v == ~c) { last = (int)i; *odo = v; }
    }
    return last;
}

static void journal_write(uint32_t odo) {
    uint32_t cur;
    int last = journal_last(&cur);
    if (last >= 0 && cur == odo) return;
    unsigned next = (unsigned)(last + 1);
    while (next < ODO_SLOTS && slot(next)[0] != 0xFFFFFFFFu) next++;   /* skip torn entries */
    uint32_t e[2] = { odo, ~odo };
    if (next >= ODO_SLOTS) { store_replace(STORE_ODO, e, sizeof e); return; }   /* full: start a fresh block */
    flash_unlock();
    program(ODO_ADDR + next * 8u, e, sizeof e);
    flash_lock();
}

/* PAS level defaults (KingMeter KM5S manual, Appendix 3; 4/6/8 levels interpolated) */
static const uint8_t level_table[7][9] = {
    {47, 72, 92}, {42, 60, 78, 94}, {40, 55, 70, 85, 95}, {37, 50, 63, 76, 88, 96},
    {35, 46, 57, 68, 79, 90, 97}, {30, 40, 50, 60, 70, 80, 90, 97}, {25, 34, 43, 52, 61, 70, 79, 88, 96},
};
void settings_default_levels(void) {
    uint8_t n = g_set.pas_levels;
    if (n < 3 || n > 9) n = g_set.pas_levels = 5;
    memcpy(g_set.level_pct, level_table[n - 3], 9);
}

void settings_reset_display(void) {
    uint32_t odo = g_set.odo_m;
    g_set = defaults;
    g_set.odo_m = odo;
}

void settings_program(uint32_t addr, const void *data, unsigned len) {
    flash_unlock();
    program(addr, data, len);
    flash_lock();
}

void settings_store_page(uint32_t addr, const void *data, unsigned len) {
    store_replace((addr - active_base()) / BLOCK_SIZE, data, len);
}

void settings_load(void) {
    memcpy(&g_set, (const void *)SET_ADDR, sizeof g_set);
    if (g_set.magic != SET_MAGIC || g_set.crc != calc_crc(&g_set)) {
        g_set = defaults;
    }
    if (g_set.walk_kmh_x10 < 5 || g_set.walk_kmh_x10 > 60) g_set.walk_kmh_x10 = 60;
    if (g_set.batt_ah_x10 < 10) g_set.batt_ah_x10 = 140;
    if (g_set.proto == PROTO_KT) g_set.proto = PROTO_AUTO;   /* DPC18: CAN only (IONRISE or Bafang), no KT */
    uint32_t j;
    if (journal_last(&j) >= 0 && j > g_set.odo_m) g_set.odo_m = j;
}

void settings_save(void) {
    journal_write(g_set.odo_m);

    /* rewrite the settings page only if something other than the odometer changed */
    settings_t f, cmp = g_set;
    memcpy(&f, (const void *)SET_ADDR, sizeof f);
    cmp.odo_m = f.odo_m;
    cmp.crc = calc_crc(&cmp);
    if (memcmp(&cmp, &f, sizeof f) == 0) return;

    g_set.crc = calc_crc(&g_set);
    store_replace(STORE_SETTINGS, &g_set, sizeof g_set);
}
