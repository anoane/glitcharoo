#ifndef FI_STM32_HRTIM_PERIOD_DMA_FAKE_H
#define FI_STM32_HRTIM_PERIOD_DMA_FAKE_H

#include <stdint.h>

struct fi_fake_hrtim_common
{
    uint32_t CR1;
    uint32_t CR2;
    uint32_t ISR;
    uint32_t OENR;
    uint32_t ODISR;
};

struct fi_fake_hrtim_master
{
    uint32_t MCR;
};

struct fi_fake_hrtim_timer
{
    uint32_t TIMxCR;
    uint32_t PERxR;
    uint32_t CMP1xR;
    uint32_t CMP2xR;
    uint32_t SETx1R;
    uint32_t RSTx1R;
    uint32_t SETx2R;
    uint32_t RSTx2R;
    uint32_t TIMxDIER;
    uint32_t OUTxR;
};

struct fi_fake_hrtim
{
    struct fi_fake_hrtim_common sCommonRegs;
    struct fi_fake_hrtim_master sMasterRegs;
    struct fi_fake_hrtim_timer sTimerxRegs[1];
};

struct fi_fake_rcc
{
    uint32_t APB2ENR;
    uint32_t AHB1ENR;
};

struct fi_fake_gpio
{
    uint32_t MODER;
    uint32_t IDR;
    uint32_t AFR[2];
};

struct fi_fake_dma
{
    uint32_t ISR;
    uint32_t IFCR;
};

struct fi_fake_dma_channel
{
    uint32_t CCR;
    uint32_t CNDTR;
    uint32_t CPAR;
    uint32_t CMAR;
};

struct fi_fake_dmamux_channel
{
    uint32_t CCR;
};

extern struct fi_fake_hrtim fi_test_hrtim;
extern struct fi_fake_rcc fi_test_rcc;
extern struct fi_fake_gpio fi_test_gpioa;
extern struct fi_fake_dma fi_test_dma1;
extern struct fi_fake_dma_channel fi_test_dma1_channel4;
extern struct fi_fake_dmamux_channel fi_test_dmamux1_channel3;

#define HRTIM1 (&fi_test_hrtim)
#define RCC (&fi_test_rcc)
#define GPIOA (&fi_test_gpioa)
#define DMA1 (&fi_test_dma1)
#define DMA1_Channel4 (&fi_test_dma1_channel4)
#define DMAMUX1_Channel3 (&fi_test_dmamux1_channel3)
#define DMA1_Channel4_IRQn 14

#define RCC_APB2ENR_HRTIM1EN (1u << 1u)
#define RCC_AHB1ENR_DMA1EN (1u << 2u)
#define RCC_AHB1ENR_DMAMUX1EN (1u << 3u)
#define HRTIM_ISR_DLLRDY (1u << 4u)
#define HRTIM_ISR_FLT5 (1u << 5u)
#define HRTIM_ISR_FLT6 (1u << 6u)
#define HRTIM_ISR_SYSFLT (1u << 7u)
#define HRTIM_MCR_TACEN (1u << 8u)
#define HRTIM_CR1_TAUDIS (1u << 9u)
#define HRTIM_TIMCR_CONT (1u << 10u)
#define HRTIM_TIMCR_PREEN (1u << 11u)
#define HRTIM_TIMCR_TRSTU (1u << 12u)
#define HRTIM_TIMCR_UPDGAT (15u << 16u)
#define HRTIM_SET1R_PER (1u << 1u)
#define HRTIM_RST1R_CMP1 (1u << 2u)
#define HRTIM_OENR_TA1OEN (1u << 3u)
#define HRTIM_OENR_TA2OEN (1u << 4u)
#define HRTIM_OUTR_POL2 (1u << 5u)
#define HRTIM_OUTR_FAULT2_1 (1u << 6u)
#define HRTIM_ODISR_TA1ODIS (1u << 7u)
#define HRTIM_ODISR_TA2ODIS (1u << 8u)
#define HRTIM_TIMDIER_CMP2DE (1u << 17u)
#define HRTIM_SET2R_PER (1u << 9u)
#define HRTIM_RST2R_SRT (1u << 10u)
#define HRTIM_CR2_TASWU (1u << 11u)
#define DMA_CCR_EN (1u << 0u)
#define DMA_CCR_TCIE (1u << 1u)
#define DMA_CCR_TEIE (1u << 3u)
#define DMA_CCR_DIR (1u << 4u)
#define DMA_CCR_MINC (1u << 7u)
#define DMA_CCR_PSIZE_1 (1u << 9u)
#define DMA_CCR_MSIZE_1 (1u << 11u)
#define DMA_CCR_PL_1 (1u << 13u)
#define DMA_ISR_TCIF4 (1u << 13u)
#define DMA_ISR_TEIF4 (1u << 15u)
#define DMA_IFCR_CGIF4 (1u << 12u)

uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __set_PRIMASK(uint32_t value);
void NVIC_DisableIRQ(int irq);
void NVIC_ClearPendingIRQ(int irq);
void NVIC_SetPriority(int irq, uint32_t priority);
void NVIC_EnableIRQ(int irq);
void __DSB(void);

#endif
