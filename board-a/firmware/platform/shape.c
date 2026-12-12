/* Version 3: the shapes of the modulations (MOD on both boards, DAC S MOD on the second WeAct).
   One cycle, 0..65535 against the phase 0..65535: the curves of evidence/waveforms.py reference(), so that a record
   of a modulation (LOG) can be laid over the reference of the v5.1 tools. Integer arithmetic only (32-bit division
   is one instruction on the Cortex-M4; there is no 64-bit division in these paths). */
#include "bsp.h"
#include "sine_tab.h"

const char *const SHAPE_NAME[SH_COUNT] = { "OFF", "STEP", "RAMP", "TRI", "DITH", "SINE", "SAW", "RSAW", "SQR", "TRAP", "DC", "TAB" };

int shape_of(const char *name)
{
    int k;
    for (k = 1; k < SH_COUNT; k++) if (eq(name, SHAPE_NAME[k])) return k;
    return SH_NONE;
}
uint32_t shape_phase(uint32_t t, uint32_t period)
{
    uint32_t r;
    if (!period) return 0;
    r = t % period;
    if (period <= 65536u) return (r << 16) / period;           /* r < 65536: r << 16 fits */
    return (uint32_t)udiv64((uint64_t)r << 16, period);         /* periods above 65.5 s: rare, not in the tick's usual path */
}
uint32_t shape_y(int kind, uint32_t ph)
{
    uint32_t y;
    ph &= 0xFFFFu;
    switch (kind) {
    case SH_STEP: return ph < 32768u ? 0u : 65535u;                         /* version 2: low half first */
    case SH_SQR:  return ph < 32768u ? 65535u : 0u;                         /* reference "square": high half first */
    case SH_TRI:  y = ph < 32768u ? ph * 2u : (65536u - ph) * 2u; return y > 65535u ? 65535u : y;
    case SH_SAW:  return ph;
    case SH_RSAW: return 65535u - ph;
    case SH_TRAP: y = ph * 4u; if (y > (65536u - ph) * 4u) y = (65536u - ph) * 4u; return y > 65535u ? 65535u : y;
    case SH_DC:   return 32768u;
    case SH_SINE: {
        uint32_t i = ph >> 8, f = ph & 255u; int32_t a = SINE_TAB[i], b = SINE_TAB[i + 1u];
        return (uint32_t)(a + ((b - a) * (int32_t)f) / 256);
    }
    default:      return 0u;
    }
}
int32_t shape_between(int32_t a, int32_t b, uint32_t y)
{
    int32_t span = b - a;
    uint32_t mag = (uint32_t)(span < 0 ? -span : span);        /* at most 65503: mag * 65535 + 32767 < 2^32 */
    uint32_t q = (mag * y + 32767u) / 65535u;
    return span < 0 ? a - (int32_t)q : a + (int32_t)q;
}
