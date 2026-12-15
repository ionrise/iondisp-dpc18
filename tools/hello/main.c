/* hello: smallest application for testing the CAN bootloader. Shows its build tag and CAN counters,
 * answers the identity reads and BL_ENTER (src/candisp.c). Build: make hello */
#include "board.h"
#include "system.h"
#include "lcd.h"
#include "can.h"
#include "candisp.h"
#include "bootshare.h"

#ifndef FW_VER
#define FW_VER "hello"
#endif

extern uint32_t _app_end;
__attribute__((section(".app_header"), used))
const app_header_t app_header = { APP_MAGIC, (uint32_t)&_app_end, "hello " FW_VER };

static void hex8(char *p, uint32_t v) { for (int i = 7; i >= 0; i--, v >>= 4) p[i] = "0123456789ABCDEF"[v & 15]; p[8] = 0; }

int main(void) {
    clock_init_120mhz();
    board_init();
    systick_init();
    can_init(g_pclk1, 1);
    lcd_init();
    lcd_text(16, 24, "HELLO APP", 4, C_WHITE, C_BLACK);
    lcd_text(16, 72, app_header.ver, 2, C_CYAN, C_BLACK);
    lcd_text(16, 100, "120 MHZ, CAN IRQ", 2, C_GREY, C_BLACK);
    board_backlight(100);
    wdt_init();
    uint32_t t = 0;
    char s[12];
    for (;;) {
        wdt_kick();
        can_frame_t f;
        while (can_recv(&f)) candisp_frame(&f);
        candisp_poll(millis());
        if (g_boot_req) { board_backlight(0); BOOT_REQ = BOOT_REQ_MAGIC; system_reset(); }
        if (millis() - t >= 250) {
            t = millis();
            lcd_text(16, 160, "CAN RX", 2, C_GREY, C_BLACK); hex8(s, g_can_rx); lcd_text(130, 160, s, 2, C_WHITE, C_BLACK);
            lcd_text(16, 190, "CAN TX", 2, C_GREY, C_BLACK); hex8(s, g_can_tx); lcd_text(130, 190, s, 2, C_WHITE, C_BLACK);
            lcd_text(16, 220, "UPTIME", 2, C_GREY, C_BLACK); hex8(s, millis() / 1000); lcd_text(130, 220, s, 2, C_WHITE, C_BLACK);
            int k[3] = { !pin_read(PIN_BTN_L1), !pin_read(PIN_BTN_L2), !pin_read(PIN_BTN_L3) };
            const char *nm[3] = { "L1", "L2", "L3" };
            for (int i = 0; i < 3; i++) lcd_text(16 + i * 100, 280, nm[i], 4, k[i] ? C_BLACK : C_WHITE, k[i] ? C_YELLOW : C_DIM);
        }
    }
}
