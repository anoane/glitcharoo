#include "bsp.h"

uint32_t SystemCoreClock = HCLK_HZ;
const char *clk_name = "HSI";
const char *rst_name = "POR";
static volatile uint32_t ms_ticks;

extern void tick_1ms(uint32_t now);     /* provided by each main.c */
void SysTick_Handler(void)                      /* version 3: the longest tick is kept (CNT?: tick_max_us) */
{
    uint32_t c = DWT->CYCCNT;
    ms_ticks++; tick_1ms(ms_ticks);
    c = DWT->CYCCNT - c; if (c > tick_max_cyc) tick_max_cyc = c;
}
uint32_t millis(void) { return ms_ticks; }

void delay_us(uint32_t us)
{
    uint32_t t0 = DWT->CYCCNT, n = us * (HCLK_HZ / 1000000u);
    while ((uint32_t)(DWT->CYCCNT - t0) < n) { }
}
void delay_ms(uint32_t ms) { while (ms--) delay_us(1000); }

uint64_t udiv64(uint64_t n, uint32_t d)          /* no library division: shift and subtract */
{
    uint64_t q = 0, r = 0;
    int i;
    if (!d) return 0;
    for (i = 63; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1u);
        if (r >= d) { r -= d; q |= (uint64_t)1 << i; }
    }
    return q;
}

void pin_mode(GPIO_TypeDef *p, int n, int mode, int af)
{
    if (mode == 2) p->AFR[n >> 3] = (p->AFR[n >> 3] & ~(0xFu << ((n & 7) * 4))) | ((uint32_t)af << ((n & 7) * 4));
    p->OSPEEDR |= 3u << (n * 2);
    p->MODER = (p->MODER & ~(3u << (n * 2))) | ((uint32_t)mode << (n * 2));
}
void pin_pull(GPIO_TypeDef *p, int n, int pull) { p->PUPDR = (p->PUPDR & ~(3u << (n * 2))) | ((uint32_t)pull << (n * 2)); }
void pin_od(GPIO_TypeDef *p, int n, int od) { p->OTYPER = (p->OTYPER & ~(1u << n)) | ((uint32_t)od << n); }
int  pin_read(GPIO_TypeDef *p, int n) { return (p->IDR >> n) & 1u; }
void pin_write(GPIO_TypeDef *p, int n, int v) { p->BSRR = v ? (1u << n) : (1u << (n + 16)); }
const char *pin_mode_name(GPIO_TypeDef *p, int n)
{
    static char af[5] = "af00";
    uint32_t m = (p->MODER >> (n * 2)) & 3u, a = (p->AFR[n >> 3] >> ((n & 7) * 4)) & 0xFu;
    if (m == 3) return "analog";
    if (m == 1) return "output";
    if (m == 0) return "input";
    if (a >= 10) { af[2] = '1'; af[3] = (char)('0' + a - 10); af[4] = 0; } else { af[2] = (char)('0' + a); af[3] = 0; }
    return af;
}

void sys_init(void)
{
    /* why did we start */
    uint32_t csr = RCC->CSR;
    uint32_t src, m, i;
    volatile int settle;
    if (csr & RCC_CSR_IWDGRSTF) rst_name = "IWDG";
    else if (csr & RCC_CSR_SFTRSTF) rst_name = "SW";
    else if (csr & RCC_CSR_BORRSTF) rst_name = "POR";
    else if (csr & RCC_CSR_PINRSTF) rst_name = "PIN";
    RCC->CSR |= RCC_CSR_RMVF;

    /* 170 MHz: range 1 boost mode, 4 wait states, PLL from the 8 MHz crystal (HSI16 if it does not start) */
    RCC->APB1ENR1 |= RCC_APB1ENR1_PWREN;
    (void)RCC->APB1ENR1;
    PWR->CR5 &= ~PWR_CR5_R1MODE;
    #ifndef FLASH_ACR_EXTRA
#define FLASH_ACR_EXTRA 0u
#endif
    FLASH->ACR = (FLASH->ACR & ~FLASH_ACR_LATENCY) | FLASH_ACR_LATENCY_4WS | FLASH_ACR_EXTRA;
    while ((FLASH->ACR & FLASH_ACR_LATENCY) != FLASH_ACR_LATENCY_4WS) { }
    RCC->CR |= RCC_CR_HSEON;
    src = RCC_PLLCFGR_PLLSRC_HSI; m = 4;                 /* 16 MHz / 4 */
    for (i = 0; i < 400000u; i++)
        if (RCC->CR & RCC_CR_HSERDY) { src = RCC_PLLCFGR_PLLSRC_HSE; m = 2; clk_name = "HSE"; break; }   /* 8 MHz / 2 */
    RCC->PLLCFGR = src | ((m - 1) << RCC_PLLCFGR_PLLM_Pos) | (85u << RCC_PLLCFGR_PLLN_Pos) | RCC_PLLCFGR_PLLREN;   /* x85, /2 */
    RCC->CR |= RCC_CR_PLLON;
    while (!(RCC->CR & RCC_CR_PLLRDY)) { }
    RCC->CFGR = (RCC->CFGR & ~(RCC_CFGR_HPRE | RCC_CFGR_SW)) | RCC_CFGR_HPRE_DIV2 | RCC_CFGR_SW_PLL;   /* half speed first, as the manual asks */
    while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_PLL) { }
    for (settle = 0; settle < 2000; settle++) { }
    RCC->CFGR &= ~RCC_CFGR_HPRE;

    RCC->AHB2ENR |= RCC_AHB2ENR_GPIOAEN | RCC_AHB2ENR_GPIOBEN | RCC_AHB2ENR_GPIOCEN;
    RCC->APB2ENR |= RCC_APB2ENR_SYSCFGEN;
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0; DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
    SysTick->LOAD = HCLK_HZ / 1000u - 1; SysTick->VAL = 0;
    SysTick->CTRL = SysTick_CTRL_CLKSOURCE_Msk | SysTick_CTRL_TICKINT_Msk | SysTick_CTRL_ENABLE_Msk;
}

/* the compiler may call these even without a C library */
void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
