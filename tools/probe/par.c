/* DPC18 RAM probe 2: parallel-bus read-strobe hunt over ALL free pins (any port can be data or control).
 * Rest state: every candidate is an input with pull-up (so CS/RD/WR/RST idle inactive-high through the pulls).
 * For each single pin and each pair: drive them low, then set all other pins to pull-up and read, pull-down and read.
 * A pin that doesn't follow both pulls is driven by something = the panel put data on the bus.
 * Nothing is written to the panel (WR never pulses: it only ever sits high or is one of the two pins held low). */
#include <stdint.h>

#define REG(a) (*(volatile uint32_t *)(a))
#define RCC_AHB1ENR REG(0x40023830)
#define GPIO(p)     (0x40020000u + 0x400u * (p))
#define MODER(p)    REG(GPIO(p) + 0x00)
#define PUPDR(p)    REG(GPIO(p) + 0x0C)
#define IDR(p)      REG(GPIO(p) + 0x10)
#define BSRR(p)     REG(GPIO(p) + 0x18)

typedef struct { uint8_t port, pin; } pin_t;
enum { A, B, C, D };
static const pin_t pins[] = {
    {A,0},{A,1},{A,2},{A,3},{A,4},{A,5},{A,6},{A,8},{A,9},{A,10},{A,15},
    {B,0},{B,1},{B,2},{B,3},{B,4},{B,5},{B,6},{B,7},{B,8},{B,9},{B,10},{B,11},{B,12},{B,13},{B,14},{B,15},
    {C,6},{C,7},{C,8},{C,9},{C,10},{C,11},{C,12},{C,13},{D,2}
};
#define NP (sizeof pins / sizeof pins[0])

typedef struct { uint8_t a, b, pad[2]; uint16_t up[4], dn[4], drv[4]; } hit_t;   /* 28 bytes */
struct res_s { uint32_t magic, nhits, tests, done, np, pad; uint16_t evid[4], base_up[4], base_dn[4]; hit_t hit[64]; };
__attribute__((section(".res"))) volatile struct res_s res;

static uint16_t mask[4];
static unsigned cur_q = 255; static int cur_lvl = 0;
static uint32_t pud_up[4], pud_dn[4], mod_in[4];

static void wait(int n) { for (volatile int k = 0; k < n; k++) ; }

static void set_all_pull(const uint32_t *v) { for (int p = 0; p < 4; p++) PUPDR(p) = (PUPDR(p) & ~mod_in[p]) | v[p]; }
static void sample(uint16_t *s) { for (int p = 0; p < 4; p++) s[p] = (uint16_t)IDR(p); }

static void drive_low(int i) { int p = pins[i].port, n = pins[i].pin; BSRR(p) = 1u << (n + 16); MODER(p) = (MODER(p) & ~(3u << 2*n)) | (1u << 2*n); }
static void to_input(int i) { int p = pins[i].port, n = pins[i].pin; MODER(p) &= ~(3u << 2*n); }

static void test(int a, int b)
{
    uint16_t su[4], sd[4], drv[4];
    drive_low(a); if (b >= 0) drive_low(b);
    set_all_pull(pud_up); wait(300); sample(su);
    set_all_pull(pud_dn); wait(300); sample(sd);
    set_all_pull(pud_up);
    if (b >= 0) to_input(b);
    to_input(a);
    wait(300);
    int any = 0;
    for (int p = 0; p < 4; p++) {
        uint16_t m = res.evid[p];
        if (pins[a].port == p) m &= (uint16_t)~(1u << pins[a].pin);
        if (b >= 0 && pins[b].port == p) m &= (uint16_t)~(1u << pins[b].pin);
        drv[p] = (uint16_t)((~su[p] | sd[p]) & m);   /* low under pull-up, or high under pull-down */
        if (drv[p]) any = 1;
    }
    res.tests++;
    if (any && res.nhits < 64) {
        volatile hit_t *h = &res.hit[res.nhits++];
        h->a = (uint8_t)a; h->b = (uint8_t)b; h->pad[0] = (uint8_t)cur_q; h->pad[1] = (uint8_t)cur_lvl;
        for (int p = 0; p < 4; p++) { h->up[p] = su[p]; h->dn[p] = sd[p]; h->drv[p] = drv[p]; }
    }
}

void probe_main(void)
{
    res.magic = 0xD0C18002u; res.nhits = 0; res.tests = 0; res.done = 0; res.np = NP;
    RCC_AHB1ENR |= 0x0F;
    for (int p = 0; p < 4; p++) { mask[p] = 0; pud_up[p] = 0; pud_dn[p] = 0; mod_in[p] = 0; }
    for (unsigned i = 0; i < NP; i++) {
        int p = pins[i].port, n = pins[i].pin;
        mask[p] |= (uint16_t)(1u << n);
        pud_up[p] |= 1u << 2*n; pud_dn[p] |= 2u << 2*n; mod_in[p] |= 3u << 2*n;
    }
    for (int p = 0; p < 4; p++) MODER(p) &= ~mod_in[p];
#ifdef PC5_ON
    BSRR(C) = 1u << 5; MODER(C) = (MODER(C) & ~(3u << 10)) | (1u << 10);   /* PC5 high: suspected TFT power switch */
    wait(4000000);
#endif
    /* baseline: pins that don't follow the pulls with nothing driven are not evidence */
    uint16_t su[4], sd[4];
    set_all_pull(pud_up); wait(20000); sample(su);
    set_all_pull(pud_dn); wait(20000); sample(sd);
    set_all_pull(pud_up); wait(20000);
    for (int p = 0; p < 4; p++) {
        res.base_up[p] = su[p]; res.base_dn[p] = sd[p];
        res.evid[p] = (uint16_t)(mask[p] & su[p] & ~sd[p]);
    }
    res.evid[A] &= (uint16_t)~((1u << 4) | (1u << 5));   /* analog levels */
#ifdef PWR
    /* every pin (plus power-only extras) as a supply/reset switch, both polarities; then all CS+RD singles and pairs */
    static const pin_t extra[] = {{C,5},{C,14},{C,15},{A,12}};
    for (unsigned q = 0; q < NP + 4 && res.nhits < 64; q++)
        for (int lvl = 1; lvl >= 0 && res.nhits < 64; lvl--) {
            pin_t P = q < NP ? pins[q] : extra[q - NP];
            uint16_t keep = res.evid[P.port];
            res.evid[P.port] &= (uint16_t)~(1u << P.pin);
            BSRR(P.port) = lvl ? (1u << P.pin) : (1u << (P.pin + 16));
            MODER(P.port) = (MODER(P.port) & ~(3u << 2*P.pin)) | (1u << 2*P.pin);
            wait(250000);
            cur_q = q; cur_lvl = lvl;
            for (unsigned a = 0; a < NP; a++) if (a != q) test(a, -1);
            for (unsigned a = 0; a < NP && res.nhits < 64; a++) if (a != q)
                for (unsigned b = a + 1; b < NP; b++) if (b != q) test(a, b);
            MODER(P.port) &= ~(3u << 2*P.pin);
            res.evid[P.port] = keep;
            wait(250000);
        }
#else
    for (unsigned a = 0; a < NP; a++) test(a, -1);
    for (unsigned a = 0; a < NP && res.nhits < 64; a++)
        for (unsigned b = a + 1; b < NP; b++) test(a, b);
#endif
    res.done = 1;
    __asm volatile("bkpt #0");
    for (;;) ;
}

__attribute__((naked, section(".entry"))) void entry(void)
{
    __asm volatile("ldr sp, =_estack\n bl probe_main\n b .");
}
