/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Conversion between stored values and metres.
 */

#include "document.h"
#include "matrix.h"
#include "points_convert.h"
#include <math.h>

/* The values that are converted at a time. */
#define BLOCK 256

static bool metres_type(x3pio_type type)
{
    return type == X3PIO_TYPE_FLOAT || type == X3PIO_TYPE_DOUBLE;
}

/* The checks of both directions: an absolute axis that has an increment, and
 * a buffer of metres. */
static bool conversion_valid(const x3pio_axis *axis, const x3pio_layout *layout)
{
    return axis != NULL && layout != NULL && axis->type == X3PIO_AXIS_ABSOLUTE
           && x3pio_axis_valid(axis, false) && metres_type(layout->type);
}

x3pio_status x3pio_decode_values(const x3pio_axis *axis, const void *stored,
                                 const unsigned char *valid, size_t count,
                                 const x3pio_layout *layout, void *metres)
{
    if (stored == NULL || metres == NULL || !conversion_valid(axis, layout))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    if (count == 0)
    {
        return X3PIO_OK;
    }
    x3pio_matrix out;
    if (!x3pio_matrix_init(&out, metres, layout, count, 1, true))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    /* The stored values are those of a buffer of the program, in the byte
     * order of the machine. */
    x3pio_matrix in;
    if (!x3pio_matrix_init(&in, stored, x3pio_layout_packed(axis->storage),
                           count, 1, false))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    double block[BLOCK];
    for (size_t at = 0; at < count; at += BLOCK)
    {
        const size_t n = count - at < BLOCK ? count - at : BLOCK;
        x3pio_matrix_load(&in, at, block, n);
        for (size_t i = 0; i < n; ++i)
        {
            block[i] = valid != NULL && valid[at + i] == 0
                           ? (double)NAN
                           : block[i] * axis->increment;
        }
        const x3pio_status status = x3pio_matrix_store(&out, at, block, n);
        if (status != X3PIO_OK)
        {
            return status;
        }
    }
    return X3PIO_OK;
}

x3pio_status x3pio_encode_values(const x3pio_axis *axis, const void *metres,
                                 size_t count, const x3pio_layout *layout,
                                 void *stored, unsigned char *valid)
{
    if (metres == NULL || stored == NULL || !conversion_valid(axis, layout))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    if (count == 0)
    {
        return X3PIO_OK;
    }
    x3pio_matrix in;
    if (!x3pio_matrix_init(&in, metres, layout, count, 1, false))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    x3pio_matrix out;
    if (!x3pio_matrix_init(&out, stored, x3pio_layout_packed(axis->storage),
                           count, 1, true))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    double block[BLOCK];
    for (size_t at = 0; at < count; at += BLOCK)
    {
        const size_t n = count - at < BLOCK ? count - at : BLOCK;
        x3pio_matrix_load(&in, at, block, n);
        for (size_t i = 0; i < n; ++i)
        {
            if (valid != NULL)
            {
                valid[at + i] = (unsigned char)(isnan(block[i]) ? 0 : 1);
            }
            block[i] /= axis->increment;
        }
        const x3pio_status status = x3pio_matrix_store(&out, at, block, n);
        if (status != X3PIO_OK)
        {
            return status;
        }
    }
    return X3PIO_OK;
}

/* The fields of a decoding of points, checked against the document. */
typedef struct decoding
{
    x3pio_matrix raw[3];
    x3pio_matrix valid;
    x3pio_matrix out[3];
    bool has_raw[3];
    bool has_valid;
    bool is_bound[3];
} decoding;

static bool decoding_valid(const x3pio_document *d,
                           x3pio_coordinate_system system,
                           const x3pio_const_fields *raw, size_t first,
                           size_t points, const x3pio_fields *out, decoding *c)
{
    const x3pio_const_field *raws[3] = {&raw->x, &raw->y, &raw->z};
    const x3pio_field *outs[3] = {&out->x, &out->y, &out->z};
    size_t total = x3pio_document_point_count(d);
    if ((unsigned)system > (unsigned)X3PIO_COORDINATES_GLOBAL || first > total
        || points > total - first || out->valid.data != NULL || points == 0)
    {
        return false;
    }
    bool any = false;
    for (size_t k = 0; k < 3; ++k)
    {
        const x3pio_axis *axis = &d->axes[k];
        const bool stored = axis->type == X3PIO_AXIS_ABSOLUTE;
        c->is_bound[k] = outs[k]->data != NULL;
        c->has_raw[k] = raws[k]->data != NULL;
        any = any || c->is_bound[k];
        /* The rotation couples the axes, so a global point needs them all. */
        if (system == X3PIO_COORDINATES_GLOBAL && !c->is_bound[k])
        {
            return false;
        }
        /* The numbers of a stored axis are needed for its coordinates, and an
         * axis that the file does not store has none. */
        if ((c->is_bound[k] && stored && !c->has_raw[k])
            || (c->has_raw[k]
                && (!stored || raws[k]->layout.type != axis->storage)))
        {
            return false;
        }
        if (c->is_bound[k]
            && (!metres_type(outs[k]->layout.type)
                || !x3pio_matrix_init(&c->out[k], outs[k]->data,
                                      &outs[k]->layout, points, 1, true)))
        {
            return false;
        }
        if (c->has_raw[k]
            && !x3pio_matrix_init(&c->raw[k], raws[k]->data, &raws[k]->layout,
                                  points, 1, false))
        {
            return false;
        }
    }
    c->has_valid = raw->valid.data != NULL;
    return any
           && (!c->has_valid
               || (raw->valid.layout.type == X3PIO_TYPE_UINT8
                   && x3pio_matrix_init(&c->valid, raw->valid.data,
                                        &raw->valid.layout, points, 1, false)));
}

x3pio_status x3pio_decode_points(const x3pio_document *document,
                                 x3pio_coordinate_system system,
                                 const x3pio_const_fields *raw, size_t first,
                                 size_t points, const x3pio_fields *out)
{
    decoding c;
    if (document == NULL || raw == NULL || out == NULL
        || !decoding_valid(document, system, raw, first, points, out, &c))
    {
        return points == 0 && document != NULL && raw != NULL && out != NULL
                   ? X3PIO_OK
                   : X3PIO_ERR_ARGUMENT;
    }
    static const x3pio_points_mode modes[] = {
        X3PIO_MODE_POINTS, X3PIO_MODE_TRANSLATED, X3PIO_MODE_GLOBAL};
    double stored[3][BLOCK];
    double metres[3][BLOCK];
    double mask[BLOCK];
    double *stored_in[3] = {stored[0], stored[1], stored[2]};
    double *metres_out[3] = {metres[0], metres[1], metres[2]};
    unsigned char flags[BLOCK];
    for (size_t at = 0; at < points; at += BLOCK)
    {
        const size_t n = points - at < BLOCK ? points - at : BLOCK;
        memset(flags, 1, n);
        if (c.has_valid)
        {
            x3pio_matrix_load(&c.valid, at, mask, n);
            for (size_t i = 0; i < n; ++i)
            {
                flags[i] = (unsigned char)(mask[i] != 0.0 ? 1 : 0);
            }
        }
        for (size_t k = 0; k < 3; ++k)
        {
            if (!c.has_raw[k])
            {
                continue;
            }
            x3pio_matrix_load(&c.raw[k], at, stored[k], n);
            /* A point with a coordinate that is not a number is missing. */
            for (size_t i = 0; i < n; ++i)
            {
                if (!isfinite(stored[k][i]))
                {
                    flags[i] = 0;
                }
            }
        }
        x3pio_points_convert(document, modes[system], c.is_bound, stored_in,
                             flags, metres_out, first + at, n);
        for (size_t k = 0; k < 3; ++k)
        {
            if (!c.is_bound[k])
            {
                continue;
            }
            if (x3pio_matrix_store(&c.out[k], at, metres[k], n) != X3PIO_OK)
            {
                return X3PIO_ERR_RANGE;
            }
        }
    }
    return X3PIO_OK;
}

double x3pio_suggest_increment_for_range(x3pio_type type, double lowest,
                                         double highest)
{
    double range = 0.0;
    if (type == X3PIO_TYPE_INT16)
    {
        range = 32767.0;
    }
    else if (type == X3PIO_TYPE_INT32)
    {
        range = 2147483647.0;
    }
    else
    {
        return 1.0;
    }
    double largest =
        fabs(lowest) > fabs(highest) ? fabs(lowest) : fabs(highest);
    if (!isfinite(largest))
    {
        return 1.0;
    }
    const double step = largest / range;
    return (step > 0.0 && isfinite(step)) ? step : 1.0;
}

x3pio_status x3pio_suggest_increment(x3pio_type type,
                                     const x3pio_layout *layout, const void *z,
                                     size_t rows, size_t columns,
                                     double *increment)
{
    if (layout == NULL || z == NULL || increment == NULL
        || !metres_type(layout->type))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    double lowest = INFINITY;
    double highest = -INFINITY;
    if (rows > 0 && columns > 0)
    {
        x3pio_matrix in;
        if (!x3pio_matrix_init(&in, z, layout, columns, rows, false))
        {
            return X3PIO_ERR_ARGUMENT;
        }
        size_t total = 0;
        if (!x3pio_multiply(rows, columns, &total))
        {
            return X3PIO_ERR_ARGUMENT;
        }
        double block[BLOCK];
        for (size_t at = 0; at < total; at += BLOCK)
        {
            const size_t n = total - at < BLOCK ? total - at : BLOCK;
            x3pio_matrix_load(&in, at, block, n);
            for (size_t i = 0; i < n; ++i)
            {
                if (isfinite(block[i]))
                {
                    lowest = block[i] < lowest ? block[i] : lowest;
                    highest = block[i] > highest ? block[i] : highest;
                }
            }
        }
    }
    *increment = lowest <= highest
                     ? x3pio_suggest_increment_for_range(type, lowest, highest)
                     : 1.0;
    return X3PIO_OK;
}
