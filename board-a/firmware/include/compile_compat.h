#ifndef BOARD_A_COMPILE_COMPAT_H
#define BOARD_A_COMPILE_COMPAT_H

/* Assertions are compiled only by C11 or newer tools. The production
   Board A image is built as strict C89 and does not depend on them. */
#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
#define BOARD_A_STATIC_ASSERT(condition, message) _Static_assert(condition, message);
#else
#define BOARD_A_STATIC_ASSERT(condition, message)
#endif

#endif
