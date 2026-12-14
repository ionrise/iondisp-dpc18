/* DPC18 raw bus runner: WR PA0, RS PC6, CS PC8, data PB0-15 written exactly as given (no byte duplication).
 * Params at 0x20010000: magic, done, n, then n entries {type, value}: type 0 = command word (RS low),
 * 1 = data word (RS high), 2 = delay value ms, 3 = repeat data word: value low 16 bits, count = next entry's value. */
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

typedef struct { uint32_t type, value; } ent_t;
struct par_s { uint32_t magic, done, n; ent_t e[200]; };
__attribute__((section(".res"))) volatile struct par_s par;

static void ms(uint32_t n) { while (n--) for (volatile int k = 0; k < 2000; k++) ; }
static void outp(int port, int n) { MODER(port) = (MODER(port) & ~(3u << 2*n)) | (1u << 2*n); }
static inline void wr(uint16_t v)
{
    ODR(B) = v;
    BSRR(A) = 1u << 16;                       /* WR low */
    for (volatile int k = 0; k < 2; k++) ;
    BSRR(A) = 1u << 0;                        /* WR high */
}

void probe_main(void)
{
    par.done = 0;
    RCC_AHB1ENR |= 0x0F;
    BSRR(A) = 1u << 7; outp(A, 7);
    BSRR(C) = 1u << 5; outp(C, 5);
    static const uint8_t pa[] = {0,1,2,3,6,8,9,10,15}, pc[] = {6,7,8,9,10,11,12,13};
    for (unsigned i = 0; i < sizeof pa; i++) { BSRR(A) = 1u << pa[i]; outp(A, pa[i]); }
    for (unsigned i = 0; i < sizeof pc; i++) { BSRR(C) = 1u << pc[i]; outp(C, pc[i]); }
    BSRR(D) = 1u << 2; outp(D, 2);
    MODER(B) = 0x55555555u; OSPEEDR(B) = 0x55555555u; PUPDR(B) = 0;
#ifdef SWAP
#define RSPIN 8
#define CSPIN 6
#else
#define RSPIN 6
#define CSPIN 8
#endif
    BSRR(C) = 1u << (CSPIN + 16);             /* CS low for the whole run */
    for (uint32_t i = 0; i < par.n && i < 200; i++) {
        uint32_t t = par.e[i].type, v = par.e[i].value;
        if (t == 0) { BSRR(C) = 1u << (RSPIN + 16); wr((uint16_t)v); BSRR(C) = 1u << RSPIN; }
        else if (t == 1) wr((uint16_t)v);
        else if (t == 2) ms(v);
        else if (t == 4 || t == 5) {         /* extra pin: value = port*16 + pin; 4 = drive high, 5 = drive low */
            int p = (int)(v >> 4), n = (int)(v & 15);
            BSRR(p) = (t == 4) ? (1u << n) : (1u << (n + 16));
            outp(p, n);
        }
        else if (t == 6) {
            uint32_t lo_ = v >> 8, hi_ = v & 0xFF, cnt = (i + 1 < par.n) ? par.e[i + 1].value : 0;
            for (uint32_t c = lo_; c <= hi_; c++) {
                if (c == 0x01 || c == 0x10 || c == 0x28) continue;
                BSRR(C) = 1u << (RSPIN + 16); wr((uint16_t)c); BSRR(C) = 1u << RSPIN;
                for (uint32_t k = 0; k < cnt; k++) wr(0x0000);
                for (uint32_t k = 0; k < cnt; k++) wr(0xFFFF);
            }
            i++;
        }
        else if (t == 7) {                   /* checkerboard 320x480, block = value, colours 0x0000 / 0xFFFF */
            uint32_t b = v ? v : 40;
            for (uint32_t y = 0; y < 480; y++)
                for (uint32_t x = 0; x < 320; x++)
                    wr((((x / b) ^ (y / b)) & 1) ? 0xFFFF : 0x0000);
        }
        else if (t == 8) BSRR(C) = 1u << CSPIN;           /* CS high */
        else if (t == 9) BSRR(C) = 1u << (CSPIN + 16);    /* CS low */
        else if (t == 3) { uint32_t cnt = (i + 1 < par.n) ? par.e[i + 1].value : 0; for (uint32_t k = 0; k < cnt; k++) wr((uint16_t)v); i++; }
    }
    BSRR(C) = 1u << CSPIN;
    par.done = 1;
    __asm volatile("bkpt #0");
    for (;;) ;
}

__attribute__((naked, section(".entry"))) void entry(void)
{
    __asm volatile("ldr sp, =_estack\n bl probe_main\n b .");
}
