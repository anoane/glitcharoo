#ifndef GLITCH_COMPAT_BOOL_H
#define GLITCH_COMPAT_BOOL_H

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 199901L)
#include <stdbool.h>
#else
#if defined(__bool_true_false_are_defined)
#error C89 builds must include compat_bool.h before stdbool.h
#endif
/* C89 has no _Bool. All owned boolean writes use zero or one. */
typedef unsigned char bool;
#define true 1
#define false 0
#endif

#if defined(__STDC_VERSION__) && (__STDC_VERSION__ >= 201112L)
_Static_assert(sizeof(bool) == 1u, "boolean storage width changed");
#endif

#endif
