/*
 * lcd_rt.c - TFT driver for the second DPC18 board (i.MX RT106x): ST7796S, 8080 bus, 16 bit.
 * Bafang drives this bus with FlexIO2; here it is bit-banged on the same pins as GPIO2 (board_rt.c):
 * D0..15 = GPIO2_00..15, WR = GPIO2_16 (latched on the rising edge), RD = GPIO2_17 (kept high),
 * RS = GPIO2_18 (low = command), CS = GPIO2_19 (low = selected), RESET = GPIO2_20.
 * The init sequence is Bafang's, read from its firmware (docs/RT_PORT.md). Everything above the bus layer is
 * src/lcd.c unchanged.
 */
#include "lcd.h"
#include "board.h"
#include "system.h"
#include "font5x7.h"

uint32_t g_lcd_id;

#define WR (1u << 16)
#define RS (1u << 18)
#define CS (1u << 19)
#define RST (1u << 20)

/* one bus cycle: data and WR low in one store (RD, RS, CS kept), then WR high. GPIO2 sits behind the
 * peripheral bus, so each store takes tens of ns: well above the panel's 15 ns low / 66 ns cycle. */
static uint32_t ctl = (1u << 17) | RS;                   /* RD high, RS = data, CS low while selected */
static inline void bus_write(uint16_t v) {
    GPIO2->DR = ctl | v;
    __asm volatile("dsb");
    GPIO2->DR_SET = WR;
    __asm volatile("dsb");
}

static void wr_cmd(uint8_t c) { ctl &= ~RS; bus_write(c); ctl |= RS; }
static void wr_data(uint8_t d) { bus_write(d); }
static inline void wr_pixel(uint16_t c) { bus_write(c); }
static void wr_cmd_data(uint8_t c, const uint8_t *d, int n) { wr_cmd(c); while (n--) wr_data(*d++); }

/* Bafang's ST7796S init for this panel */
static void lcd_init_sequence(void) {
    static const uint8_t e8[] = {0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33};
    static const uint8_t e0[] = {0x00, 0x13, 0x18, 0x04, 0x0F, 0x06, 0x3A, 0x56, 0x4D, 0x03, 0x0A, 0x06, 0x30, 0x3E, 0x0F};
    static const uint8_t e1[] = {0x00, 0x13, 0x18, 0x01, 0x11, 0x06, 0x38, 0x34, 0x4D, 0x06, 0x0D, 0x0B, 0x31, 0x37, 0x0F};
    uint8_t v;
    wr_cmd(0x11); delay_ms(120);                 /* sleep out */
    v = 0xC3; wr_cmd_data(0xF0, &v, 1);          /* command set control: enable part 1 */
    v = 0x96; wr_cmd_data(0xF0, &v, 1);          /* enable part 2 */
    v = LCD_MADCTL; wr_cmd_data(0x36, &v, 1);
    v = 0x55; wr_cmd_data(0x3A, &v, 1);          /* 16 bit/pixel */
    v = 0x01; wr_cmd_data(0xB4, &v, 1);          /* 1-dot inversion */
    v = 0xC6; wr_cmd_data(0xB7, &v, 1);          /* entry mode */
    wr_cmd_data(0xE8, e8, sizeof e8);            /* display output ctrl adjust */
    v = 0xA7; wr_cmd_data(0xC2, &v, 1);          /* power control 3 */
    v = 0x19; wr_cmd_data(0xC5, &v, 1);          /* VCOM */
    wr_cmd_data(0xE0, e0, sizeof e0);            /* gamma + */
    wr_cmd_data(0xE1, e1, sizeof e1);            /* gamma - */
    v = 0x3C; wr_cmd_data(0xF0, &v, 1);          /* command set off */
    v = 0x69; wr_cmd_data(0xF0, &v, 1);
    wr_cmd(LCD_INVERT ? 0x21 : 0x20);
    wr_cmd(0x29); delay_ms(20);                  /* display on */
}

static void set_window(int x0, int y0, int x1, int y1) {
    wr_cmd(0x2A); wr_data(x0 >> 8); wr_data(x0); wr_data(x1 >> 8); wr_data(x1);
    wr_cmd(0x2B); wr_data(y0 >> 8); wr_data(y0); wr_data(y1 >> 8); wr_data(y1);
    wr_cmd(0x2C);
}

void lcd_sleep(void) { wr_cmd(0x28); delay_ms(20); wr_cmd(0x10); delay_ms(120); }   /* display off, sleep in */

void lcd_init(void) {
    /* pins are set up by board_init(); reset pulse as Bafang: low 10 ms, high 120 ms */
    GPIO2->DR_CLR = RST; delay_ms(10);
    GPIO2->DR_SET = RST; delay_ms(120);
    ctl = (1u << 17) | RS | RST;                 /* CS low from here on: the panel is the only device on the bus */
    GPIO2->DR = ctl | WR;
    g_lcd_id = 0x7796;
    lcd_init_sequence();
    lcd_clear(C_BLACK);
}

void lcd_rle_mono(int x, int y, int w, int h, const uint8_t *rle, unsigned len, uint16_t fg, uint16_t bg) {
    set_window(x, y, x + w - 1, y + h - 1);
    int on = 0;
    uint32_t run = 0;
    for (unsigned i = 0; i < len; i++) {
        run += rle[i];
        if (rle[i] == 255) continue;             /* 255 = keep accumulating */
        uint16_t c = on ? fg : bg;
        while (run--) wr_pixel(c);
        run = 0; on = !on;
    }
}

/* streaming access for the font renderer */
void lcd_stream_begin(int x, int y, int w, int h) { set_window(x, y, x + w - 1, y + h - 1); }
void lcd_stream_pixel(uint16_t c) { wr_pixel(c); }
void lcd_stream_end(void) { }

void lcd_fill_rect(int x, int y, int w, int h, uint16_t color) {
    if (w <= 0 || h <= 0) return;
    set_window(x, y, x + w - 1, y + h - 1);
    for (uint32_t n = (uint32_t)w * (uint32_t)h; n; n--) wr_pixel(color);
}

void lcd_clear(uint16_t color) { lcd_fill_rect(0, 0, LCD_WIDTH, LCD_HEIGHT, color); }

static void lcd_char(int x, int y, char ch, int s, uint16_t fg, uint16_t bg) {
    if (ch >= 'a' && ch <= 'z') ch -= 32;
    if (ch < FONT_FIRST || ch > FONT_LAST) ch = ' ';
    const uint8_t *g = font5x7[ch - FONT_FIRST];
    set_window(x, y, x + 6 * s - 1, y + 8 * s - 1);
    for (int row = 0; row < 8 * s; row++) {
        int bit = row / s;
        for (int col = 0; col < 6 * s; col++) {
            int c = col / s;
            int on = (c < 5) && (bit < 7) && ((g[c] >> bit) & 1);
            wr_pixel(on ? fg : bg);
        }
    }
}

int lcd_text(int x, int y, const char *s, int scale, uint16_t fg, uint16_t bg) {
    while (*s) { lcd_char(x, y, *s++, scale, fg, bg); x += 6 * scale; }
    return x;
}
