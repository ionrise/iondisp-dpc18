/* can.c - bxCAN1 driver (PA11 RX / PA12 TX, AF9), 250 kbit/s. */
#include "can.h"
#include "board.h"

volatile uint32_t g_can_rx, g_can_tx, g_can_drop;

#define RING 32u
static can_frame_t ring[RING];
static volatile uint8_t r_head, r_tail;
static int use_irq;

static void fifo_read(can_frame_t *f) {
    uint32_t ri = CAN_RIR(0), dt = CAN_RDTR(0), dl = CAN_RDLR(0), dh = CAN_RDHR(0);
    CAN_RF0R = 1u << 5;                                 /* release the FIFO slot */
    f->ext = (ri >> 2) & 1u;
    f->id = f->ext ? ri >> 3 : ri >> 21;
    f->len = (uint8_t)(dt & 0xFu);
    if (f->len > 8) f->len = 8;
    for (int i = 0; i < 4; i++) { f->data[i] = (uint8_t)(dl >> (8 * i)); f->data[4 + i] = (uint8_t)(dh >> (8 * i)); }
    g_can_rx++;
}

void CAN1_RX0_IRQHandler(void) {
    while (CAN_RF0R & 3u) {
        uint8_t next = (uint8_t)((r_head + 1u) % RING);
        if (next == r_tail) { CAN_RF0R = 1u << 5; g_can_drop++; continue; }
        fifo_read(&ring[r_head]);
        r_head = next;
    }
    CAN_RF0R = (1u << 3) | (1u << 4);                   /* clear FULL / FOVR */
}

void can_init(uint32_t pclk1_hz, int irq) {
    RCC_AHB1ENR |= 1u << 0;                             /* GPIOA */
    RCC_APB1ENR |= 1u << 25;                            /* CAN1 */
    RCC_APB1RSTR |= 1u << 25; RCC_APB1RSTR &= ~(1u << 25);
    pin_mode(PIN_CAN_RX, GPIO_AF); pin_mode(PIN_CAN_TX, GPIO_AF);
    pin_af(PIN_CAN_RX, 9); pin_af(PIN_CAN_TX, 9);
    GPIOA->PUPDR = (GPIOA->PUPDR & ~(3u << 22)) | (1u << 22);   /* pull-up on RX */

    CAN_MCR = 1u;                                       /* INRQ, leave sleep */
    for (uint32_t t = 0; !(CAN_MSR & 1u) && t < 1000000u; t++) {}
    /* 250 kbit/s, sample point ~87 %: 16 time quanta (1 + 13 + 2) or 15 (1 + 12 + 2) */
    uint32_t tq = (pclk1_hz % (250000u * 16u) == 0) ? 16u : 15u;
    uint32_t brp = pclk1_hz / (250000u * tq);
    CAN_BTR = (0u << 24) /* SJW 1 */ | (1u << 20) /* TS2 2 */ | ((tq - 4u) << 16) /* TS1 */ | (brp - 1u);
    /* filter 0: 32-bit mask, all zero = accept everything into FIFO 0 */
    CAN_FMR |= 1u;
    CAN_FA1R &= ~1u; CAN_FS1R |= 1u; CAN_FM1R &= ~1u; CAN_FFA1R &= ~1u;
    CAN_FR1(0) = 0; CAN_FR2(0) = 0;
    CAN_FA1R |= 1u;
    CAN_FMR &= ~1u;
    CAN_MCR = (1u << 6) | (1u << 2);                    /* ABOM (leave bus-off by itself), TXFP (send in order), leave init */
    for (uint32_t t = 0; (CAN_MSR & 1u) && t < 4000000u; t++) {}

    use_irq = irq;
    r_head = r_tail = 0;
    if (irq) {
        CAN_IER = 1u << 1;                              /* FMPIE0 */
        NVIC_ISER(CAN1_RX0_IRQn / 32) = 1u << (CAN1_RX0_IRQn % 32);
    } else {
        CAN_IER = 0;
    }
}

int can_send(uint32_t id, const void *data, uint8_t len) {
    const uint8_t *d = data;
    uint32_t tsr = CAN_TSR, m;
    if (tsr & (1u << 26)) m = 0; else if (tsr & (1u << 27)) m = 1; else if (tsr & (1u << 28)) m = 2;
    else return 0;
    if (len > 8) len = 8;
    uint32_t lo = 0, hi = 0;
    for (uint32_t i = 0; i < len; i++) {
        if (i < 4) lo |= (uint32_t)d[i] << (8 * i); else hi |= (uint32_t)d[i] << (8 * (i - 4));
    }
    CAN_TDTR(m) = len; CAN_TDLR(m) = lo; CAN_TDHR(m) = hi;
    CAN_TIR(m) = (id << 3) | (1u << 2) /* IDE */ | 1u /* TXRQ */;
    g_can_tx++;
    return 1;
}

int can_tx_idle(void) { return (CAN_TSR & (7u << 26)) == (7u << 26); }

int can_recv(can_frame_t *f) {
    if (!use_irq) {
        if (!(CAN_RF0R & 3u)) return 0;
        fifo_read(f);
        return 1;
    }
    if (r_tail == r_head) return 0;
    *f = ring[r_tail];
    r_tail = (uint8_t)((r_tail + 1u) % RING);
    return 1;
}
