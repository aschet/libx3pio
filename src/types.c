/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Texts of the status codes, sizes of the types, and the descriptions
 * of the usual files.
 */

#include "common.h"
#include "info.h"
#include <limits.h>

/* The format counts in 8-bit bytes and stores IEEE 754 numbers. */
_Static_assert(CHAR_BIT == 8, "the format counts in 8-bit bytes");
_Static_assert(sizeof(float) == 4, "float has to be binary32");
_Static_assert(sizeof(double) == 8, "double has to be binary64");

const char *x3pio_status_string(x3pio_status status)
{
    switch (status)
    {
    case X3PIO_OK:
        return "no error";
    case X3PIO_ERR_ARGUMENT:
        return "invalid argument";
    case X3PIO_ERR_STATE:
        return "the call does not fit the state of the handle";
    case X3PIO_ERR_IO:
        return "input or output error";
    case X3PIO_ERR_FORMAT:
        return "not an x3p file, or a damaged one";
    case X3PIO_ERR_UNSUPPORTED:
        return "a feature of the file is not supported";
    case X3PIO_ERR_RANGE:
        return "a number does not fit its type";
    case X3PIO_ERR_CHECKSUM:
        return "a checksum does not match the data";
    case X3PIO_ERR_MEMORY:
        return "out of memory";
    }
    return "unknown status";
}

const char *x3pio_version(void)
{
    return X3PIO_VERSION_STRING;
}

size_t x3pio_type_size(x3pio_type type)
{
    switch (type)
    {
    case X3PIO_UINT8:
        return 1;
    case X3PIO_INT16:
        return 2;
    case X3PIO_INT32:
    case X3PIO_FLOAT:
        return 4;
    case X3PIO_DOUBLE:
        return 8;
    }
    return 0;
}

static x3pio_axis stored_axis(x3pio_type type)
{
    return (x3pio_axis){false, type,
                        x3pio_integer_type(type) ? X3PIO_AUTO_INCREMENT : 1.0};
}

x3pio_info x3pio_surface(size_t columns, size_t rows, double dx, double dy,
                         x3pio_type z)
{
    return (x3pio_info){.revision = X3PIO_AMD1,
                        .feature = X3PIO_SURFACE,
                        .size = {columns, rows, 1},
                        .axes = {{true, X3PIO_DOUBLE, dx},
                                 {true, X3PIO_DOUBLE, dy},
                                 stored_axis(z)},
                        .transformation = x3pio_identity()};
}

x3pio_info x3pio_profile(size_t points, double dx, x3pio_type z)
{
    x3pio_info info = x3pio_surface(points, 1, dx, dx, z);
    info.feature = X3PIO_PROFILE;
    return info;
}

x3pio_info x3pio_point_cloud(size_t points, x3pio_type type)
{
    return (x3pio_info){
        .revision = X3PIO_AMD1,
        .feature = X3PIO_POINT_CLOUD,
        .size = {points, 1, 1},
        .axes = {stored_axis(type), stored_axis(type), stored_axis(type)},
        .transformation = x3pio_identity()};
}
