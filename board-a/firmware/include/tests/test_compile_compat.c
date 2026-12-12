#include "compile_compat.h"

BOARD_A_STATIC_ASSERT(sizeof(int) >= 2, "integer size")

#if defined(BOARD_A_ASSERT_NEGATIVE_TEST)
BOARD_A_STATIC_ASSERT(sizeof(int) < 2, "deliberate negative control")
#endif

int board_a_compile_compat_test(void)
{
    return 0;
}
