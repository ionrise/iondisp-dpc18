/* DPC18 TFT check with the found pins: data PB0-15, WR PA0, RS PC6, CS PC8 (all active low; RS low = command).
 * Generic MIPI-DCS init (soft reset, sleep out, 16 bpp, display on), then three bands: red, green, blue
 * over 320x480 memory rows 0-159, 160-319, 320-479. Backlight PA7 and PC5 high; the other candidates stay high. */
#include <stdint.h>

#define REG(a) (*(volatile uint32_t *)(a))
#define RCC_AHB1ENR REG(0x40023830)
#define GPIO(p)     (0x40020000u + 0x400u * (p))
#define MODER(p)    REG(GPIO(p) + 0x00)
#define OSPEEDR(p)  REG(GPIO(p) + 0x08)
#define PUPDR(p)    REG(GPIO(p) + 0x0C)
#define ODR(p)      REG(GPIO(p) + 0x14)
#define BSRR(p)     REG(GPIO(p) + 0x18)
enum { A, B, C, D };

#define WR_LO() (BSRR(A) = 1u << 16)
#define WR_HI() (BSRR(A) = 1u << 0)
#define RS_LO() (BSRR(C) = 1u << (6 + 16))
#define RS_HI() (BSRR(C) = 1u << 6)
#define CS_LO() (BSRR(C) = 1u << (8 + 16))
#define CS_HI() (BSRR(C) = 1u << 8)

struct res_s { uint32_t magic, done; };
__attribute__((section(".res"))) volatile struct res_s res;

static void ms(uint32_t n) { while (n--) for (volatile int k = 0; k < 2000; k++) ; }
static void outp(int port, int n) { MODER(port) = (MODER(port) & ~(3u << 2*n)) | (1u << 2*n); }
static inline void wr(uint16_t v) { ODR(B) = v; WR_LO(); __asm volatile("nop; nop"); WR_HI(); }
/* each byte on both PB halves: works whether D0-D7 sit on PB0-7 or PB8-15 */
static void cmd(uint8_t c) { RS_LO(); wr((uint16_t)(c | (c << 8))); RS_HI(); }
static void dat(uint8_t d) { wr((uint16_t)(d | (d << 8))); }

static void window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    cmd(0x2A); dat(x0 >> 8); dat(x0 & 0xFF); dat(x1 >> 8); dat(x1 & 0xFF);
    cmd(0x2B); dat(y0 >> 8); dat(y0 & 0xFF); dat(y1 >> 8); dat(y1 & 0xFF);
    cmd(0x2C);
}

static void fill(uint16_t y0, uint16_t y1, uint16_t colour)
{
    window(0, y0, 319, y1);
    for (uint32_t n = 0; n < 320u * (uint32_t)(y1 - y0 + 1); n++) { dat((uint8_t)(colour >> 8)); dat((uint8_t)colour); }
}

void probe_main(void)
{
    res.magic = 0xD0C18006u; res.done = 0;
    RCC_AHB1ENR |= 0x0F;
    BSRR(A) = 1u << 7; outp(A, 7);       /* backlight */
    BSRR(C) = 1u << 5; outp(C, 5);
    /* every former control candidate high, then output: keeps a possible RD/RST inactive */
    static const uint8_t pa[] = {0,1,2,3,6,8,9,10,15}, pc[] = {6,7,8,9,10,11,12,13};
    for (unsigned i = 0; i < sizeof pa; i++) { BSRR(A) = 1u << pa[i]; outp(A, pa[i]); }
    for (unsigned i = 0; i < sizeof pc; i++) { BSRR(C) = 1u << pc[i]; outp(C, pc[i]); }
    BSRR(D) = 1u << 2; outp(D, 2);
    MODER(B) = 0x55555555u; OSPEEDR(B) = 0xAAAAAAAAu; PUPDR(B) = 0;
    OSPEEDR(A) |= 0x3u; OSPEEDR(C) |= (3u << 12) | (3u << 16);

    CS_LO();
#ifdef OFFONLY
    cmd(0x28);
    CS_HI(); res.done = 1; __asm volatile("bkpt #0");
#endif
#ifdef MINIMAL
    cmd(0x29); ms(20);
    cmd(0x2C);
    for (uint32_t n = 0; n < 200000u; n++) wr(0xFFFF);
    CS_HI();
    res.done = 1;
    __asm volatile("bkpt #0");
#endif
    cmd(0x01); ms(150);                  /* software reset */
#ifdef ST7796
    static const uint8_t init[] = {
        0x11, 0, 0xFF, 120,                              /* sleep out */
        0xF0, 1, 0xC3, 0xF0, 1, 0x96,                    /* ST7796 command set unlock */
        0x36, 1, 0x48, 0x3A, 1, 0x55,
        0xB4, 1, 0x01, 0xB7, 1, 0xC6,
        0xE8, 8, 0x40, 0x8A, 0x00, 0x00, 0x29, 0x19, 0xA5, 0x33,
        0xC1, 1, 0x06, 0xC2, 1, 0xA7, 0xC5, 1, 0x18,
        0xE0, 14, 0xF0,0x09,0x0B,0x06,0x04,0x15,0x2F,0x54,0x42,0x3C,0x17,0x14,0x18,0x1B,
        0xE1, 14, 0xE0,0x09,0x0B,0x06,0x04,0x03,0x2B,0x43,0x42,0x3B,0x16,0x14,0x17,0x1B,
        0xF0, 1, 0x3C, 0xF0, 1, 0x69,                    /* lock */
        0x13, 0, 0x29, 0, 0xFF, 50,
    };
    for (unsigned i = 0; i < sizeof init; ) {
        uint8_t c = init[i++];
        if (c == 0xFF) { ms(init[i++]); continue; }
        uint8_t n = init[i++];
        cmd(c);
        while (n--) dat(init[i++]);
    }
#elif defined(HX8357D)
    /* HX8357-D power-up (same values as the common open-source drivers) */
    static const uint8_t init[] = {
        0xB9, 3, 0xFF, 0x83, 0x57,                       /* SETEXTC: unlock */
        0xFF, 250,                                       /* delay marker */
        0xB3, 4, 0x80, 0x00, 0x06, 0x06,                 /* SETRGB */
        0xB6, 1, 0x25,                                   /* SETCOM VCOM */
        0xB0, 1, 0x68,                                   /* SETOSC */
        0xCC, 1, 0x05,                                   /* SETPANEL */
        0xB1, 6, 0x00, 0x15, 0x1C, 0x1C, 0x83, 0xAA,     /* SETPWR1 */
        0xC0, 6, 0x50, 0x50, 0x01, 0x3C, 0x1E, 0x08,     /* SETSTBA */
        0xB4, 7, 0x02, 0x40, 0x00, 0x2A, 0x2A, 0x0D, 0x78, /* SETCYC */
        0xE0, 34, 0x02,0x0A,0x11,0x1D,0x23,0x35,0x41,0x4B,0x4B,0x42,0x3A,0x27,0x1B,0x08,0x09,0x03,
                  0x02,0x0A,0x11,0x1D,0x23,0x35,0x41,0x4B,0x4B,0x42,0x3A,0x27,0x1B,0x08,0x09,0x03,0x00,0x01, /* gamma */
        0x3A, 1, 0x55,                                   /* COLMOD 16 bpp */
        0x36, 1, 0xC0,                                   /* MADCTL */
        0x35, 1, 0x00,                                   /* TE on */
        0x44, 2, 0x00, 0x02,                             /* tear line */
        0x11, 0, 0xFF, 150,                              /* sleep out */
        0x29, 0, 0xFF, 50,                               /* display on */
    };
    for (unsigned i = 0; i < sizeof init; ) {
        uint8_t c = init[i++];
        if (c == 0xFF) { ms(init[i++]); continue; }
        uint8_t n = init[i++];
        cmd(c);
        while (n--) dat(init[i++]);
    }
#else
    cmd(0x11); ms(150);                  /* sleep out */
    cmd(0x3A); dat(0x55);                /* 16 bpp */
    cmd(0x36); dat(0x00);                /* default orientation */
    cmd(0x13);                           /* normal display mode */
    cmd(0x29); ms(20);                   /* display on */
#endif
    fill(0, 159, 0xF800);                /* red */
    fill(160, 319, 0x07E0);              /* green */
    fill(320, 479, 0x001F);              /* blue */
    CS_HI();
    res.done = 1;
    __asm volatile("bkpt #0");
    for (;;) ;
}

__attribute__((naked, section(".entry"))) void entry(void)
{
    __asm volatile("ldr sp, =_estack\n bl probe_main\n b .");
}
