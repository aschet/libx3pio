/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Allocation of memory with the sizes of arrays checked.
 */

#include "allocate.h"

void *x3pio_allocate(size_t size)
{
    return malloc(size != 0 ? size : 1);
}

void *x3pio_allocate_array(size_t count, size_t size)
{
    size_t bytes = 0;
    if (!x3pio_multiply(count, size, &bytes))
    {
        return NULL;
    }
    return x3pio_allocate(bytes);
}

void *x3pio_allocate_zeroed(size_t count, size_t size)
{
    size_t bytes = 0;
    if (!x3pio_multiply(count, size, &bytes))
    {
        return NULL;
    }
    void *memory = x3pio_allocate(bytes);
    if (memory != NULL)
    {
        memset(memory, 0, bytes != 0 ? bytes : 1);
    }
    return memory;
}

char **x3pio_allocate_strings(size_t count)
{
    return (char **)x3pio_allocate_array(count, sizeof(char *));
}

void x3pio_release_strings(char **strings)
{
    free((void *)strings);
}

void x3pio_copy_strings(char **dst, char *const *src, size_t count)
{
    if (count > 0)
    {
        memcpy((void *)dst, (const void *)src, count * sizeof(char *));
    }
}
