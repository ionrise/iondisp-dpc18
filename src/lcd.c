/*
 * TFT driver for the DPC18: MIPI-DBI type B (8080) bus, bit-banged on GPIO.
 * Ported from iondisp src/lcd.c (vendored from iondisp a61fe5a). DPC18 differences:
 *  - the write strobe is PC6 (latch on the rising edge) and RS/DC is PC8; no CS and no RD line on the MCU,
 *    so the controller ID cannot be read and there is no per-transfer chip select;
 *  - 16-bit RGB565 pixels on PB0..PB15, one write per pixel;
 *  - the controller is still unknown, so the init is the minimal standard DCS set that was verified to draw
 *    with correct colours. Replace lcd_init_sequence() with the vendor init once the controller is known.
 * Everything above the bus layer (windows, fills, text, RLE images) is unchanged from iondisp.
 */
#include "lcd.h"
#include "board.h"
#include "font5x7.h"

uint32_t g_lcd_id;

static inline void bus_write(uint16_t v) {
    LCD_DATA_PORT->ODR = v;
    pin_clr(PIN_LCD_WR);
    __asm volatile("nop\n nop\n nop\n nop");     /* >= 15 ns low and a >= 66 ns cycle at 120 MHz */
    pin_set(PIN_LCD_WR);                         /* panel latches here */
    __asm volatile("nop\n nop");
}

static void wr_cmd(uint8_t c) { pin_clr(PIN_LCD_DC); bus_write(c); pin_set(PIN_LCD_DC); }
static void wr_data(uint8_t d) { bus_write(d); }
static inline void wr_pixel(uint16_t c) { bus_write(c); }

static void wr_cmd_data(uint8_t c, const uint8_t *d, int n) { wr_cmd(c); while (n--) wr_data(*d++); }

/* Minimal standard DCS init, verified on the DPC18 with an LCD8-type panel. */
static void lcd_init_sequence(void) {
    uint8_t v;
    wr_cmd(0x01); delay_ms(150);                 /* software reset */
    wr_cmd(0x11); delay_ms(150);                 /* sleep out */
    v = 0x55; wr_cmd_data(0x3A, &v, 1);          /* 16 bit/pixel */
    v = LCD_MADCTL; wr_cmd_data(0x36, &v, 1);
    wr_cmd(LCD_INVERT ? 0x21 : 0x20);
    wr_cmd(0x13);                                /* normal display mode */
    wr_cmd(0x29); delay_ms(20);                  /* display on */
}

static void set_window(int x0, int y0, int x1, int y1) {
    wr_cmd(0x2A); wr_data(x0 >> 8); wr_data(x0); wr_data(x1 >> 8); wr_data(x1);
    wr_cmd(0x2B); wr_data(y0 >> 8); wr_data(y0); wr_data(y1 >> 8); wr_data(y1);
    wr_cmd(0x2C);
}

void lcd_sleep(void) { wr_cmd(0x28); delay_ms(20); wr_cmd(0x10); delay_ms(120); }   /* display off, sleep in */

void lcd_init(void) {
    RCC_AHB1ENR |= (1u << 1) | (1u << 2);        /* GPIOB, GPIOC */
    pin_set(PIN_LCD_WR); pin_set(PIN_LCD_DC);
    pin_mode(PIN_LCD_WR, GPIO_OUT); pin_mode(PIN_LCD_DC, GPIO_OUT);
    pin_speed_fast(PIN_LCD_WR); pin_speed_fast(PIN_LCD_DC);
    LCD_DATA_PORT->MODER = 0x55555555u;          /* PB0..PB15 outputs (PB3/PB4 leave their JTAG function) */
    LCD_DATA_PORT->OSPEEDR = 0xAAAAAAAAu;
    LCD_DATA_PORT->PUPDR = 0;
    g_lcd_id = 0;                                /* not readable: no RD line */
    lcd_init_sequence();
    lcd_clear(C_BLACK);                          /* backlight is switched on by the caller */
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
