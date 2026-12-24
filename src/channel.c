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

#include "channel.h"
#include "data_type.h"

/* Reads one element of a view, in the byte order of the machine. */
static double load_element(x3pio_type type, const unsigned char *p)
{
    switch (type)
    {
    case X3PIO_UINT8:
        return (double)*p;
    case X3PIO_INT16:
    {
        int16_t v;
        memcpy(&v, p, sizeof v);
        return (double)v;
    }
    case X3PIO_INT32:
    {
        int32_t v;
        memcpy(&v, p, sizeof v);
        return (double)v;
    }
    case X3PIO_FLOAT:
    {
        float v;
        memcpy(&v, p, sizeof v);
        return (double)v;
    }
    case X3PIO_DOUBLE:
    {
        double v;
        memcpy(&v, p, sizeof v);
        return v;
    }
    }
    return 0.0;
}

/* Writes one element of a view, in the byte order of the machine. */
static bool store_element(x3pio_type type, unsigned char *p, double value)
{
    switch (type)
    {
    case X3PIO_FLOAT:
    {
        if (!x3pio_fits_float(value))
        {
            return false;
        }
        const float v = (float)value;
        memcpy(p, &v, sizeof v);
        return true;
    }
    case X3PIO_DOUBLE:
        memcpy(p, &value, sizeof value);
        return true;
    default:
        break;
    }
    double rounded = 0;
    if (!x3pio_round_to_integer(type, value, &rounded))
    {
        return false;
    }
    switch (type)
    {
    case X3PIO_UINT8:
        *p = (unsigned char)rounded;
        break;
    case X3PIO_INT16:
    {
        const int16_t v = (int16_t)rounded;
        memcpy(p, &v, sizeof v);
        break;
    }
    case X3PIO_INT32:
    {
        const int32_t v = (int32_t)rounded;
        memcpy(p, &v, sizeof v);
        break;
    }
    case X3PIO_FLOAT:
    case X3PIO_DOUBLE:
        break;
    }
    return true;
}

bool x3pio_span_init(x3pio_span *span, const void *data, x3pio_type type,
                     const ptrdiff_t stride[3], const size_t count[3],
                     bool writable)
{
    const size_t size = x3pio_type_size(type);
    if (size == 0 || data == NULL)
    {
        return false;
    }
    span->base.read = data;
    span->type = type;
    /* Packed: along u the numbers follow each other, along v the rows, along w
     * the layers. */
    ptrdiff_t follows = (ptrdiff_t)size;
    size_t bytes[3];
    for (size_t d = 0; d < 3; ++d)
    {
        span->stride[d] = stride[d] != 0 ? stride[d] : follows;
        if (span->stride[d] == PTRDIFF_MIN)
        {
            return false;
        }
        const size_t step =
            (size_t)(span->stride[d] < 0 ? -span->stride[d] : span->stride[d]);
        size_t extent = 0;
        if (!x3pio_multiply(step, count[d], &extent)
            || extent > (size_t)PTRDIFF_MAX)
        {
            return false;
        }
        bytes[d] = step;
        follows = span->stride[d] * (ptrdiff_t)count[d];
    }
    if (!writable)
    {
        return true;
    }
    /* Numbers do not lie on top of each other if, from the smallest stride to
     * the largest, each one steps over all that the smaller ones span. */
    size_t span_so_far = size;
    bool used[3] = {false, false, false};
    for (size_t pass = 0; pass < 3; ++pass)
    {
        size_t next = 3;
        for (size_t d = 0; d < 3; ++d)
        {
            if (!used[d] && count[d] > 1
                && (next == 3 || bytes[d] < bytes[next]))
            {
                next = d;
            }
        }
        if (next == 3)
        {
            break;
        }
        if (bytes[next] < span_so_far)
        {
            return false;
        }
        span_so_far = bytes[next] * count[next];
        used[next] = true;
    }
    return true;
}

static ptrdiff_t offset_of(const x3pio_span *span, size_t i, size_t j, size_t k)
{
    return (ptrdiff_t)i * span->stride[0] + (ptrdiff_t)j * span->stride[1]
           + (ptrdiff_t)k * span->stride[2];
}

void x3pio_span_load(const x3pio_span *span, size_t i, size_t j, size_t k,
                     double *out, size_t n)
{
    const unsigned char *at = span->base.read + offset_of(span, i, j, k);
    for (size_t e = 0; e < n; ++e)
    {
        out[e] = load_element(span->type, at + (ptrdiff_t)e * span->stride[0]);
    }
}

x3pio_status x3pio_span_store(const x3pio_span *span, size_t i, size_t j,
                              size_t k, const double *values, size_t n)
{
    unsigned char *at = span->base.write + offset_of(span, i, j, k);
    for (size_t e = 0; e < n; ++e)
    {
        if (!store_element(span->type, at + (ptrdiff_t)e * span->stride[0],
                           values[e]))
        {
            return X3PIO_ERR_RANGE;
        }
    }
    return X3PIO_OK;
}
