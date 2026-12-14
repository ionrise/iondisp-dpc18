/* DPC18 CAN listener (RAM program): bxCAN1 on PA11 (RX) / PA12 (TX), SILENT mode = never drives the bus,
 * never ACKs. Clock: HSI 16 MHz, APB1 16 MHz. Bitrate from par.bitrate_k (125/250/500/1000).
 * Frames go into a ring buffer that OpenOCD reads and prints. Accepts every ID (filter 0 = mask 0). */
#include <stdint.h>

#define REG(a) (*(volatile uint32_t *)(a))
#define RCC_AHB1ENR REG(0x40023830)
#define RCC_APB1ENR REG(0x40023840)
#define GPIOA       0x40020000u
#define CAN1        0x40006400u
#define CAN_MCR  REG(CAN1 + 0x000)
#define CAN_MSR  REG(CAN1 + 0x004)
#define CAN_RF0R REG(CAN1 + 0x00C)
#define CAN_ESR  REG(CAN1 + 0x018)
#define CAN_BTR  REG(CAN1 + 0x01C)
#define CAN_RI0R REG(CAN1 + 0x1B0)
#define CAN_RDT0R REG(CAN1 + 0x1B4)
#define CAN_RDL0R REG(CAN1 + 0x1B8)
#define CAN_RDH0R REG(CAN1 + 0x1BC)
#define CAN_FMR  REG(CAN1 + 0x200)
#define CAN_FM1R REG(CAN1 + 0x204)
#define CAN_FS1R REG(CAN1 + 0x20C)
#define CAN_FFA1R REG(CAN1 + 0x214)
#define CAN_FA1R REG(CAN1 + 0x21C)
#define CAN_F0R1 REG(CAN1 + 0x240)
#define CAN_F0R2 REG(CAN1 + 0x244)

#define NBUF 512
typedef struct { uint32_t ri, dt, dl, dh; } frame_t;      /* raw RIR, RDTR (DLC + time stamp), data low, data high */
struct par_s { uint32_t magic, bitrate_k, state, head, overruns, esr, msr, pad; frame_t f[NBUF]; };
__attribute__((section(".res"))) volatile struct par_s par;

void probe_main(void)
{
    par.state = 1; par.head = 0; par.overruns = 0;
    RCC_AHB1ENR |= 1u;                         /* GPIOA */
    RCC_APB1ENR |= 1u << 25;                   /* CAN1 */
    /* PA11/PA12 -> AF9 (CAN1) */
    REG(GPIOA + 0x00) = (REG(GPIOA + 0x00) & ~((3u << 22) | (3u << 24))) | (2u << 22) | (2u << 24);
    REG(GPIOA + 0x24) = (REG(GPIOA + 0x24) & ~((0xFu << 12) | (0xFu << 16))) | (9u << 12) | (9u << 16);
    REG(GPIOA + 0x0C) = (REG(GPIOA + 0x0C) & ~(3u << 22)) | (1u << 22);   /* pull-up on RX */

    CAN_MCR = 1u;                              /* INRQ, leave sleep */
    for (uint32_t t = 0; !(CAN_MSR & 1u) && t < 1000000; t++) ;
    /* 16 MHz / prescaler -> 16 tq per bit: TS1 = 13, TS2 = 2, SJW = 1 (sample at 87.5 %) */
    uint32_t brp = 16000u / (16u * par.bitrate_k);    /* 250k -> 4 */
    CAN_BTR = (1u << 31) /* SILM */ | (0u << 24) /* SJW-1 */ | (1u << 20) /* TS2-1 */ | (12u << 16) /* TS1-1 */ | (brp - 1u);
    /* filter 0: 32-bit mask mode, mask 0 = accept all, FIFO0 */
    CAN_FMR |= 1u; CAN_FA1R &= ~1u; CAN_FS1R |= 1u; CAN_FM1R &= ~1u; CAN_FFA1R &= ~1u;
    CAN_F0R1 = 0; CAN_F0R2 = 0; CAN_FA1R |= 1u; CAN_FMR &= ~1u;
    CAN_MCR = 0;                               /* leave init: needs 11 recessive bits on RX */
    uint32_t t;
    for (t = 0; (CAN_MSR & 1u) && t < 4000000; t++) ;
    par.state = (CAN_MSR & 1u) ? 3 : 2;        /* 2 = running, 3 = stuck in init (RX not recessive) */

    for (;;) {
        par.esr = CAN_ESR; par.msr = CAN_MSR;
        if (par.state == 3 && !(CAN_MSR & 1u)) par.state = 2;
        if (CAN_RF0R & 3u) {
            volatile frame_t *f = &par.f[par.head % NBUF];
            f->ri = CAN_RI0R; f->dt = CAN_RDT0R; f->dl = CAN_RDL0R; f->dh = CAN_RDH0R;
            CAN_RF0R = 1u << 5;                /* release */
            par.head++;
        }
        if (CAN_RF0R & (1u << 4)) { par.overruns++; CAN_RF0R = 1u << 4; }
    }
}

__attribute__((naked, section(".entry"))) void entry(void)
{
    __asm volatile("ldr sp, =_estack\n bl probe_main\n b .");
}
