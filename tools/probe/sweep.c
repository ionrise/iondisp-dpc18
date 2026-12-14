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
static inline void wr(uint16_t v)
{
    ODR(B) = v;
    BSRR(A) = 1u << 16;                       /* WR low */
    for (volatile int k = 0; k < 2; k++) ;
    BSRR(A) = 1u << 0;                        /* WR high */
}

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

struct pin { uint8_t port, n; };
static const struct pin rs_c[12] = { {C,5},{C,6},{C,8},{A,4},{A,5},{C,14},{C,15},{H,0},{H,1},{A,6},{C,0},{C,1} };

void probe_main(void)
{
    res.magic = 0x5EE9; res.done = 0;
    RCC_AHB1ENR |= 0x8F;                      /* GPIOA..D, GPIOH */
    hi(A, 7); outp(A, 7);                     /* backlight */
    hi(C, 5); outp(C, 5);
    static const uint8_t pa[] = {0,1,2,3,6,8,9,10,15}, pc[] = {7,9,10,11,12,13};
    for (unsigned i = 0; i < sizeof pa; i++) { hi(A, pa[i]); outp(A, pa[i]); }
    for (unsigned i = 0; i < sizeof pc; i++) { hi(C, pc[i]); outp(C, pc[i]); }
    hi(D, 2); outp(D, 2);
    lo(C, 6); outp(C, 6); lo(C, 8); outp(C, 8);
    MODER(B) = 0x55555555u; OSPEEDR(B) = 0x55555555u; PUPDR(B) = 0;

    /* known-working command path: PC6 + PC8 low, PC5 high */
    res.phase = 1;
    wr(0x01); ms(150); wr(0x11); ms(150); wr(0x13); wr(0x20); wr(0x29); ms(20);

    for (uint32_t k = 0; k < 48; k++) {
        uint32_t num = k + 1, ri = k / 4, inv = (k >> 1) & 1, bus8 = k & 1;
        struct pin p = rs_c[ri];
        res.combo = num; res.phase = 2;
        /* restore base levels, then take over the RS candidate */
        hi(C, 5); lo(C, 6); lo(C, 8); hi(A, 6);
        outp(p.port, p.n);
        #define CMD()  do { if (inv) hi(p.port, p.n); else lo(p.port, p.n); } while (0)
        #define DAT()  do { if (inv) lo(p.port, p.n); else hi(p.port, p.n); } while (0)
        CMD(); wr(0x3A); DAT(); wr(0x55);
        CMD(); wr(0x2C); DAT();
        for (uint32_t y = 0; y < 480; y++)
            for (uint32_t x = 0; x < 320; x++) {
                uint16_t c = pix(num, x, y) ? 0xFFFF : 0x0000;
                if (bus8) { wr(c & 0xFF); wr(c & 0xFF); } else wr(c);
            }
        /* release a non-base candidate back to input so it can't disturb the next combo */
        if (!(p.port == C && (p.n == 5 || p.n == 6 || p.n == 8)) && !(p.port == A && p.n == 6))
            MODER(p.port) &= ~(3u << 2 * p.n);
        ms(300);
    }
    res.phase = 3; res.done = 1;
    for (;;) ;
}

__attribute__((naked, section(".entry"))) void entry(void)
{
    __asm volatile("ldr sp, =_estack\n bl probe_main\n b .");
}
