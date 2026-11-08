/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Allocation of memory with the sizes of arrays checked.
 */

#ifndef X3PIO_SRC_ALLOCATE_H
#define X3PIO_SRC_ALLOCATE_H

#include "common.h"

/**
 * Allocates memory with malloc(). Release it with free().
 *
 * @param size The size in bytes. A request of no bytes gives a valid pointer.
 * @return The memory, or null if there is none.
 */
void *x3pio_allocate(size_t size);

/**
 * Allocates an array, with the multiplication checked.
 *
 * @param count The number of elements.
 * @param size The size of an element.
 * @return The memory, or null if there is none or the size overflows.
 */
void *x3pio_allocate_array(size_t count, size_t size);

/**
 * Allocates an array of elements that are all zero bytes.
 *
 * @param count The number of elements.
 * @param size The size of an element.
 * @return The memory, or null if there is none or the size overflows.
 */
void *x3pio_allocate_zeroed(size_t count, size_t size);

/**
 * Allocates an array of pointers to strings.
 *
 * @param count The number of pointers.
 * @return The array, or null if there is none or the size overflows.
 */
char **x3pio_allocate_strings(size_t count);

/**
 * Releases an array of pointers to strings, but not the strings.
 *
 * @param strings The array. May be null.
 */
void x3pio_release_strings(char **strings);

/**
 * Copies pointers to strings.
 *
 * @param[out] dst Receives the pointers.
 * @param[in] src The pointers.
 * @param count The number of pointers.
 */
void x3pio_copy_strings(char **dst, char *const *src, size_t count);

#endif /* X3PIO_SRC_ALLOCATE_H */
