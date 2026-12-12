#include "b_output.h"

void b_output_cut(volatile uint32_t *hrtim_disable, volatile uint32_t *dac_control,
                  volatile uint32_t *gpio_mode, uint32_t hrtim_mask, uint32_t dac_enable_mask)
{
    uint32_t const pin_mask = (3u << 8u) | (3u << 10u) | (3u << 16u);
    if (hrtim_disable == 0 || dac_control == 0 || gpio_mode == 0)
    {
        return;
    }
    *hrtim_disable = hrtim_mask;
    *dac_control &= ~dac_enable_mask;
    *gpio_mode = (*gpio_mode & ~pin_mask) | pin_mask;
}
