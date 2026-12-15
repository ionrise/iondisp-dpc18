/*
 * can_rt.c - FlexCAN2 on GPIO_AD_B0_02 (TX) / GPIO_AD_B0_03 (RX), 250 kbit/s, same interface as src/can.c.
 * Clock as Bafang: PLL3 (480 MHz) / 6 / 4 = 20 MHz; / 5 = 4 MHz, 16 time quanta per bit, sample point 87.5 %.
 * (The 24 MHz oscillator option left the module without a clock on the hardware: a bus fault at the first
 * message-buffer write.) If the module still doesn't leave its disabled state, CAN is left off instead.
 * Receive: the legacy RX FIFO (6 frames, keeps the order the IONRISE byte stream needs) drained by the
 * interrupt into a 32-frame ring. Transmit: message buffers 8..10.
 */
#include "can.h"
#include "rt1062.h"
#include "system.h"
/* GCC builtins: newlib longjmp drags in the unwinder */

volatile uint32_t g_can_rx, g_can_tx, g_can_drop;
uint8_t g_can_state;
volatile uint8_t g_can_trap;
static void *can_jb[5];
void can_trap_resume(void) { __builtin_longjmp(can_jb, 1); }
uint32_t g_can_ipg, g_can_ctrl1;
volatile uint8_t g_can_why, g_can_step;   /* why CAN is off: 1 no LPMACK, 2 LPMACK stuck, 3 no FRZACK, 4 bus fault, 5 no timing */
#define STEP(n) do { __asm volatile("dsb"); g_can_step = (n); } while (0)          /* 0 not started, 1 running, 2 no clock (stays off) */

#define MCR_MDIS    (1u << 31)
#define MCR_FRZ     (1u << 30)
#define MCR_RFEN    (1u << 29)
#define MCR_HALT    (1u << 28)
#define MCR_NOTRDY  (1u << 27)
#define MCR_SOFTRST (1u << 25)
#define MCR_FRZACK  (1u << 24)
#define MCR_LPMACK  (1u << 20)
#define MCR_SRXDIS  (1u << 17)
#define MCR_AEN     (1u << 12)
#define TX_FIRST 8
#define TX_N     3
#define CODE_TX_INACTIVE 0x8u
#define CODE_TX_DATA     0xCu

#define RING 32
static can_frame_t ring[RING];
static volatile uint8_t rd, wr;

static void fifo_read(void) {
    while (CAN_IFLAG1 & (1u << 5)) {
        uint32_t cs = CAN_MB(0, 0), id = CAN_MB(0, 1), w0 = CAN_MB(0, 2), w1 = CAN_MB(0, 3);
        (void)CAN_TIMER;                                    /* unlock */
        CAN_IFLAG1 = 1u << 5;
        uint8_t n = (uint8_t)((wr + 1) % RING);
        if (n == rd) { g_can_drop++; continue; }
        can_frame_t *f = &ring[wr];
        f->ext = (cs >> 21) & 1u;
        f->id = f->ext ? (id & 0x1FFFFFFFu) : ((id >> 18) & 0x7FFu);
        f->len = (uint8_t)((cs >> 16) & 0xFu);
        if (f->len > 8) f->len = 8;
        f->data[0] = (uint8_t)(w0 >> 24); f->data[1] = (uint8_t)(w0 >> 16); f->data[2] = (uint8_t)(w0 >> 8); f->data[3] = (uint8_t)w0;
        f->data[4] = (uint8_t)(w1 >> 24); f->data[5] = (uint8_t)(w1 >> 16); f->data[6] = (uint8_t)(w1 >> 8); f->data[7] = (uint8_t)w1;
        wr = n;
        g_can_rx++;
    }
    if (CAN_IFLAG1 & (1u << 7)) { CAN_IFLAG1 = 1u << 7; g_can_drop++; }   /* FIFO overflow */
    CAN_IFLAG1 = 1u << 6;                                   /* warning flag */
}

void CAN2_IRQHandler(void) { fifo_read(); }

void can_init(uint32_t unused, int irq) {
    (void)unused;
    /* clock root: pll3_sw_clk / 6 (80 MHz), / 4 = 20 MHz, as Bafang; gate off while switching */
    CCM_CCGR(0) &= ~((3u << 18) | (3u << 20));
    CCM_CSCMR2 = (CCM_CSCMR2 & ~(0x300u | 0xFCu)) | (2u << 8) | (3u << 2);
    delay_us(10);
    ccm_gate_on(0, 9); ccm_gate_on(0, 10);                  /* CAN2, CAN2 serial */
    ccm_gate_on(5, 12);     /* LPUART1 gate: with CAN_CLK_SEL 2 the CAN clock also passes it (NXP SDK check
                             * CAN_CLOCK_CHECK_NO_AFFECTS, kept by Bafang); without it the message RAM bus-faults */
    iomux(0x401F80C4u, 0, 0, 0, 0x401F82B4u, PAD_OUT, 1);              /* GPIO_AD_B0_02 = FLEXCAN2_TX */
    iomux(0x401F80C8u, 0, 0x401F8450u, 1, 0x401F82B8u, PAD_OUT, 1);    /* GPIO_AD_B0_03 = FLEXCAN2_RX */

    /* bit timing for 250 kbit/s from the bus clock (the engine runs on it: CLKSRC 1). The CAN engine clock
     * must not be faster than the bus clock, and this app inherits the updater's clocks, so the bus clock is
     * the one source that is always allowed. */
    uint32_t ipg = 20000000u, ctrl1 = 0;    /* engine clock: CAN root, PLL3 / 6 / 4 = 20 MHz, CLKSRC 0 (as Bafang) */
    g_can_ipg = ipg;
    uint32_t best = 1000;                                       /* sample point error, 0.1 % units */
    for (uint32_t tq = 8; tq <= 25; tq++) {
        uint32_t d = 250000u * tq;
        if (ipg % d || ipg / d < 1u || ipg / d > 256u) continue;
        for (uint32_t s2 = 2; s2 <= 8; s2++) {
            uint32_t ps = tq - 1u - s2;                          /* PROPSEG + PSEG1, each 1..8 */
            if (ps < 2u || ps > 16u) continue;
            uint32_t sp = 1000u * (tq - s2) / tq, err = sp > 875u ? sp - 875u : 875u - sp;
            if (err >= best) continue;
            uint32_t s1 = ps / 2u, prop = ps - s1;
            best = err;
            ctrl1 = ((ipg / d - 1u) << 24) | (1u << 22) | ((s1 - 1u) << 19) | ((s2 - 1u) << 16) | (prop - 1u);
        }
    }
    g_can_ctrl1 = ctrl1;
    if (!ctrl1) { g_can_why = 5; g_can_state = 2; return; }

    if (__builtin_setjmp(can_jb)) { g_can_why = 4; g_can_state = 2; return; }       /* a bus fault below lands here (fault_c) */
    g_can_trap = 1;

    uint32_t t0;
    /* as Bafang's driver: disable, choose the clock source while disabled, enable */
    STEP(1);
    CAN_MCR |= MCR_MDIS;
    STEP(2);
    for (t0 = micros(); !(CAN_MCR & MCR_LPMACK) && micros() - t0 < 20000u;) {}
    if (!(CAN_MCR & MCR_LPMACK)) g_can_why = 1;             /* noted only: carry on */
    STEP(3);
    CAN_CTRL1 &= ~(1u << 13);                               /* CLKSRC 0: CAN clock root */
    STEP(4);                                   /* CLKSRC: peripheral (bus) clock */
    CAN_MCR &= ~MCR_MDIS;
    for (t0 = micros(); (CAN_MCR & MCR_LPMACK) && micros() - t0 < 20000u;) {}
    if (CAN_MCR & MCR_LPMACK) { g_can_trap = 0; g_can_why = 2; g_can_state = 2; return; }
    STEP(5);
    CAN_MCR |= MCR_SOFTRST;
    for (t0 = micros(); (CAN_MCR & MCR_SOFTRST) && micros() - t0 < 20000u;) {}
    STEP(6);
    CAN_MCR |= MCR_FRZ | MCR_HALT;
    for (t0 = micros(); !(CAN_MCR & MCR_FRZACK) && micros() - t0 < 20000u;) {}
    if (!(CAN_MCR & MCR_FRZACK)) { g_can_trap = 0; g_can_why = 3; g_can_state = 2; return; }

    STEP(7);
    /* RX FIFO off while the message RAM is cleared: with RFEN set, MB0-5 belong to the FIFO engine and a
     * write there is a bus fault on the hardware. Bafang clears first too, then turns the FIFO on. */
    CAN_MCR = (CAN_MCR & ~(0x7Fu | MCR_RFEN)) | MCR_FRZ | MCR_HALT | MCR_SRXDIS | MCR_AEN | 15u;   /* MAXMB 15 */
    STEP(8);
    CAN_CTRL1 = ctrl1;
    STEP(9);
    CAN_CTRL2 &= ~((0xFu << 24) | (1u << 16));              /* RFFN 0 (8 filter entries), EACEN off */
    STEP(10);
    for (int n = 0; n < 16; n++) { CAN_MB(n, 0) = 0; CAN_MB(n, 1) = 0; CAN_MB(n, 2) = 0; CAN_MB(n, 3) = 0; }
    STEP(11);
    for (int n = 0; n < 16; n++) CAN_RXIMR(n) = 0;
    STEP(12);
    CAN_MCR |= MCR_RFEN;                                     /* now the FIFO; its filter table is written next */
    __asm volatile("dsb");
    /* filter table (MB 6..7 area, 8 entries): anything, standard or extended */
    for (int i = 0; i < 8; i++) REG32(CAN2_BASE + 0xE0u + 4u * i) = 0;
    CAN_RXFGMASK = 0;
    CAN_RXMGMASK = 0; CAN_RX14MASK = 0; CAN_RX15MASK = 0;
    for (int n = TX_FIRST; n < TX_FIRST + TX_N; n++) CAN_MB(n, 0) = CODE_TX_INACTIVE << 24;
    CAN_IFLAG1 = 0xFFFFFFFFu;
    CAN_IMASK1 = irq ? (1u << 5) | (1u << 7) : 0;

    STEP(13);
    CAN_MCR &= ~(MCR_FRZ | MCR_HALT);
    for (t0 = micros(); (CAN_MCR & (MCR_FRZACK | MCR_NOTRDY)) && micros() - t0 < 20000u;) {}
    __asm volatile("dsb");
    g_can_trap = 0;
    g_can_state = 1;

    if (irq) {
        NVIC_IPR8(CAN2_IRQn) = 0x40;
        NVIC_ICPR(CAN2_IRQn / 32) = 1u << (CAN2_IRQn % 32);
        NVIC_ISER(CAN2_IRQn / 32) = 1u << (CAN2_IRQn % 32);
    }
}

int can_send(uint32_t id, const void *data, uint8_t len) {
    const uint8_t *d = (const uint8_t *)data;
    if (g_can_state != 1) return 0;
    if (len > 8) len = 8;
    for (int n = TX_FIRST; n < TX_FIRST + TX_N; n++) {
        if (((CAN_MB(n, 0) >> 24) & 0xFu) != CODE_TX_INACTIVE) continue;
        uint8_t b[8] = {0};
        for (uint8_t i = 0; i < len; i++) b[i] = d[i];
        CAN_IFLAG1 = 1u << n;
        CAN_MB(n, 1) = id & 0x1FFFFFFFu;
        CAN_MB(n, 2) = ((uint32_t)b[0] << 24) | ((uint32_t)b[1] << 16) | ((uint32_t)b[2] << 8) | b[3];
        CAN_MB(n, 3) = ((uint32_t)b[4] << 24) | ((uint32_t)b[5] << 16) | ((uint32_t)b[6] << 8) | b[7];
        CAN_MB(n, 0) = (CODE_TX_DATA << 24) | (1u << 22) | (1u << 21) | ((uint32_t)len << 16);   /* SRR, IDE */
        g_can_tx++;
        return 1;
    }
    return 0;
}

int can_tx_idle(void) {
    if (g_can_state != 1) return 1;
    for (int n = TX_FIRST; n < TX_FIRST + TX_N; n++)
        if (((CAN_MB(n, 0) >> 24) & 0xFu) != CODE_TX_INACTIVE) return 0;
    return 1;
}

int can_recv(can_frame_t *f) {
    if (g_can_state == 1 && !CAN_IMASK1) fifo_read();      /* polled mode */
    if (rd == wr) return 0;
    *f = ring[rd];
    rd = (uint8_t)((rd + 1) % RING);
    return 1;
}
