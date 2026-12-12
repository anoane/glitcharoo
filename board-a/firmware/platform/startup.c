#include "bsp.h"
extern uint32_t _estack, _sidata, _sdata, _edata, _sbss, _ebss, _siccm, _sccm, _eccm, _enoinit;
int main(void);
void SysTick_Handler(void);
void USART3_IRQHandler(void);
#if defined(BOARD_A_FI_US_DEV)
void TIM3_IRQHandler(void);
#endif
#if defined(BOARD_A_FI_PERIOD_DMA)
void DMA1_Channel4_IRQHandler(void);
#endif

/* Version 3, both programs: a processor fault first calls the program's fault_safe() (board A: the
   arm output off at once), then notes the exception and the address in the event log that survives
   the reset (health.c, EVT?, INFO?), then restarts. Version 2 of board A stopped in a loop here
   with the HRTIM still running, armed or not. */
void fault_c(const uint32_t *frame);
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
    while (d < &_edata)
        *d++ = *s++;
    for (d = &_sbss; d < &_ebss;)
        *d++ = 0;
    for (s = &_siccm, d = &_sccm; d < &_eccm;)
        *d++ = *s++; /* the code that runs from the RAM on the code bus */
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
typedef char usart3_vector_position_check[(USART3_IRQn == 39) ? 1 : -1];
#if defined(BOARD_A_FI_US_DEV)
typedef char tim3_vector_position_check[(TIM3_IRQn == 29) ? 1 : -1];
#endif
#if defined(BOARD_A_FI_PERIOD_DMA)
typedef char dma1_channel4_vector_position_check[(DMA1_Channel4_IRQn == 14) ? 1 : -1];
#endif
#define VECTOR_ZERO_16 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
#define VECTOR_ZERO_8 0, 0, 0, 0, 0, 0, 0, 0
#define VECTOR_ZERO_7 0, 0, 0, 0, 0, 0, 0
#define VECTOR_ZERO_5 0, 0, 0, 0, 0
__attribute__((section(".isr_vector"), used)) void (*const vectors[NVEC])(void) = {
    /* Core exceptions, entries 0 through 15. */
    (void (*)(void))&_estack, Reset_Handler, Default_Handler, Default_Handler, Default_Handler,
    Default_Handler, Default_Handler, 0, 0, 0, 0, Default_Handler, Default_Handler, 0,
    Default_Handler, SysTick_Handler,
/* Device interrupts, entries 16 through 47. */
#if defined(BOARD_A_FI_PERIOD_DMA)
    VECTOR_ZERO_8, VECTOR_ZERO_5, 0, DMA1_Channel4_IRQHandler, 0,
#else
    VECTOR_ZERO_16,
#endif
#if defined(BOARD_A_FI_US_DEV)
    VECTOR_ZERO_8, VECTOR_ZERO_5, TIM3_IRQHandler, 0, 0,
#else
    VECTOR_ZERO_16,
#endif
    /* Entry 55 is USART3_IRQn 39. */
    VECTOR_ZERO_7, USART3_IRQHandler, VECTOR_ZERO_8,
    /* Entries 64 through 111. */
    VECTOR_ZERO_16, VECTOR_ZERO_16, VECTOR_ZERO_16,
    /* Entries 112 through 117. */
    0, 0, 0, 0, 0, 0};
