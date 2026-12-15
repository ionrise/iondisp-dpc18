/* stm32f2.h - the few STM32F205 registers this firmware uses (bare addresses, no CMSIS). */
#ifndef STM32F2_H
#define STM32F2_H
#include <stdint.h>

#define REG32(a) (*(volatile uint32_t *)(a))

/* ---- RCC ---- */
#define RCC_CR        REG32(0x40023800u)
#define RCC_PLLCFGR   REG32(0x40023804u)
#define RCC_CFGR      REG32(0x40023808u)
#define RCC_AHB1RSTR  REG32(0x40023810u)
#define RCC_APB1RSTR  REG32(0x40023820u)
#define RCC_AHB1ENR   REG32(0x40023830u)
#define RCC_APB1ENR   REG32(0x40023840u)
#define RCC_APB2ENR   REG32(0x40023844u)
#define RCC_CSR       REG32(0x40023874u)
#define RCC_CSR_RMVF  (1u << 24)
#define RCC_CSR_SFTRSTF (1u << 28)
#define RCC_CSR_IWDGRSTF (1u << 29)

/* ---- flash ---- */
#define FLASH_ACR     REG32(0x40023C00u)
#define FLASH_KEYR    REG32(0x40023C04u)
#define FLASH_SR      REG32(0x40023C0Cu)
#define FLASH_CR      REG32(0x40023C10u)
#define FLASH_KEY1    0x45670123u
#define FLASH_KEY2    0xCDEF89ABu
#define FLASH_SR_BSY  (1u << 16)
#define FLASH_SR_ERR  0xF2u            /* OPERR | WRPERR | PGAERR | PGPERR | PGSERR */
#define FLASH_CR_PG   (1u << 0)
#define FLASH_CR_SER  (1u << 1)
#define FLASH_CR_PSIZE32 (2u << 8)
#define FLASH_CR_STRT (1u << 16)
#define FLASH_CR_LOCK (1u << 31)

/* ---- independent watchdog ---- */
#define IWDG_KR       REG32(0x40003000u)
#define IWDG_PR       REG32(0x40003004u)
#define IWDG_RLR      REG32(0x40003008u)

/* ---- ADC1 ---- */
#define ADC1_SR       REG32(0x40012000u)
#define ADC1_CR1      REG32(0x40012004u)
#define ADC1_CR2      REG32(0x40012008u)
#define ADC1_SMPR2    REG32(0x40012010u)
#define ADC1_SQR1     REG32(0x4001202Cu)
#define ADC1_SQR3     REG32(0x40012034u)
#define ADC1_DR       REG32(0x4001204Cu)
#define ADC_CCR       REG32(0x40012304u)

/* ---- TIM3 (backlight PWM on PA7 = CH2) ---- */
#define TIM3_CR1      REG32(0x40000400u)
#define TIM3_EGR      REG32(0x40000414u)
#define TIM3_CCMR1    REG32(0x40000418u)
#define TIM3_CCER     REG32(0x40000420u)
#define TIM3_PSC      REG32(0x40000428u)
#define TIM3_ARR      REG32(0x4000042Cu)
#define TIM3_CCR2     REG32(0x40000438u)

/* ---- bxCAN1 ---- */
#define CAN1_BASE     0x40006400u
#define CAN_MCR       REG32(CAN1_BASE + 0x000)
#define CAN_MSR       REG32(CAN1_BASE + 0x004)
#define CAN_TSR       REG32(CAN1_BASE + 0x008)
#define CAN_RF0R      REG32(CAN1_BASE + 0x00C)
#define CAN_RF1R      REG32(CAN1_BASE + 0x010)
#define CAN_IER       REG32(CAN1_BASE + 0x014)
#define CAN_ESR       REG32(CAN1_BASE + 0x018)
#define CAN_BTR       REG32(CAN1_BASE + 0x01C)
#define CAN_TIR(m)    REG32(CAN1_BASE + 0x180 + 16 * (m))
#define CAN_TDTR(m)   REG32(CAN1_BASE + 0x184 + 16 * (m))
#define CAN_TDLR(m)   REG32(CAN1_BASE + 0x188 + 16 * (m))
#define CAN_TDHR(m)   REG32(CAN1_BASE + 0x18C + 16 * (m))
#define CAN_RIR(f)    REG32(CAN1_BASE + 0x1B0 + 16 * (f))
#define CAN_RDTR(f)   REG32(CAN1_BASE + 0x1B4 + 16 * (f))
#define CAN_RDLR(f)   REG32(CAN1_BASE + 0x1B8 + 16 * (f))
#define CAN_RDHR(f)   REG32(CAN1_BASE + 0x1BC + 16 * (f))
#define CAN_FMR       REG32(CAN1_BASE + 0x200)
#define CAN_FM1R      REG32(CAN1_BASE + 0x204)
#define CAN_FS1R      REG32(CAN1_BASE + 0x20C)
#define CAN_FFA1R     REG32(CAN1_BASE + 0x214)
#define CAN_FA1R      REG32(CAN1_BASE + 0x21C)
#define CAN_FR1(n)    REG32(CAN1_BASE + 0x240 + 8 * (n))
#define CAN_FR2(n)    REG32(CAN1_BASE + 0x244 + 8 * (n))
#define CAN1_RX0_IRQn 20

/* ---- core ---- */
#define SYST_CSR      REG32(0xE000E010u)
#define SYST_RVR      REG32(0xE000E014u)
#define SYST_CVR      REG32(0xE000E018u)
#define SCB_VTOR      REG32(0xE000ED08u)
#define SCB_AIRCR     REG32(0xE000ED0Cu)
#define NVIC_ISER(n)  REG32(0xE000E100u + 4 * (n))
#define NVIC_ICER(n)  REG32(0xE000E180u + 4 * (n))
#define NVIC_ICPR(n)  REG32(0xE000E280u + 4 * (n))

#define UID_BASE      0x1FFF7A10u

static inline void irq_disable(void) { __asm volatile("cpsid i" ::: "memory"); }
static inline void irq_enable(void)  { __asm volatile("cpsie i" ::: "memory"); }

#endif
