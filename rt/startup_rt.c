/*
 * startup_rt.c - Cortex-M7 start-up for the RT build. Bafang's updater jumps to the vector table at the start of
 * the app area (0x60080000, XIP flash) with the stack pointer from its first word.
 *
 * Reset_Handler first sets the FlexRAM banks exactly as Bafang's app does (ITCM 128 KB, DTCM 128 KB, OCRAM
 * 256 KB) before touching RAM, then copies .data, clears .bss, turns the instruction cache on and runs main().
 * Every fault ends in fault_handler() (system_rt.c), which hands the display back to Bafang's updater.
 */
#include <stdint.h>
#include "rt1062.h"
#pragma GCC diagnostic ignored "-Woverride-init"

extern uint32_t _sidata, _sdata, _edata, _sbss, _ebss, _estack;
extern void (*const vector_table[])(void);
int main(void);
void fault_handler(void);

static void icache_on(void) {
    if (SCB_CCR & (1u << 17)) return;
    dsb(); isb();
    SCB_ICIALLU = 0;
    dsb(); isb();
    SCB_CCR |= 1u << 17;
    dsb(); isb();
}

__attribute__((naked, noreturn)) void Reset_Handler(void) {
    __asm volatile(
        "cpsid i\n"
        "ldr r0, =0x400AC044\n"      /* IOMUXC_GPR17: FlexRAM bank config */
        "ldr r1, =0x55AFFA55\n"
        "str r1, [r0]\n"
        "ldr r0, =0x400AC040\n"      /* IOMUXC_GPR16: use GPR17, ITCM + DTCM on (Bafang's value) */
        "ldr r1, =0x00200007\n"
        "str r1, [r0]\n"
        "dsb\n isb\n"
        "ldr r0, =_estack\n"
        "mov sp, r0\n"
        "b reset_c\n");
}

__attribute__((used, noreturn)) void reset_c(void) {
    SCB_VTOR = (uint32_t)vector_table;
    uint32_t *src = &_sidata, *dst = &_sdata;
    while (dst < &_edata) *dst++ = *src++;
    for (dst = &_sbss; dst < &_ebss;) *dst++ = 0;
    for (int i = 0; i < 8; i++) { NVIC_ICER(i) = 0xFFFFFFFFu; NVIC_ICPR(i) = 0xFFFFFFFFu; }   /* updater leftovers */
    icache_on();
    irq_enable();
    main();
    for (;;) {}
}

__attribute__((naked)) void Default_Handler(void) { __asm volatile("b fault_handler"); }
__attribute__((naked)) void HardFault_Handler(void) { __asm volatile("b fault_handler"); }

#define WEAK __attribute__((weak, alias("Default_Handler")))
void NMI_Handler(void) WEAK;
void MemManage_Handler(void) WEAK;
void BusFault_Handler(void) WEAK;
void UsageFault_Handler(void) WEAK;
void SVC_Handler(void) WEAK;
void PendSV_Handler(void) WEAK;
void SysTick_Handler(void) WEAK;
void CAN2_IRQHandler(void) WEAK;

__attribute__((section(".isr_vector"), used))
void (*const vector_table[16 + 160])(void) = {
    (void (*)(void))(&_estack),
    Reset_Handler, NMI_Handler, HardFault_Handler, MemManage_Handler,
    BusFault_Handler, UsageFault_Handler, 0, 0, 0, 0,
    SVC_Handler, 0, 0, PendSV_Handler, SysTick_Handler,
    [16 ... 16 + 159] = Default_Handler,
    [16 + CAN2_IRQn] = CAN2_IRQHandler,
};
