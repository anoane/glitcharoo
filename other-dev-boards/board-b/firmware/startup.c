#include "bsp.h"
extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss, _siccmtext, _sccmtext, _eccmtext,
    _sccm, _eccm, _enoinit;
int main(void);
void SysTick_Handler(void);
void USART3_IRQHandler(void);

/* Version 3, both programs: a processor fault first calls the program's fault_safe() (board A: the
   arm output off at once), then notes the exception and the address in the event log that survives
   the reset (health.c, EVT?, INFO?), then restarts. Version 2 of board A stopped in a loop here
   with the HRTIM still running, armed or not. */
void fault_c(uint32_t *frame);
__attribute__((naked)) void Default_Handler(void)
{
    __asm volatile("tst lr, #4      \n"
                   "ite eq          \n"
                   "mrseq r0, msp   \n"
                   "mrsne r0, psp   \n"
                   "b fault_c       \n");
}
void Reset_Handler(void)
{
    uint32_t *s = &_sidata, *d = &_sdata;
    uint32_t sp;
    /* Linker section boundaries are address markers, not C objects. */
    /* cppcheck-suppress comparePointers */
    while (d < &_edata)
        *d++ = *s++;
    /* cppcheck-suppress comparePointers */
    for (d = &_sbss; d < &_ebss;)
        *d++ = 0;
    /* cppcheck-suppress comparePointers */
    for (s = &_siccmtext, d = &_sccmtext; d < &_eccmtext;)
        *d++ = *s++; /* the legacy edge timer's code on the CCM code bus */
    /* cppcheck-suppress comparePointers */
    for (d = &_sccm; d < &_eccm;)
        *d++ = 0; /* NOLOAD acquisition ring in CPU-only CCM */
    /* version 3: paint the free RAM below the stack; INFO? counts how much of it was never touched
     * (stack_free) */
    __asm volatile("mov %0, sp" : "=r"(sp));
    for (d = &_enoinit; (uint32_t)d < sp - 64u;)
        *d++ = 0x5A5A5A5Au;
    main();
    for (;;)
    {
    }
}

#define NVEC (16 + 102)
#define VECTOR_ZERO_16 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
#define VECTOR_ZERO_8 0, 0, 0, 0, 0, 0, 0, 0
#define VECTOR_ZERO_7 0, 0, 0, 0, 0, 0, 0
typedef char usart3_vector_position_check[(USART3_IRQn == 39) ? 1 : -1];
__attribute__((section(".isr_vector"), used)) void (*const vectors[NVEC])(void) = {
    /* Core exceptions, entries 0 through 15. */
    (void (*)(void))&_estack, Reset_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, 0, 0, 0, 0, Default_Handler, Default_Handler, 0,
    Default_Handler, SysTick_Handler,
    /* Device interrupts, entries 16 through 47. */
    VECTOR_ZERO_16, VECTOR_ZERO_16,
    /* Entry 55 is USART3_IRQn 39. */
    VECTOR_ZERO_7, USART3_IRQHandler, VECTOR_ZERO_8,
    /* Entries 64 through 111. */
    VECTOR_ZERO_16, VECTOR_ZERO_16, VECTOR_ZERO_16,
    /* Entries 112 through 117. */
    0, 0, 0, 0, 0, 0};
