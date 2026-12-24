/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Layouts, fields, and the bits of a mask.
 */

#include "common.h"

void x3pio_layout_init(x3pio_layout *layout)
{
    *layout = (x3pio_layout){X3PIO_TYPE_DOUBLE, 0, 0};
}

const x3pio_layout *x3pio_layout_packed(x3pio_type type)
{
    static const x3pio_layout layouts[] = {
        {X3PIO_TYPE_INT8, 0, 0},  {X3PIO_TYPE_UINT8, 0, 0},
        {X3PIO_TYPE_INT16, 0, 0}, {X3PIO_TYPE_UINT16, 0, 0},
        {X3PIO_TYPE_INT32, 0, 0}, {X3PIO_TYPE_UINT32, 0, 0},
        {X3PIO_TYPE_FLOAT, 0, 0}, {X3PIO_TYPE_DOUBLE, 0, 0}};
    if (x3pio_type_size(type) == 0)
    {
        return NULL;
    }
    return &layouts[type];
}

x3pio_layout x3pio_layout_strided(x3pio_type type, ptrdiff_t element_stride)
{
    return (x3pio_layout){type, element_stride, 0};
}

void x3pio_fields_init(x3pio_fields *fields)
{
    *fields = (x3pio_fields){0};
}

void x3pio_fields_interleaved(x3pio_fields *fields, x3pio_type type,
                              void *points)
{
    const size_t size = x3pio_type_size(type);
    unsigned char *at = points;
    x3pio_field *axes[3] = {&fields->x, &fields->y, &fields->z};
    for (size_t k = 0; k < 3; ++k)
    {
        *axes[k] = (x3pio_field){
            at + k * size, x3pio_layout_strided(type, (ptrdiff_t)(3 * size))};
    }
}

void x3pio_const_fields_interleaved(x3pio_const_fields *fields, x3pio_type type,
                                    const void *points)
{
    const size_t size = x3pio_type_size(type);
    const unsigned char *at = points;
    x3pio_const_field *axes[3] = {&fields->x, &fields->y, &fields->z};
    for (size_t k = 0; k < 3; ++k)
    {
        *axes[k] = (x3pio_const_field){
            at + k * size, x3pio_layout_strided(type, (ptrdiff_t)(3 * size))};
    }
}

void x3pio_const_fields_init(x3pio_const_fields *fields)
{
    *fields = (x3pio_const_fields){0};
}

void x3pio_validity_pack(const unsigned char *flags, size_t count,
                         unsigned char *bits)
{
    memset(bits, 0, (count + 7) / 8);
    for (size_t j = 0; j < count; ++j)
    {
        if (flags[j] != 0)
        {
            bits[j / 8] = (unsigned char)(bits[j / 8] | (1U << (j % 8)));
        }
    }
}

void x3pio_validity_unpack(const unsigned char *bits, size_t count,
                           unsigned char *flags)
{
    for (size_t j = 0; j < count; ++j)
    {
        flags[j] = (unsigned char)((bits[j / 8] >> (j % 8)) & 1U);
    }
}
