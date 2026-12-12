#ifndef FI_TEST_STM32G474XX_H
#define FI_TEST_STM32G474XX_H

#include <stdint.h>

typedef struct
{
    volatile uint32_t MODER;
    volatile uint32_t OTYPER;
    volatile uint32_t PUPDR;
    volatile uint32_t IDR;
    volatile uint32_t AFR[2];
} GPIO_TypeDef;

typedef struct
{
    volatile uint32_t CFGR;
    volatile uint32_t AHB2ENR;
    volatile uint32_t CCIPR;
    volatile uint32_t APB1ENR1;
    volatile uint32_t APB1RSTR1;
} RCC_TypeDef;

typedef struct
{
    volatile uint32_t CR1;
    volatile uint32_t CR2;
    volatile uint32_t TIMINGR;
    volatile uint32_t ISR;
    volatile uint32_t ICR;
    volatile uint32_t TXDR;
    volatile uint32_t RXDR;
} I2C_TypeDef;

typedef struct
{
    volatile uint32_t CR1;
    volatile uint32_t DIER;
    volatile uint32_t SR;
    volatile uint32_t EGR;
    volatile uint32_t CNT;
    volatile uint32_t PSC;
    volatile uint32_t ARR;
    volatile uint32_t CCR1;
} TIM_TypeDef;

extern GPIO_TypeDef fi_test_gpioa;
extern GPIO_TypeDef fi_test_gpiob;
extern RCC_TypeDef fi_test_rcc;
extern I2C_TypeDef fi_test_i2c1;
extern TIM_TypeDef fi_test_tim3;

#define GPIOA (&fi_test_gpioa)
#define GPIOB (&fi_test_gpiob)
#define RCC (&fi_test_rcc)
#define I2C1 (&fi_test_i2c1)
#define TIM3 (&fi_test_tim3)

#define RCC_CFGR_PPRE1 (7u << 8u)
#define RCC_AHB2ENR_GPIOAEN (1u << 0u)
#define RCC_AHB2ENR_GPIOBEN (1u << 1u)
#define RCC_CCIPR_I2C1SEL (3u << 12u)
#define RCC_APB1ENR1_I2C1EN (1u << 21u)
#define RCC_APB1RSTR1_I2C1RST (1u << 21u)
#define RCC_APB1ENR1_TIM3EN (1u << 1u)
#define TIM_CR1_CEN (1u << 0u)
#define TIM_CR1_URS (1u << 2u)
#define TIM_DIER_UIE (1u << 0u)
#define TIM_DIER_CC1IE (1u << 1u)
#define TIM_SR_UIF (1u << 0u)
#define TIM_SR_CC1IF (1u << 1u)
#define TIM_EGR_UG (1u << 0u)

#define I2C_TIMINGR_SCLL 0xFFu
#define I2C_TIMINGR_SCLH 0xFF00u
#define I2C_TIMINGR_SCLH_Pos 8u
#define I2C_TIMINGR_SCLDEL 0xF00000u
#define I2C_CR1_PE (1u << 0u)
#define I2C_CR2_RD_WRN (1u << 10u)
#define I2C_CR2_START (1u << 13u)
#define I2C_CR2_STOP (1u << 14u)
#define I2C_CR2_NBYTES_Pos 16u
#define I2C_CR2_AUTOEND (1u << 25u)

#define I2C_ISR_TXIS (1u << 1u)
#define I2C_ISR_RXNE (1u << 2u)
#define I2C_ISR_NACKF (1u << 4u)
#define I2C_ISR_STOPF (1u << 5u)
#define I2C_ISR_TC (1u << 6u)
#define I2C_ISR_BERR (1u << 8u)
#define I2C_ISR_ARLO (1u << 9u)
#define I2C_ISR_OVR (1u << 10u)
#define I2C_ISR_TIMEOUT (1u << 12u)
#define I2C_ISR_BUSY (1u << 15u)

#define I2C_ICR_NACKCF (1u << 4u)
#define I2C_ICR_STOPCF (1u << 5u)
#define I2C_ICR_BERRCF (1u << 8u)
#define I2C_ICR_ARLOCF (1u << 9u)
#define I2C_ICR_OVRCF (1u << 10u)
#define I2C_ICR_TIMOUTCF (1u << 12u)

#endif
