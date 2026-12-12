/* Host USART3 register model: malformed or overflowing lines must not run. */
#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define BSP_H
#define HCLK_HZ 170000000u
#define USART_ISR_RXNE 0x01u
#define USART_ISR_ORE 0x02u
#define USART_ISR_FE 0x04u
#define USART_ISR_NE 0x08u
#define USART_ISR_TC 0x10u
#define USART_ISR_TXE 0x20u
#define USART_ICR_ORECF 0x01u
#define USART_ICR_FECF 0x02u
#define USART_ICR_NECF 0x04u
#define RCC_APB1ENR1_USART3EN 0x01u
#define USART_CR1_UE 0x01u
#define USART_CR1_TE 0x02u
#define USART_CR1_RE 0x04u
#define USART_CR1_RXNEIE 0x08u
#define USART3_IRQn 39

typedef struct
{
    volatile uint32_t ISR;
    volatile uint32_t RDR;
    volatile uint32_t ICR;
    volatile uint32_t BRR;
    volatile uint32_t CR1;
    volatile uint32_t TDR;
} USART_TypeDef;
typedef struct
{
    volatile uint32_t APB1ENR1;
} RCC_TypeDef;
typedef struct
{
    uint32_t unused;
} GPIO_TypeDef;

static USART_TypeDef usart_registers;
static RCC_TypeDef rcc_registers;
static GPIO_TypeDef gpio_b_registers;
static GPIO_TypeDef gpio_c_registers;
static uint32_t interrupt_mask;
static int interrupt_enabled_count;
volatile uint32_t cnt_rxerr;
volatile uint32_t cnt_err;
volatile uint32_t cnt_unknown;

#define USART3 (&usart_registers)
#define RCC (&rcc_registers)
#define GPIOB (&gpio_b_registers)
#define GPIOC (&gpio_c_registers)

int eq(const char *left, const char *right);

uint32_t __get_PRIMASK(void)
{
    return interrupt_mask;
}

void __disable_irq(void)
{
    interrupt_mask = 1u;
}

void __enable_irq(void)
{
    interrupt_mask = 0u;
}

void NVIC_EnableIRQ(int irq)
{
    assert(irq == USART3_IRQn);
    ++interrupt_enabled_count;
}

void pin_mode(GPIO_TypeDef *port, int pin, int mode, int alternate)
{
    (void)port;
    (void)pin;
    (void)mode;
    (void)alternate;
}

void pin_pull(GPIO_TypeDef *port, int pin, int pull)
{
    (void)port;
    (void)pin;
    (void)pull;
}

#include "../uart.c"

static void reset_uart(void)
{
    (void)&gpio_b_registers;
    (void)&gpio_c_registers;
    assert(gpio_b_registers.unused == 0u);
    assert(gpio_c_registers.unused == 0u);
    (void)memset(&usart_registers, 0, sizeof usart_registers);
    (void)memset(&rcc_registers, 0, sizeof rcc_registers);
    interrupt_mask = 0u;
    cnt_rxerr = 0u;
    uart_init();
    assert(interrupt_enabled_count > 0);
}

static void inject(uint8_t value, uint32_t errors)
{
    USART3->ISR = USART_ISR_RXNE | errors;
    USART3->RDR = value;
    USART3_IRQHandler();
}

static void inject_text(const char *value)
{
    while (*value != '\0')
    {
        inject((uint8_t)*value, 0u);
        ++value;
    }
}

static void expect_line(char *command, int capacity, int expected)
{
    int observed = uart_line(command, capacity);

    assert(observed == expected);
}

static void test_short_and_crlf(void)
{
    char command[128];

    reset_uart();
    inject_text("STATUS?\r\nSTOP\n");
    expect_line(command, (int)sizeof command, 1);
    assert(strcmp(command, "STATUS?") == 0);
    expect_line(command, (int)sizeof command, 1);
    assert(strcmp(command, "STOP") == 0);
    expect_line(command, (int)sizeof command, 0);
    assert(cnt_rxerr == 0u);
}

static void test_terminal_cr_only(void)
{
    char command[128];

    reset_uart();
    inject_text("FI_US_R\rUN_UNWIRED 1 2048 331 351 -60 198 150 3 100\n");
    expect_line(command, (int)sizeof command, 0);
    assert(cnt_rxerr == 1u);
    inject_text("STOP\n");
    expect_line(command, (int)sizeof command, 1);
    assert(strcmp(command, "STOP") == 0);

    reset_uart();
    inject_text("STOP\rJUNK\n");
    expect_line(command, (int)sizeof command, 0);
    assert(cnt_rxerr == 1u);
    inject_text("STATUS?\n");
    expect_line(command, (int)sizeof command, 1);
    assert(strcmp(command, "STATUS?") == 0);

    reset_uart();
    inject_text("STOP\r\r\n");
    expect_line(command, (int)sizeof command, 0);
    assert(cnt_rxerr == 1u);
    inject_text("STOP\r");
    expect_line(command, (int)sizeof command, 0);
    inject_text("\nSTATUS?\n");
    expect_line(command, (int)sizeof command, 1);
    assert(strcmp(command, "STOP") == 0);
    expect_line(command, (int)sizeof command, 1);
    assert(strcmp(command, "STATUS?") == 0);
}

static void test_overlong_valid_prefix(void)
{
    static const char prefix[] = "FI_US_RUN_UNWIRED 1 2048 331 351 -60 198 150 3 100";
    char command[128];
    size_t index;

    reset_uart();
    inject_text(prefix);
    for (index = sizeof prefix - 1u; index < 127u; ++index)
        inject((uint8_t)' ', 0u);
    inject_text("EXTRA\n");
    expect_line(command, (int)sizeof command, 0);
    assert(cnt_rxerr == 1u);
    inject_text("STATUS?\n");
    expect_line(command, (int)sizeof command, 1);
    assert(strcmp(command, "STATUS?") == 0);
}

static void test_ring_saturation_and_recovery(void)
{
    char command[128];
    unsigned index;

    reset_uart();
    for (index = 0u; index < 255u; ++index)
        inject((uint8_t)'A', 0u);
    inject((uint8_t)'B', 0u);
    inject((uint8_t)'\n', 0u);
    expect_line(command, (int)sizeof command, 0);
    assert(cnt_rxerr == 1u);
    inject_text("STOP\n");
    expect_line(command, (int)sizeof command, 1);
    assert(strcmp(command, "STOP") == 0);

    reset_uart();
    inject_text("FI_US_RUN_UNWIRED 1 2048 331 351 -60 198 150 3 100 ");
    expect_line(command, (int)sizeof command, 0);
    for (index = 0u; index < 230u; ++index)
        inject((uint8_t)'X', 0u);
    inject((uint8_t)'\n', 0u);
    expect_line(command, (int)sizeof command, 0);
    assert(cnt_rxerr >= 1u);
    inject_text("STATUS?\n");
    expect_line(command, (int)sizeof command, 1);
    assert(strcmp(command, "STATUS?") == 0);
}

static void test_length_and_invalid_character(void)
{
    char command[128];
    char small[4];
    unsigned index;

    reset_uart();
    for (index = 0u; index < 127u; ++index)
        inject((uint8_t)'Q', 0u);
    inject((uint8_t)'\n', 0u);
    expect_line(command, (int)sizeof command, 1);
    assert(strlen(command) == 127u);
    for (index = 0u; index < 128u; ++index)
        inject((uint8_t)'Q', 0u);
    inject((uint8_t)'\n', 0u);
    expect_line(command, (int)sizeof command, 0);
    assert(cnt_rxerr == 1u);
    inject_text("STOP\n");
    expect_line(small, (int)sizeof small, 0);
    assert(cnt_rxerr == 2u);
    inject_text("GO\n");
    expect_line(small, (int)sizeof small, 1);
    assert(strcmp(small, "GO") == 0);

    reset_uart();
    inject_text("ST");
    inject(0u, 0u);
    inject_text("OP\n");
    expect_line(command, (int)sizeof command, 0);
    inject_text("STOP\n");
    expect_line(command, (int)sizeof command, 1);
    assert(strcmp(command, "STOP") == 0);
}

static void test_hardware_error(void)
{
    char command[128];

    reset_uart();
    inject_text("STOP");
    inject((uint8_t)'X', USART_ISR_FE);
    inject_text("\n");
    expect_line(command, (int)sizeof command, 0);
    assert(cnt_rxerr == 1u);
    inject_text("STATUS?\n");
    expect_line(command, (int)sizeof command, 1);
    assert(strcmp(command, "STATUS?") == 0);
}

int main(void)
{
    test_short_and_crlf();
    test_terminal_cr_only();
    test_overlong_valid_prefix();
    test_ring_saturation_and_recovery();
    test_length_and_invalid_character();
    test_hardware_error();
    puts("USART3 complete-line admission tests passed");
    return 0;
}
