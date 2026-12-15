/*
 * settings_rt.c - persistent settings of the RT build, in the board's 24C04 EEPROM (eeprom.c), not in flash:
 * the app runs from the same QSPI flash, and Bafang's updater owns the flash layout.
 *
 *   0x180 settings_t (with its CRC), up to 0x1EF
 *   0x1F0 odometer {odo, ~odo}, written with every save
 * Bytes below 0x180 are Bafang's (its settings, and the updater's boot flag at 0): never written here, except
 * the boot flag by enter_updater().
 *
 * The error log and the controller profile have no room in 512 bytes: they live in RAM (lost at power off).
 * They keep the flash-store interface (store_addr / settings_store_page / settings_program) the shared code uses.
 */
#include "settings.h"
#include "eeprom.h"
#include <string.h>
#include <stddef.h>

#define SET_EE     EE_OWN
#define ODO_EE     0x1F0u
#define SET_MAGIC  0x4C43443DUL
#define BLOCK_SIZE 0x400u

_Static_assert(sizeof(settings_t) <= ODO_EE - SET_EE, "settings_t no longer fits the EEPROM area");

settings_t g_set;
static uint8_t ram_store[4 * BLOCK_SIZE];

uint32_t store_addr(unsigned block) { return (uint32_t)ram_store + block * BLOCK_SIZE; }

static const settings_t defaults = {
    .magic = SET_MAGIC, .wheel_circ_mm = 2075, .max_speed = 25, .wheel_code = 0x18,
    .p1 = 46, .p2 = 1, .p3 = 1, .p4 = 0, .p5 = 12,
    .c1 = 2, .c2 = 0, .c4 = 0, .c5 = 10, .c12 = 4, .c13 = 0, .c14 = 1,
    .cells = 13, .assist = 1, .brightness = 100, .units = 0,
    .proto = PROTO_AUTO, .pas_levels = 5, .level_pct = {40, 55, 70, 85, 95}, .auto_off_min = 0,
    .walk_kmh_x10 = 60, .night_pct = 40, .lang = 0, .batt_ah_x10 = 140,
    .ts_gain = 27,
    .vbat_cal = 80250,   /* this board's divider: 1.5x the first board's (checked against a battery) */
    .odo_m = 0,
};

static uint32_t fnv(const void *v, unsigned n) {
    const uint8_t *p = (const uint8_t *)v;
    uint32_t h = 2166136261u;
    for (unsigned i = 0; i < n; i++) h = (h ^ p[i]) * 16777619u;
    return h;
}
static uint32_t calc_crc(const settings_t *s) { return fnv(s, offsetof(settings_t, crc)); }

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

void settings_program(uint32_t addr, const void *data, unsigned len) { memcpy((void *)addr, data, len); }

void settings_store_page(uint32_t addr, const void *data, unsigned len) {
    uint32_t base = addr - (addr - (uint32_t)ram_store) % BLOCK_SIZE;
    memset((void *)base, 0xFF, BLOCK_SIZE);
    if (len > BLOCK_SIZE) len = BLOCK_SIZE;
    if (len) memcpy((void *)base, data, len);
}

void settings_load(void) {
    memset(ram_store, 0xFF, sizeof ram_store);
    if (eeprom_read(SET_EE, &g_set, sizeof g_set) || g_set.magic != SET_MAGIC || g_set.crc != calc_crc(&g_set))
        g_set = defaults;
    if (g_set.walk_kmh_x10 < 5 || g_set.walk_kmh_x10 > 60) g_set.walk_kmh_x10 = 60;
    if (g_set.batt_ah_x10 < 10) g_set.batt_ah_x10 = 140;
    if (g_set.vbat_cal == 53500) g_set.vbat_cal = 80250;   /* old placeholder read 2/3 of the battery on this board */
    if (g_set.proto == PROTO_KT) g_set.proto = PROTO_AUTO;   /* CAN only (IONRISE or Bafang), no KT */
    uint32_t o[2];
    if (!eeprom_read(ODO_EE, o, sizeof o) && o[0] == ~o[1] && o[0] > g_set.odo_m) g_set.odo_m = o[0];
}

void settings_save(void) {
    uint32_t o[2] = { g_set.odo_m, ~g_set.odo_m };
    eeprom_write(ODO_EE, o, sizeof o);                  /* unchanged bytes are skipped */
    settings_t f, cmp = g_set;
    if (!eeprom_read(SET_EE, &f, sizeof f)) {
        cmp.odo_m = f.odo_m;
        cmp.crc = calc_crc(&cmp);
        if (!memcmp(&cmp, &f, sizeof f)) return;        /* only the odometer moved */
    }
    g_set.crc = calc_crc(&g_set);
    eeprom_write(SET_EE, &g_set, sizeof g_set);
}
