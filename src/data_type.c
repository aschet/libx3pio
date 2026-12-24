/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief The facts about the data types of values: sizes, ranges and the
 * conversion of a number to a type.
 */

#include "data_type.h"
#include <float.h>
#include <math.h>

/* The bounds of the integer types, as doubles. */
#define BOUNDS(type, lowest, highest)                                          \
    case type:                                                                 \
        *low = (lowest);                                                       \
        *high = (highest);                                                     \
        return true

bool x3pio_integer_range(x3pio_type type, double *low, double *high)
{
    switch (type)
    {
        BOUNDS(X3PIO_UINT8, 0.0, 255.0);
        BOUNDS(X3PIO_INT16, -32768.0, 32767.0);
        BOUNDS(X3PIO_INT32, -2147483648.0, 2147483647.0);
    case X3PIO_FLOAT:
    case X3PIO_DOUBLE:
        break;
    }
    return false;
}

bool x3pio_round_to_integer(x3pio_type type, double value, double *out)
{
    double low = 0;
    double high = 0;
    return x3pio_integer_range(type, &low, &high)
           && x3pio_round_in_range(value, low, high, out);
}
