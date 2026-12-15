/*
 * boot.c - CAN bootloader for the Bafang DPC18 (STM32F205), sector 0 (16 KB) at 0x08000000.
 *
 * Updates the application over the display's CAN bus with the BESST cable (tools/can_flash.py; protocol in
 * src/bootshare.h). Never writes below APP_START, so it can't damage itself or the settings sectors.
 * Runs on the 16 MHz HSI (no PLL): nothing here needs speed, and it is the clock the chip resets to.
 */
#include <string.h>
#include "board.h"
#include "system.h"
#include "lcd.h"
#include "can.h"
#include "bootshare.h"

#define IDLE_EXIT_MS  120000u     /* nothing from the PC for 2 min: back to a valid application */

/* ---------------- CRC ---------------- */
static uint32_t crc_tab[256];

static void crc32_init(void) {
    for (uint32_t i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = (c & 1u) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        crc_tab[i] = c;
    }
}

static uint32_t crc32(const uint8_t *p, uint32_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) c = crc_tab[(c ^ *p++) & 0xFFu] ^ (c >> 8);
    return ~c;
}

static uint16_t crc16(const uint8_t *p, unsigned n) {
    uint16_t c = 0xFFFFu;
    while (n--) {
        c ^= (uint16_t)(*p++ << 8);
        for (int k = 0; k < 8; k++) c = (c & 0x8000u) ? (uint16_t)((c << 1) ^ 0x1021u) : (uint16_t)(c << 1);
    }
    return c;
}

/* valid header, sane vectors and a matching CRC-32 trailer */
static int app_valid(uint32_t *crc_out) {
    const app_header_t *h = APP_HEADER;
    const uint32_t *v = (const uint32_t *)APP_START;
    if (crc_out) *crc_out = 0;
    if (h->magic != APP_MAGIC) return 0;
    if (h->end < APP_START + APP_HDR_OFF + sizeof *h || h->end > APP_START + APP_MAX - 4u || (h->end & 3u)) return 0;
    if ((v[0] & 0xFFF00000u) != 0x20000000u || v[1] < APP_START || v[1] >= h->end) return 0;
    uint32_t c = crc32((const uint8_t *)APP_START, h->end - APP_START);
    if (crc_out) *crc_out = c;
    return c == *(const uint32_t *)h->end;
}

static void start_app(void) {
    /* hand over a clean chip: no interrupts, no SysTick, CAN reset */
    irq_disable();
    SYST_CSR = 0;
    for (int i = 0; i < 3; i++) { NVIC_ICER(i) = 0xFFFFFFFFu; NVIC_ICPR(i) = 0xFFFFFFFFu; }
    RCC_APB1RSTR |= 1u << 25; RCC_APB1RSTR &= ~(1u << 25);
    const uint32_t *v = (const uint32_t *)APP_START;
    SCB_VTOR = APP_START;
    irq_enable();
    __asm volatile("msr msp, %0\n\tbx %1" :: "r"(v[0]), "r"(v[1]));
    for (;;) {}
}

/* ---------------- flash ---------------- */
static void flash_unlock(void) { FLASH_KEYR = FLASH_KEY1; FLASH_KEYR = FLASH_KEY2; }
static void flash_lock(void) { FLASH_CR = FLASH_CR_LOCK; }

/* Runs from RAM with interrupts off: the CPU can't fetch from flash while a sector erases (up to ~4 s for
 * 128 KB), and the application's watchdog (2 s) may be running, so the wait loop keeps kicking it. */
__attribute__((section(".ramfunc"), noinline, long_call))
static uint32_t erase_sector_ram(uint32_t snb) {
    FLASH_SR = FLASH_SR_ERR;
    FLASH_CR = FLASH_CR_PSIZE32 | FLASH_CR_SER | (snb << 3);
    FLASH_CR |= FLASH_CR_STRT;
    while (FLASH_SR & FLASH_SR_BSY) IWDG_KR = 0xAAAAu;
    uint32_t sr = FLASH_SR;
    FLASH_CR = 0;
    return sr & FLASH_SR_ERR;
}

static int erase_app(uint32_t len) {
    int bad = 0;
    irq_disable();
    flash_unlock();
    if (len > 0) bad |= erase_sector_ram(4) != 0;                      /* 0x08010000, 64 KB */
    if (len > 64u * 1024u && !bad) bad |= erase_sector_ram(5) != 0;    /* 0x08020000, 128 KB */
    flash_lock();
    irq_enable();
    return bad;
}

static int program(uint32_t a, const uint8_t *src, unsigned n) {
    int bad = 0;
    flash_unlock();
    FLASH_SR = FLASH_SR_ERR;
    FLASH_CR = FLASH_CR_PSIZE32 | FLASH_CR_PG;
    for (unsigned i = 0; i < n && !bad; i += 4) {
        uint32_t w;
        memcpy(&w, src + i, 4);
        *(volatile uint32_t *)(a + i) = w;
        while (FLASH_SR & FLASH_SR_BSY) {}
        bad = (FLASH_SR & FLASH_SR_ERR) != 0;
    }
    FLASH_CR = 0;
    flash_lock();
    return bad;
}

/* ---------------- screen (portrait 320 x 480) ---------------- */
static void text_c(int y, const char *s, int scale, uint16_t fg) {
    int w = (int)strlen(s) * 6 * scale - scale;
    lcd_fill_rect(0, y, LCD_WIDTH, 8 * scale, C_BLACK);
    lcd_text((LCD_WIDTH - w) / 2, y, s, scale, fg, C_BLACK);
}
static void status(const char *s, uint16_t fg) { text_c(250, s, 2, fg); }

static uint32_t bar_total, bar_done;
static void bar(void) {
    const int x = 20, y = 300, w = 280, h = 22;
    int f = bar_total ? (int)((uint64_t)w * (bar_done > bar_total ? bar_total : bar_done) / bar_total) : 0;
    lcd_fill_rect(x, y, f, h, C_CYAN);
    lcd_fill_rect(x + f, y, w - f, h, C_DIM);
}

static void screen(int ok) {
    lcd_clear(C_BLACK);
    text_c(80, "IONDISP", 6, C_CYAN);
    text_c(160, "FIRMWARE UPDATE", 2, C_WHITE);
    status(ok ? "WAITING FOR PC" : "NO FIRMWARE", ok ? C_WHITE : C_YELLOW);
    bar();
    text_c(360, "BESST CABLE, CAN", 2, C_GREY);
    char s[40] = "BOOT 1";
    if (ok) { strcat(s, "  FW "); strncat(s, APP_HEADER->ver, 14); }
    text_c(420, s, 2, C_GREY);
}

/* ---------------- CAN ---------------- */
static void reply(uint16_t cmd, const uint8_t *d, uint8_t n) {
    for (uint32_t t0 = millis(); !can_send(BL_CANID(BL_NODE_DISP, BL_NODE_PC, OP_RESP, cmd), d, n);)
        if (millis() - t0 > 50u) return;
}
static void reply_st(uint16_t cmd, uint8_t st) { reply(cmd, &st, 1); }

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static void wr32(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24); }

/* a frame from the PC to us, written (op 0) */
static int for_us(const can_frame_t *f) {
    return f->ext && CANID_SRC(f->id) == BL_NODE_PC && CANID_DST(f->id) == BL_NODE_DISP && CANID_OP(f->id) == OP_WRITE;
}

/* ---------------- main ---------------- */
static uint8_t blk[BL_BLOCK_SIZE];
static uint32_t blk_off = 0xFFFFFFFFu, blk_mask;

int main(void) {
    uint32_t req = BOOT_REQ;
    BOOT_REQ = 0;
    wdt_kick();                                         /* the application's watchdog may be running */
    board_init();
    for (volatile int i = 0; i < 2000; i++) {}
    int keys = !pin_read(PIN_BTN_L1) && !pin_read(PIN_BTN_L3);   /* L1 + L3 held at power-on */

    crc32_init();
    int ok = app_valid(0);
    systick_init();
    can_init(g_pclk1, 1);

    int stay = !ok || req == BOOT_REQ_MAGIC || keys;
    can_frame_t f;
    /* a PC that keeps asking BL_INFO during a reset keeps us here, so a broken application can be replaced */
    for (uint32_t t0 = millis(); !stay && millis() - t0 < BOOT_LISTEN_MS;)
        if (can_recv(&f) && for_us(&f) && CANID_CMD(f.id) == BL_INFO) stay = 1;
    if (!stay) start_app();

    lcd_init();
    screen(ok);
    board_backlight(100);

    uint32_t t_rx = millis();
    int got_info = stay && req != BOOT_REQ_MAGIC && !keys && ok;    /* the listen window caught a BL_INFO */
    for (;;) {
        wdt_kick();
        uint32_t now = millis();
        if (ok && now - t_rx > IDLE_EXIT_MS) system_reset();
        if (got_info) { got_info = 0; f.id = BL_CANID(BL_NODE_PC, BL_NODE_DISP, OP_WRITE, BL_INFO); f.len = 0; f.ext = 1; }
        else if (!can_recv(&f)) continue;
        if (!for_us(&f)) continue;
        t_rx = now;
        uint16_t cmd = (uint16_t)CANID_CMD(f.id);
        const uint8_t *p = f.data;
        uint8_t out[8];

        if (cmd >= BL_DATA && cmd < BL_DATA + BL_BLOCK_SIZE / 8u) {
            unsigned i = cmd - BL_DATA;
            if (blk_off != 0xFFFFFFFFu && f.len == 8) { memcpy(blk + 8 * i, p, 8); blk_mask |= 1u << i; }
            continue;
        }
        switch (cmd) {
        case BL_ENTER:
            reply_st(cmd, ST_OK);
            break;
        case BL_INFO:
            memset(out, 0, sizeof out);
            out[0] = ST_OK; out[1] = BOOT_VERSION; out[2] = (uint8_t)app_valid(0);
            wr32(out + 4, APP_MAX);
            reply(cmd, out, 8);
            status("CONNECTED", C_GREEN);
            break;
        case BL_VER: {
            unsigned off = f.len ? p[0] : 0;
            memset(out, 0, sizeof out);
            out[0] = ST_OK;
            if (app_valid(0) && off < sizeof APP_HEADER->ver) memcpy(out + 1, APP_HEADER->ver + off,
                                                                    sizeof APP_HEADER->ver - off < 7 ? sizeof APP_HEADER->ver - off : 7);
            reply(cmd, out, 8);
            break;
        }
        case BL_ERASE: {
            uint32_t n = f.len >= 4 ? rd32(p) : 0;
            if (n == 0 || n > APP_MAX) { reply_st(cmd, ST_BAD_ARG); break; }
            status("ERASING", C_YELLOW);
            ok = 0;
            int bad = erase_app(n);
            bar_total = n; bar_done = 0; bar();
            reply_st(cmd, bad ? ST_FLASH : ST_OK);
            status(bad ? "ERASE FAILED" : "WRITING", bad ? C_RED : C_WHITE);
            break;
        }
        case BL_BLOCK: {
            uint32_t off = f.len >= 4 ? rd32(p) : 0xFFFFFFFFu;
            if (off % BL_BLOCK_SIZE || off >= APP_MAX) { blk_off = 0xFFFFFFFFu; reply_st(cmd, ST_BAD_ARG); break; }
            blk_off = off; blk_mask = 0;
            reply_st(cmd, ST_OK);
            break;
        }
        case BL_COMMIT: {
            uint8_t st = ST_OK;
            memset(out, 0, sizeof out);
            if (blk_off == 0xFFFFFFFFu || f.len < 2) st = ST_BAD_ARG;
            else if (blk_mask != 0xFFFFFFFFu) { st = ST_MISSING; wr32(out + 1, ~blk_mask); }
            else if (crc16(blk, BL_BLOCK_SIZE) != (uint16_t)(p[0] | p[1] << 8)) st = ST_CRC;
            else {
                uint8_t *dst = (uint8_t *)(APP_START + blk_off);
                if (memcmp(dst, blk, BL_BLOCK_SIZE)) {      /* the same block again (lost answer): already done */
                    for (unsigned i = 0; i < BL_BLOCK_SIZE; i++) if (dst[i] != 0xFF) { st = ST_FLASH; break; }
                    if (st == ST_OK && program(APP_START + blk_off, blk, BL_BLOCK_SIZE)) st = ST_FLASH;
                    if (st == ST_OK && memcmp(dst, blk, BL_BLOCK_SIZE)) st = ST_VERIFY;
                }
            }
            out[0] = st;
            reply(cmd, out, st == ST_MISSING ? 5 : 1);
            if (st == ST_OK) {
                uint32_t done = blk_off + BL_BLOCK_SIZE;
                blk_off = 0xFFFFFFFFu;
                if (bar_total && done > bar_done) {            /* redraw the bar in ~50 steps */
                    uint32_t step = bar_total / 50u + 1u, old = bar_done / step;
                    bar_done = done;
                    if (bar_done / step != old) bar();
                }
            } else if (st == ST_FLASH || st == ST_VERIFY) status("WRITE FAILED", C_RED);
            break;
        }
        case BL_CHECK: {
            uint32_t crc;
            ok = app_valid(&crc);
            memset(out, 0, sizeof out);
            out[0] = ST_OK; out[1] = (uint8_t)ok; wr32(out + 4, crc);
            reply(cmd, out, 8);
            if (ok) { bar_done = bar_total; bar(); status("CHECKED", C_GREEN); }
            else status("CHECK FAILED", C_RED);
            break;
        }
        case BL_RUN:
            reply_st(cmd, ST_OK);
            for (uint32_t t0 = millis(); !can_tx_idle() && millis() - t0 < 50u;) {}
            status("DONE - STARTING", C_GREEN);
            delay_ms(300);
            system_reset();
            break;
        default:
            reply_st(cmd, ST_BAD_CMD);
            break;
        }
    }
}
