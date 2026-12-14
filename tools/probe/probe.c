/* DPC18 RAM probe for the STM32F205: runs from SRAM, loaded and started by OpenOCD, ends with BKPT.
 * TFT SPI hunt: every non-role pin is an input with the IDLE pull (pull-down by default, -DIDLE_UP for pull-up).
 * For every (SCK, SDA, CS, DC) choice it sends a read command (0x04 read ID, 0x09 read status) with DC low,
 * then releases SDA and clocks 33 bits with DC high, sampling all of GPIOA..D after each rising edge.
 * A pin that leaves its idle pull level during the read = something drives it (the panel's SDO/SDA).
 * Only read commands are sent: nothing on the panel is written. */
#include <stdint.h>

#define REG(a) (*(volatile uint32_t *)(a))
#define RCC_CR      REG(0x40023800)
#define RCC_PLLCFGR REG(0x40023804)
#define RCC_CFGR    REG(0x40023808)
#define RCC_AHB1ENR REG(0x40023830)
#define GPIO(p)     (0x40020000u + 0x400u * (p))
#define MODER(p)    REG(GPIO(p) + 0x00)
#define OSPEEDR(p)  REG(GPIO(p) + 0x08)
#define PUPDR(p)    REG(GPIO(p) + 0x0C)
#define IDR(p)      REG(GPIO(p) + 0x10)
#define BSRR(p)     REG(GPIO(p) + 0x18)

#ifdef IDLE_UP
#define IDLE_PULL 1u
#else
#define IDLE_PULL 2u
#endif

typedef struct { uint8_t port, pin; } pin_t;
enum { A, B, C, D };
/* Free pins: no SWD (PA13/14), backlight PA7, buttons PC0-4, CAN PA11/12, crystals PC14/15, PH0/1 */
static const pin_t pins[] = {
    {A,0},{A,1},{A,2},{A,3},{A,4},{A,5},{A,6},{A,8},{A,9},{A,10},{A,15},
    {B,0},{B,1},{B,2},{B,3},{B,4},{B,5},{B,6},{B,7},{B,8},{B,9},{B,10},{B,11},{B,12},{B,13},{B,14},{B,15},
    {C,5},{C,6},{C,7},{C,8},{C,9},{C,10},{C,11},{C,12},{C,13},{D,2}
};
#define NP (sizeof pins / sizeof pins[0])
static uint16_t candmask[4];

typedef struct { uint8_t sck, sda, cs, dc, cmd, pad[3]; uint16_t moved[4]; uint32_t bits_a, bits_b, bits_c; } hit_t;
struct res_s { uint32_t magic, idle, nhits, tests, done, np; hit_t hit[48]; };
__attribute__((section(".res"))) volatile struct res_s res;

static inline void hi(int i) { BSRR(pins[i].port) = 1u << pins[i].pin; }
static inline void lo(int i) { BSRR(pins[i].port) = 1u << (pins[i].pin + 16); }
static inline void dly(void) { for (volatile int k = 0; k < 6; k++) ; }

static void set_mode(int i, uint32_t mode, uint32_t pull)
{
    int p = pins[i].port, n = pins[i].pin;
    MODER(p) = (MODER(p) & ~(3u << 2 * n)) | (mode << 2 * n);
    PUPDR(p) = (PUPDR(p) & ~(3u << 2 * n)) | (pull << 2 * n);
}
static void out(int i, int v) { if (v) hi(i); else lo(i); set_mode(i, 1, 0); }
static void release(int i) { set_mode(i, 0, IDLE_PULL); }

static void clock_120mhz(void)
{
    RCC_PLLCFGR = 16u | (240u << 6) | (0u << 16) | (5u << 24);
    RCC_CR |= 1u << 24;
    while (!(RCC_CR & (1u << 25))) ;
    RCC_CFGR = (5u << 10) | (4u << 13) | 2u;
    while (((RCC_CFGR >> 2) & 3u) != 2u) ;
}

static void test(int sck, int sda, int cs, int dc, uint8_t cmd)
{
    out(sck, 0); out(sda, 0); if (dc >= 0) out(dc, 0);
    if (cs >= 0) out(cs, 0);
    dly();
    for (int b = 7; b >= 0; b--) {
        if ((cmd >> b) & 1) hi(sda); else lo(sda);
        dly(); hi(sck); dly(); lo(sck);
    }
    if (dc >= 0) hi(dc); release(sda); dly(); dly();
    uint16_t moved[4] = {0};
    uint32_t ba = 0, bb = 0, bc = 0;
    uint16_t idle = (IDLE_PULL == 2u) ? 0x0000 : 0xFFFF;
    for (int b = 0; b < 33; b++) {
        hi(sck); dly();
        uint16_t s[4];
        for (int p = 0; p < 4; p++) { s[p] = IDR(p); moved[p] |= (uint16_t)((s[p] ^ idle) & candmask[p]); }
        int sp = pins[sda].port, sn = pins[sda].pin;
        ba = (ba << 1) | ((s[sp] >> sn) & 1);
        (void)bb; (void)bc;
        lo(sck); dly();
    }
    /* the role pins we drive are not evidence */
    int roles[3] = {sck, cs, dc};
    for (int r = 0; r < 3; r++) if (roles[r] >= 0) moved[pins[roles[r]].port] &= (uint16_t)~(1u << pins[roles[r]].pin);
    if (cs >= 0) release(cs);
    release(sck); if (dc >= 0) release(dc);
    res.tests++;
    if ((moved[0] | moved[1] | moved[2] | moved[3]) && res.nhits < 48) {
        volatile hit_t *h = &res.hit[res.nhits++];
        h->sck = sck; h->sda = sda; h->cs = (uint8_t)cs; h->dc = (uint8_t)dc; h->cmd = cmd;
        for (int p = 0; p < 4; p++) h->moved[p] = moved[p];
        h->bits_a = ba;
    }
}

void probe_main(void)
{
    res.magic = 0xD0C18001u; res.idle = IDLE_PULL; res.nhits = 0; res.tests = 0; res.done = 0; res.np = NP;
    for (int p = 0; p < 4; p++) candmask[p] = 0;
    clock_120mhz();
    RCC_AHB1ENR |= 0x0F;
    for (int p = A; p <= D; p++) OSPEEDR(p) |= 0x55555555u;
    for (unsigned i = 0; i < NP; i++) { candmask[pins[i].port] |= (uint16_t)(1u << pins[i].pin); release(i); }
    for (volatile int k = 0; k < 200000; k++) ;
    /* baseline: pins that already sit away from the idle pull with nothing driven are not evidence */
    uint16_t idle = (IDLE_PULL == 2u) ? 0x0000 : 0xFFFF;
    for (int p = 0; p < 4; p++) candmask[p] &= (uint16_t)~((IDR(p) ^ idle) & candmask[p]);

    candmask[A] &= (uint16_t)~((1u << 4) | (1u << 5));   /* PA4/PA5 sit at analog levels: noise, not evidence */
    static const uint8_t cmds[] = {0x04, 0x09};
#ifdef FAST
    for (unsigned sck = 0; sck < NP && res.nhits < 48; sck++)
        for (unsigned sda = 0; sda < NP; sda++)
            if (sda != sck) for (unsigned c = 0; c < sizeof cmds; c++) test(sck, sda, -1, -1, cmds[c]);
#else
    for (unsigned sck = 0; sck < NP && res.nhits < 48; sck++)
        for (unsigned sda = 0; sda < NP; sda++) {
            if (sda == sck) continue;
            for (unsigned dc = 0; dc < NP; dc++) {
                if (dc == sck || dc == sda) continue;
                for (int cs = -1; cs < (int)NP; cs++) {
                    if (cs == (int)sck || cs == (int)sda || cs == (int)dc) continue;
                    for (unsigned c = 0; c < sizeof cmds; c++) test(sck, sda, cs, dc, cmds[c]);
                }
            }
        }
#endif
    res.done = 1;
    __asm volatile("bkpt #0");
    for (;;) ;
}

__attribute__((naked, section(".entry"))) void entry(void)
{
    __asm volatile("ldr sp, =_estack\n bl probe_main\n b .");
}
