#include <stdint.h>

enum { BUFFER_CAPACITY = 256 };

static uint8_t buffer[BUFFER_CAPACITY];

uint32_t buffer_address(void)
{
    return (uint32_t)(uintptr_t)buffer;
}

uint32_t buffer_capacity(void)
{
    return BUFFER_CAPACITY;
}

int32_t uppercase(uint32_t length)
{
    if (length > BUFFER_CAPACITY)
        return -1;

    for (uint32_t i = 0; i < length; ++i) {
        if (buffer[i] >= 'a' && buffer[i] <= 'z')
            buffer[i] -= 'a' - 'A';
    }
    return 0;
}
