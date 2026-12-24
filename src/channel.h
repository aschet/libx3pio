/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief The buffers of the program: their layout, and the transfer of numbers
 * from and to them.
 */

#ifndef X3PIO_SRC_CHANNEL_H
#define X3PIO_SRC_CHANNEL_H

#include "common.h"

/** A channel with its packed strides filled in. */
typedef struct x3pio_span
{
    /**
     * The number of the first point. A span that is written to is set up from
     * a pointer to writable memory.
     */
    union
    {
        const unsigned char *read;
        unsigned char *write;
    } base;
    /** The type of the numbers. */
    x3pio_type type;
    /** The distance in bytes along u, v and w. */
    ptrdiff_t stride[3];
} x3pio_span;

/**
 * Sets up the span of a buffer for a box of points.
 *
 * @param[out] span The span.
 * @param[in] data The number of the first point.
 * @param type The type of the numbers.
 * @param[in] stride The strides of the channel, 0 for packed.
 * @param[in] count The size of the box along u, v and w.
 * @param writable Whether the library writes into the buffer; numbers that lie
 * on top of each other cannot be.
 * @return False if the type does not exist, the box is too large for the memory
 * of a program, or a buffer that is written to has numbers on top of each
 * other.
 */
bool x3pio_span_init(x3pio_span *span, const void *data, x3pio_type type,
                     const ptrdiff_t stride[3], const size_t count[3],
                     bool writable);

/**
 * Reads a run of numbers along u and converts them to doubles.
 *
 * @param[in] span The span.
 * @param i The place along u of the first number.
 * @param j The place along v.
 * @param k The place along w.
 * @param[out] out Receives the numbers.
 * @param n The number of numbers.
 */
void x3pio_span_load(const x3pio_span *span, size_t i, size_t j, size_t k,
                     double *out, size_t n);

/**
 * Converts doubles and writes them as a run along u. An integer is rounded to
 * the nearest, and a NaN becomes 0.
 *
 * @retval X3PIO_ERR_RANGE A finite number does not fit the type of the span.
 */
x3pio_status x3pio_span_store(const x3pio_span *span, size_t i, size_t j,
                              size_t k, const double *values, size_t n);

#endif /* X3PIO_SRC_CHANNEL_H */
