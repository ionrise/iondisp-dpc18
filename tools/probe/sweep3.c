/* DPC18 TFT sweep (RAM program): every combination of RS pin x RS polarity x bus width draws its own number
 * (1..48) over the whole screen, white digits on black. Whichever combination gets data through leaves its number.
 * Control base: all candidate control pins high (as in raw.c), PC5 high, PC6 and PC8 low throughout, WR = PA0.
 * Start: one SW reset / sleep out / display on with the known-working command method (PC6+PC8 low, PC5 high).
 * Pixels are only 0x0000 / 0xFFFF, so a write misread as a command is a NOP or 0xFF: nothing that blanks the screen. */
#include <stdint.h>

#define REG(a)      (*(volatile uint32_t *)(a))
#define GPIO(p)     (0x40020000u + 0x400u * (p))
#define MODER(p)    REG(GPIO(p) + 0x00)
#define OSPEEDR(p)  REG(GPIO(p) + 0x08)
#define PUPDR(p)    REG(GPIO(p) + 0x0C)
#define ODR(p)      REG(GPIO(p) + 0x14)
#define BSRR(p)     REG(GPIO(p) + 0x18)
#define RCC_AHB1ENR REG(0x40023830)
enum { A = 0, B = 1, C = 2, D = 3, H = 7 };

struct res_s { uint32_t magic, done, combo, phase; };
__attribute__((section(".res"))) volatile struct res_s res;

static void ms(uint32_t n) { while (n--) for (volatile int k = 0; k < 2000; k++) ; }
static void outp(int port, int n) { MODER(port) = (MODER(port) & ~(3u << 2*n)) | (1u << 2*n); }
static inline void hi(int p, int n) { BSRR(p) = 1u << n; }
static inline void lo(int p, int n) { BSRR(p) = 1u << (n + 16); }
static int WRP = 6, RSP = 8;                 /* strobe and RS pins on port C */
static inline void wr(uint16_t v)
{
    ODR(B) = v;
    for (volatile int k = 0; k < 2; k++) ;
    BSRR(C) = 1u << (WRP + 16);               /* strobe low */
    for (volatile int k = 0; k < 2; k++) ;
    BSRR(C) = 1u << WRP;                      /* strobe high: latch */
    for (volatile int k = 0; k < 2; k++) ;
}
static void cmd(uint8_t c) { lo(C, RSP); wr(c); hi(C, RSP); }
static void dat(uint16_t d) { wr(d); }

static const uint8_t font[10][7] = {          /* 5x7, bit 4 = leftmost column */
    {0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}, {0x04,0x0C,0x04,0x04,0x04,0x04,0x0E},
    {0x0E,0x11,0x01,0x02,0x04,0x08,0x1F}, {0x1F,0x02,0x04,0x02,0x01,0x11,0x0E},
    {0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}, {0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E},
    {0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}, {0x1F,0x01,0x02,0x04,0x08,0x08,0x08},
    {0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}, {0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C},
};
#define SC 8                                  /* scale: digit = 40 x 56 px, band = 64 rows */
static int pix(uint32_t num, uint32_t x, uint32_t y)
{
    uint32_t row = (y % 64); if (row < 4 || row >= 60) return 0;
    row = (row - 4) / SC;
    uint32_t d1 = num / 10, d0 = num % 10;
    /* two digits at x = 20 and x = 72, repeated every 140 px across the width */
    uint32_t cx = x % 140, col, dig;
    if (cx >= 20 && cx < 60) { col = (cx - 20) / SC; dig = d1; }
    else if (cx >= 72 && cx < 112) { col = (cx - 72) / SC; dig = d0; }
    else return 0;
    return (font[dig][row] >> (4 - col)) & 1;
}


void probe_main(void)
{
    res.magic = 0x5EE3; res.done = 0;
    RCC_AHB1ENR |= 0x8F;
    hi(A, 7); outp(A, 7);
    hi(C, 5); outp(C, 5);
    static const uint8_t pa[] = {1,2,3,6,8,9,10,15}, pc[] = {7,9,10,11,12,13};
    for (unsigned i = 0; i < sizeof pa; i++) { hi(A, pa[i]); outp(A, pa[i]); }
    for (unsigned i = 0; i < sizeof pc; i++) { hi(C, pc[i]); outp(C, pc[i]); }
    hi(D, 2); outp(D, 2);
    hi(C, 6); outp(C, 6); hi(C, 8); outp(C, 8); outp(A, 0);
    MODER(B) = 0x55555555u; OSPEEDR(B) = 0x55555555u; PUPDR(B) = 0;
    for (uint32_t k = 0; k < 4; k++) {
        uint32_t num = k + 1;
        WRP = (k & 1) ? 8 : 6; RSP = (k & 1) ? 6 : 8;
        if (k < 2) hi(A, 0); else lo(A, 0);
        hi(C, 6); hi(C, 8);
        res.combo = num; res.phase = 2;
        cmd(0x01); ms(150); cmd(0x11); ms(150);
        cmd(0x3A); dat(0x55); cmd(0x36); dat(0x48); cmd(0x20); cmd(0x13); cmd(0x29); ms(20);
        cmd(0x2A); dat(0); dat(0); dat(0x01); dat(0x3F);
        cmd(0x2B); dat(0); dat(0); dat(0x01); dat(0xDF);
        cmd(0x2C);
        for (uint32_t y = 0; y < 480; y++)
            for (uint32_t x = 0; x < 320; x++) dat(pix(num, x, y) ? 0xFFFF : 0x0000);
        ms(3000);
    }
    res.phase = 3; res.done = 1;
    for (;;) ;
}

__attribute__((naked, section(".entry"))) void entry(void)
{
    __asm volatile("ldr sp, =_estack\n bl probe_main\n b .");
}
