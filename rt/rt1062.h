/*
 * rt1062.h - bare register definitions for the i.MX RT1060-family chip on the second DPC18 board
 * (the one Bafang's file DPC18CP13011.0 HW1.4 runs on). Only what the port uses; addresses from NXP's
 * MIMXRT1062.h / reference manual. No CMSIS.
 */
#ifndef RT1062_H
#define RT1062_H
#include <stdint.h>

#ifndef PLAT_RT
#define PLAT_RT 1
#endif

#define REG32(a) (*(volatile uint32_t *)(a))
#define REG16(a) (*(volatile uint16_t *)(a))

/* ---- core ---- */
#define SYST_CSR   REG32(0xE000E010u)
#define SYST_RVR   REG32(0xE000E014u)
#define SYST_CVR   REG32(0xE000E018u)
#define SCB_ICSR   REG32(0xE000ED04u)
#define SCB_VTOR   REG32(0xE000ED08u)
#define SCB_AIRCR  REG32(0xE000ED0Cu)
#define SCB_CCR    REG32(0xE000ED14u)
#define SCB_SHCSR  REG32(0xE000ED24u)
#define SCB_ICIALLU REG32(0xE000EF50u)
#define DEMCR      REG32(0xE000EDFCu)
#define DWT_CTRL   REG32(0xE0001000u)
#define DWT_CYCCNT REG32(0xE0001004u)
#define NVIC_ISER(n) REG32(0xE000E100u + 4u * (n))
#define NVIC_ICER(n) REG32(0xE000E180u + 4u * (n))
#define NVIC_ICPR(n) REG32(0xE000E280u + 4u * (n))
#define NVIC_IPR8(n) (*(volatile uint8_t *)(0xE000E400u + (n)))

static inline void irq_disable(void) { __asm volatile("cpsid i" ::: "memory"); }
static inline void irq_enable(void)  { __asm volatile("cpsie i" ::: "memory"); }
static inline void dsb(void) { __asm volatile("dsb 0xF" ::: "memory"); }
static inline void isb(void) { __asm volatile("isb 0xF" ::: "memory"); }

#define CAN2_IRQn  37

/* ---- CCM ---- */
#define CCM_BASE   0x400FC000u
#define CCM_CSCMR2 REG32(CCM_BASE + 0x20u)   /* CAN_CLK_SEL [9:8], CAN_CLK_PODF [7:2] */
#define CCM_CSCDR2 REG32(CCM_BASE + 0x48u)   /* LPI2C_CLK_SEL [18], LPI2C_CLK_PODF [24:19] */
#define CCM_CCGR(n) REG32(CCM_BASE + 0x68u + 4u * (n))
static inline void ccm_gate_on(unsigned reg, unsigned cg) { CCM_CCGR(reg) |= 3u << (2u * cg); }

/* ---- SRC (reset cause), SNVS low-power GPR (survives a warm reset) ---- */
#define SRC_SRSR   REG32(0x400F8008u)        /* 1 = POR, 2 = lockup/sysresetreq, 0x10 = WDOG1/2, 0x80 = RTWDOG */
#define SNVS_LPGPR(n) REG32(0x400D4100u + 4u * (n))

/* ---- watchdogs ---- */
#define WDOG1_WCR  REG16(0x400B8000u)
#define WDOG1_WSR  REG16(0x400B8002u)
#define WDOG1_WMCR REG16(0x400B8008u)
#define WDOG2_WMCR REG16(0x400D0008u)
#define RTWDOG_CS    REG32(0x400BC000u)
#define RTWDOG_CNT   REG32(0x400BC004u)
#define RTWDOG_TOVAL REG32(0x400BC008u)

/* ---- IOMUXC ---- */
#define IOMUXC_GPR(n) REG32(0x400AC000u + 4u * (n))
static inline void iomux(uint32_t mux, uint32_t mode, uint32_t inp, uint32_t daisy, uint32_t cfg, uint32_t pad, int sion) {
    REG32(mux) = mode | (sion ? 0x10u : 0u);
    if (inp) REG32(inp) = daisy;
    REG32(cfg) = pad;
}
/* pad settings as Bafang uses them */
#define PAD_OUT      0x10B0u     /* keeper, 100 MHz, DSE 6 */
#define PAD_LCD      0x30B0u
#define PAD_PULLUP   0x1B0B0u    /* hysteresis, 100k pull-up */
#define PAD_I2C      0x38B0u     /* open drain */

/* ---- GPIO1..3 ---- */
typedef struct { volatile uint32_t DR, GDIR, PSR, ICR1, ICR2, IMR, ISR, EDGE_SEL; uint32_t r[25]; volatile uint32_t DR_SET, DR_CLR, DR_TOGGLE; } gpio_t;
#define GPIO1 ((gpio_t *)0x401B8000u)
#define GPIO2 ((gpio_t *)0x401BC000u)
#define GPIO3 ((gpio_t *)0x401C0000u)

/* ---- FlexCAN2 ---- */
#define CAN2_BASE   0x401D4000u
#define CAN_MCR     REG32(CAN2_BASE + 0x00u)
#define CAN_CTRL1   REG32(CAN2_BASE + 0x04u)
#define CAN_TIMER   REG32(CAN2_BASE + 0x08u)
#define CAN_RXMGMASK REG32(CAN2_BASE + 0x10u)
#define CAN_RX14MASK REG32(CAN2_BASE + 0x14u)
#define CAN_RX15MASK REG32(CAN2_BASE + 0x18u)
#define CAN_ECR     REG32(CAN2_BASE + 0x1Cu)
#define CAN_ESR1    REG32(CAN2_BASE + 0x20u)
#define CAN_IMASK1  REG32(CAN2_BASE + 0x28u)
#define CAN_IFLAG1  REG32(CAN2_BASE + 0x30u)
#define CAN_CTRL2   REG32(CAN2_BASE + 0x34u)
#define CAN_RXFGMASK REG32(CAN2_BASE + 0x48u)
#define CAN_MB(n, w) REG32(CAN2_BASE + 0x80u + 16u * (n) + 4u * (w))   /* w: 0 CS, 1 ID, 2 data 0-3, 3 data 4-7 */
#define CAN_RXIMR(n) REG32(CAN2_BASE + 0x880u + 4u * (n))

/* ---- LPI2C3 ---- */
#define I2C_BASE    0x403F8000u
#define I2C_MCR     REG32(I2C_BASE + 0x10u)
#define I2C_MSR     REG32(I2C_BASE + 0x14u)
#define I2C_MCFGR1  REG32(I2C_BASE + 0x24u)
#define I2C_MCFGR2  REG32(I2C_BASE + 0x28u)
#define I2C_MCCR0   REG32(I2C_BASE + 0x48u)
#define I2C_MFCR    REG32(I2C_BASE + 0x58u)
#define I2C_MFSR    REG32(I2C_BASE + 0x5Cu)
#define I2C_MTDR    REG32(I2C_BASE + 0x60u)
#define I2C_MRDR    REG32(I2C_BASE + 0x70u)

/* ---- ADC1 ---- */
#define ADC1_HC0   REG32(0x400C4000u)
#define ADC1_HS    REG32(0x400C4020u)
#define ADC1_R0    REG32(0x400C4024u)
#define ADC1_CFG   REG32(0x400C4044u)
#define ADC1_GC    REG32(0x400C4048u)
#define ADC1_GS    REG32(0x400C404Cu)
#define ADC1_DR    ADC1_R0              /* name used by the shared code (il_random) */

/* ---- eFlexPWM4, submodule 2 ---- */
#define PWM4_BASE  0x403E8000u
#define PWM_SM(n, off) REG16(PWM4_BASE + 0x60u * (n) + (off))
#define PWM_SM_INIT   0x02u
#define PWM_SM_CTRL2  0x04u
#define PWM_SM_CTRL   0x06u
#define PWM_SM_VAL0   0x0Au
#define PWM_SM_VAL1   0x0Eu
#define PWM_SM_VAL2   0x12u
#define PWM_SM_VAL3   0x16u
#define PWM_SM_OCTRL  0x22u
#define PWM_SM_DISMAP0 0x2Cu
#define PWM_SM_DISMAP1 0x2Eu
#define PWM_OUTEN  REG16(PWM4_BASE + 0x180u)
#define PWM_MCTRL  REG16(PWM4_BASE + 0x188u)

/* ---- OCOTP (unique ID) ---- */
#define OCOTP_CFG0 REG32(0x401F4410u)
#define OCOTP_CFG1 REG32(0x401F4420u)

#endif
