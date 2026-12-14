/* DPC18 RAM probe 3: write-only 8080 sweep for a panel whose read-back is not wired.
 * Assumes PB0-15 = data bus. The command byte goes on both PB0-7 and PB8-15, so either half can be D0-D7.
 * Control candidates rest driven HIGH (CS/WR/RS/RST inactive). For every (WR, RS, CS-or-none) choice in [lo, hi)
 * it writes the command list from the params; between list entries it waits `gap_ms` (for sleep-out).
 * PC5 and PA7 (backlight) are driven high. Params at 0x20010000 are written by OpenOCD before the run. */
#include <stdint.h>

#define REG(a) (*(volatile uint32_t *)(a))
#define RCC_AHB1ENR REG(0x40023830)
#define GPIO(p)     (0x40020000u + 0x400u * (p))
#define MODER(p)    REG(GPIO(p) + 0x00)
#define OSPEEDR(p)  REG(GPIO(p) + 0x08)
#define PUPDR(p)    REG(GPIO(p) + 0x0C)
#define ODR(p)      REG(GPIO(p) + 0x14)
#define BSRR(p)     REG(GPIO(p) + 0x18)

typedef struct { uint8_t port, pin; } pin_t;
enum { A, B, C, D };
static const pin_t ctl[] = {
    {A,0},{A,1},{A,2},{A,3},{A,6},{A,8},{A,9},{A,10},{A,15},
    {C,6},{C,7},{C,8},{C,9},{C,10},{C,11},{C,12},{C,13},{D,2}
};
#define NC (sizeof ctl / sizeof ctl[0])
#define NCS (NC + 1)                 /* last CS index = "no CS pin" (tied low on the flex) */
#define NCOMBO (NC * (NC - 1) * NCS)

typedef struct { uint32_t lo, hi, type, arg, word; } job_t;
struct par_s { uint32_t magic, lo, hi, ncmd, gap_ms, revbits, done, ncombo; uint8_t cmd[8]; uint32_t njobs; job_t job[4]; };
__attribute__((section(".res"))) volatile struct par_s par;

static void ms(uint32_t n) { while (n--) for (volatile int k = 0; k < 2000; k++) ; }   /* ~1 ms at 16 MHz HSI */
static inline void hi(const pin_t *p) { BSRR(p->port) = 1u << p->pin; }
static inline void lo(const pin_t *p) { BSRR(p->port) = 1u << (p->pin + 16); }
static void outp(int port, int n) { MODER(port) = (MODER(port) & ~(3u << 2*n)) | (1u << 2*n); }

static uint8_t rev8(uint8_t v) { uint8_t r = 0; for (int i = 0; i < 8; i++) if (v & (1u << i)) r |= (uint8_t)(0x80u >> i); return r; }

static void decode(uint32_t k, int *wr, int *rs, int *cs)
{
    *cs = (int)(k % NCS); k /= NCS;
    unsigned w = k / (NC - 1), r = k % (NC - 1);
    if (r >= w) r++;
    *wr = (int)w; *rs = (int)r;
    if (*cs == *wr || *cs == *rs) *cs = -2;      /* clash: skip */
    if (*cs == (int)NC) *cs = -1;                /* no CS */
}

static void write_cmd(int wr, int rs, int cs, uint8_t c)
{
    if (par.revbits) c = rev8(c);
    if (cs >= 0) lo(&ctl[cs]);
    lo(&ctl[rs]);
    ODR(B) = (uint32_t)c | ((uint32_t)c << 8);
    lo(&ctl[wr]); for (volatile int k = 0; k < 3; k++) ; hi(&ctl[wr]);
    hi(&ctl[rs]);
    if (cs >= 0) hi(&ctl[cs]);
}

static void write_data(int wr, int rs, int cs, uint16_t w)
{
    (void)rs;
    ODR(B) = w;
    lo(&ctl[wr]); for (volatile int k = 0; k < 2; k++) ; hi(&ctl[wr]);
    (void)cs;
}

void probe_main(void)
{
    RCC_AHB1ENR |= 0x0F;
    par.ncombo = NCOMBO; par.done = 0;
    /* backlight + suspected panel power */
    BSRR(A) = 1u << 7; outp(A, 7);
    BSRR(C) = 1u << 5; outp(C, 5);
    MODER(B) = 0x55555555u; OSPEEDR(B) = 0x55555555u; PUPDR(B) = 0;
    for (unsigned i = 0; i < NC; i++) { hi(&ctl[i]); outp(ctl[i].port, ctl[i].pin); }
    ms(150);
    uint32_t lo_ = par.lo, hi_ = par.hi > NCOMBO ? NCOMBO : par.hi;
    for (uint32_t c = 0; c < par.ncmd && c < 8; c++) {
        for (uint32_t k = lo_; k < hi_; k++) {
            int wr, rs, cs; decode(k, &wr, &rs, &cs);
            if (cs == -2) continue;
            write_cmd(wr, rs, cs, par.cmd[c]);
        }
        ms(par.gap_ms);
    }
    /* jobs: type 1 = one command byte to every combo in [lo,hi); type 2 = 0x2C then `arg` data words of value `word` */
    for (uint32_t j = 0; j < par.njobs && j < 4; j++) {
        volatile job_t *jb = &par.job[j];
        uint32_t h = jb->hi > NCOMBO ? NCOMBO : jb->hi;
        for (uint32_t k = jb->lo; k < h; k++) {
            int wr, rs, cs; decode(k, &wr, &rs, &cs);
            if (cs == -2) continue;
            if (jb->type == 1) write_cmd(wr, rs, cs, (uint8_t)jb->arg);
            else if (jb->type == 2) {
                write_cmd(wr, rs, cs, 0x2C);
                if (cs >= 0) lo(&ctl[cs]);
                for (uint32_t n = 0; n < jb->arg; n++) write_data(wr, rs, cs, (uint16_t)jb->word);
                if (cs >= 0) hi(&ctl[cs]);
            }
        }
    }
    par.done = 1;
    __asm volatile("bkpt #0");
    for (;;) ;
}

__attribute__((naked, section(".entry"))) void entry(void)
{
    __asm volatile("ldr sp, =_estack\n bl probe_main\n b .");
}
