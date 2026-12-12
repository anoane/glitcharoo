#include "fi_stm32_i2c1.h"
#include "stm32g474xx.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

GPIO_TypeDef fi_test_gpioa;
GPIO_TypeDef fi_test_gpiob;
RCC_TypeDef fi_test_rcc;
I2C_TypeDef fi_test_i2c1;

/* Field-valid register fixture only; it is not a qualified bus-speed setting. */
#define TIMING_FIELDS_TEST 0x20400A0Au

static void reset_registers(void)
{
    (void)memset(&fi_test_gpioa, 0, sizeof(fi_test_gpioa));
    (void)memset(&fi_test_gpiob, 0, sizeof(fi_test_gpiob));
    (void)memset(&fi_test_rcc, 0, sizeof(fi_test_rcc));
    (void)memset(&fi_test_i2c1, 0, sizeof(fi_test_i2c1));
}

static void open_requires_idle_pullups(void)
{
    struct fi_i2c1_bus bus;
    struct fi_i2c1_bus other;

    reset_registers();
    assert(fi_stm32_i2c1_open(NULL, TIMING_FIELDS_TEST, 1000u) == FI_I2C1_NULL);
    assert(fi_stm32_i2c1_open(&bus, 0u, 1000u) == FI_I2C1_PARAMETER);
    assert(fi_stm32_i2c1_open(&bus, TIMING_FIELDS_TEST, 999u) == FI_I2C1_PARAMETER);
    assert(fi_stm32_i2c1_open(&bus, TIMING_FIELDS_TEST, 1000u) == FI_I2C1_BUSY);
    GPIOA->IDR = 1u << 15u;
    GPIOB->IDR = 1u << 7u;
    assert(fi_stm32_i2c1_open(&bus, TIMING_FIELDS_TEST, 1000u) == FI_I2C1_OK);
    assert(bus.active == 1u);
    assert((GPIOA->MODER & (3u << 30u)) == (2u << 30u));
    assert((GPIOB->MODER & (3u << 14u)) == (2u << 14u));
    assert((GPIOA->OTYPER & (1u << 15u)) != 0u);
    assert((GPIOB->OTYPER & (1u << 7u)) != 0u);
    assert((I2C1->CR1 & I2C_CR1_PE) != 0u);
    assert(fi_stm32_i2c1_open(&other, TIMING_FIELDS_TEST, 1000u) == FI_I2C1_BUSY);
    fi_stm32_i2c1_close(&bus);
    assert(bus.active == 0u);
    assert((GPIOA->MODER & (3u << 30u)) == 0u);
    assert((GPIOB->MODER & (3u << 14u)) == 0u);
}

static void bounded_write_and_read(void)
{
    struct fi_i2c1_bus bus;
    struct fi_i2c1_register target;
    uint8_t message[3];
    uint8_t reply[3];

    reset_registers();
    GPIOA->IDR = 1u << 15u;
    GPIOB->IDR = 1u << 7u;
    assert(fi_stm32_i2c1_open(&bus, TIMING_FIELDS_TEST, 1000u) == FI_I2C1_OK);
    message[0] = 0x21u;
    message[1] = 0x34u;
    message[2] = 0x12u;
    assert(fi_stm32_i2c1_write(&bus, 2u, message, 3u) == FI_I2C1_PARAMETER);
    assert(fi_stm32_i2c1_write(&bus, 0x40u, message, 0u) == FI_I2C1_PARAMETER);
    I2C1->ISR = I2C_ISR_TXIS | I2C_ISR_STOPF;
    assert(fi_stm32_i2c1_write(&bus, 0x40u, message, 3u) == FI_I2C1_OK);
    assert(I2C1->TXDR == 0x12u);
    assert((I2C1->CR2 & I2C_CR2_START) != 0u);
    assert((I2C1->CR2 & I2C_CR2_AUTOEND) != 0u);
    assert((I2C1->CR2 & I2C_CR2_RD_WRN) == 0u);
    target.address_7bit = 0x40u;
    target.command = 0x8Bu;
    I2C1->RXDR = 0x5Au;
    I2C1->ISR = I2C_ISR_TXIS | I2C_ISR_TC | I2C_ISR_RXNE | I2C_ISR_STOPF;
    assert(fi_stm32_i2c1_read_register(&bus, &target, reply, 3u) == FI_I2C1_OK);
    assert(I2C1->TXDR == target.command);
    assert(reply[0] == 0x5Au && reply[1] == 0x5Au && reply[2] == 0x5Au);
    assert((I2C1->CR2 & I2C_CR2_RD_WRN) != 0u);
    fi_stm32_i2c1_close(&bus);
}

static void error_paths_are_bounded(void)
{
    struct fi_i2c1_bus bus;
    uint8_t message[1];

    reset_registers();
    GPIOA->IDR = 1u << 15u;
    GPIOB->IDR = 1u << 7u;
    assert(fi_stm32_i2c1_open(&bus, TIMING_FIELDS_TEST, 1000u) == FI_I2C1_OK);
    message[0] = 0xAAu;
    I2C1->ISR = I2C_ISR_NACKF | I2C_ISR_TXIS | I2C_ISR_STOPF;
    assert(fi_stm32_i2c1_write(&bus, 0x40u, message, 1u) == FI_I2C1_NACK);
    I2C1->ISR = I2C_ISR_BERR | I2C_ISR_TXIS | I2C_ISR_STOPF;
    assert(fi_stm32_i2c1_write(&bus, 0x40u, message, 1u) == FI_I2C1_BUS_ERROR);
    I2C1->ISR = 0u;
    assert(fi_stm32_i2c1_write(&bus, 0x40u, message, 1u) == FI_I2C1_TIMEOUT);
    I2C1->ISR = I2C_ISR_BUSY;
    assert(fi_stm32_i2c1_write(&bus, 0x40u, message, 1u) == FI_I2C1_BUSY);
    fi_stm32_i2c1_close(&bus);
}

int main(void)
{
    open_requires_idle_pullups();
    bounded_write_and_read();
    error_paths_are_bounded();
    (void)puts("fi_stm32_i2c1 register tests passed");
    return 0;
}
