#include <stddef.h>

/* Clang lowers aligned aggregate copies to this EABI entry point. */
void __aeabi_memcpy4(void *destination, const void *source, size_t length)
{
    unsigned char *to = (unsigned char *)destination;
    const unsigned char *from = (const unsigned char *)source;
    while (length != 0u)
    {
        *to++ = *from++;
        --length;
    }
}
