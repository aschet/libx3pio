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
    if (!x3pio_matrix_init(&in, stored, x3pio_layout_packed(axis->data_type),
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
    if (!x3pio_matrix_init(&out, stored, x3pio_layout_packed(axis->data_type),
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
                           const x3pio_const_fields *raw, size_t first,
                           size_t points, const x3pio_fields *out, decoding *c)
{
    const x3pio_const_field *raws[3] = {&raw->x, &raw->y, &raw->z};
    const x3pio_field *outs[3] = {&out->x, &out->y, &out->z};
    size_t total = x3pio_document_point_count(d);
    if (first > total || points > total - first || out->valid.data != NULL
        || points == 0)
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
        /* The numbers of a stored axis are needed for its coordinates, and an
         * axis that the file does not store has none. */
        if ((c->is_bound[k] && stored && !c->has_raw[k])
            || (c->has_raw[k]
                && (!stored || raws[k]->layout.type != axis->data_type)))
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
                                 const x3pio_const_fields *raw, size_t first,
                                 size_t points, const x3pio_fields *out)
{
    decoding c;
    if (document == NULL || raw == NULL || out == NULL
        || !decoding_valid(document, raw, first, points, out, &c))
    {
        return points == 0 && document != NULL && raw != NULL && out != NULL
                   ? X3PIO_OK
                   : X3PIO_ERR_ARGUMENT;
    }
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
        x3pio_points_convert(document, X3PIO_MODE_POINTS, c.is_bound, stored_in,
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

/* The three coordinates of a list of points, in the buffers of a call. */
static bool points_bound(x3pio_matrix matrix[3], const void *const data[3],
                         const x3pio_layout *const layout[3], size_t points,
                         bool writable)
{
    for (size_t k = 0; k < 3; ++k)
    {
        if (data[k] == NULL || !metres_type(layout[k]->type)
            || !x3pio_matrix_init(&matrix[k], data[k], layout[k], points, 1,
                                  writable))
        {
            return false;
        }
    }
    return true;
}

x3pio_status
x3pio_transformation_apply(const x3pio_transformation *transformation,
                           const x3pio_const_fields *from,
                           const x3pio_fields *to, size_t points)
{
    if (transformation == NULL || from == NULL || to == NULL
        || to->valid.data != NULL
        || !x3pio_transformation_is_valid(transformation, NULL))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    if (points == 0)
    {
        return X3PIO_OK;
    }
    const void *const in_data[3] = {from->x.data, from->y.data, from->z.data};
    const x3pio_layout *const in_layout[3] = {&from->x.layout, &from->y.layout,
                                              &from->z.layout};
    const void *const out_data[3] = {to->x.data, to->y.data, to->z.data};
    const x3pio_layout *const out_layout[3] = {&to->x.layout, &to->y.layout,
                                               &to->z.layout};
    x3pio_matrix in[3];
    x3pio_matrix out[3];
    x3pio_matrix valid;
    const bool has_valid = from->valid.data != NULL;
    if (!points_bound(in, in_data, in_layout, points, false)
        || !points_bound(out, out_data, out_layout, points, true)
        || (has_valid
            && (from->valid.layout.type != X3PIO_TYPE_UINT8
                || !x3pio_matrix_init(&valid, from->valid.data,
                                      &from->valid.layout, points, 1, false))))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    double view[3][BLOCK];
    double moved[3][BLOCK];
    double mask[BLOCK];
    for (size_t at = 0; at < points; at += BLOCK)
    {
        const size_t n = points - at < BLOCK ? points - at : BLOCK;
        /* The whole block is read before it is written, so the buffers of the
         * result may be the ones of the points. */
        for (size_t k = 0; k < 3; ++k)
        {
            x3pio_matrix_load(&in[k], at, view[k], n);
        }
        if (has_valid)
        {
            x3pio_matrix_load(&valid, at, mask, n);
        }
        for (size_t i = 0; i < n; ++i)
        {
            const double point[3] = {view[0][i], view[1][i], view[2][i]};
            double result[3] = {NAN, NAN, NAN};
            if (isfinite(point[0]) && isfinite(point[1]) && isfinite(point[2])
                && (!has_valid || mask[i] != 0.0))
            {
                x3pio_transformation_to_global(transformation, point, result);
            }
            for (size_t k = 0; k < 3; ++k)
            {
                moved[k][i] = result[k];
            }
        }
        for (size_t k = 0; k < 3; ++k)
        {
            if (x3pio_matrix_store(&out[k], at, moved[k], n) != X3PIO_OK)
            {
                return X3PIO_ERR_RANGE;
            }
        }
    }
    return X3PIO_OK;
}

x3pio_status x3pio_suggest_increment_below(x3pio_type type,
                                           const x3pio_layout *layout,
                                           const void *z, size_t rows,
                                           size_t columns, double level,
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
                const double value = block[i];
                if (isfinite(value))
                {
                    lowest = value < lowest ? value : lowest;
                    highest = value > highest ? value : highest;
                }
            }
        }
    }
    *increment = lowest <= highest ? x3pio_suggest_increment_for_range(
                                         type, lowest - level, highest - level)
                                   : 1.0;
    return X3PIO_OK;
}

x3pio_status x3pio_suggest_increment(x3pio_type type,
                                     const x3pio_layout *layout, const void *z,
                                     size_t rows, size_t columns,
                                     double *increment)
{
    return x3pio_suggest_increment_below(type, layout, z, rows, columns, 0.0,
                                         increment);
}

x3pio_status x3pio_transformation_center(x3pio_transformation *transformation,
                                         const x3pio_const_fields *points,
                                         size_t count)
{
    if (transformation == NULL || points == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    const x3pio_const_field *const fields[3] = {&points->x, &points->y,
                                                &points->z};
    const bool has_valid = points->valid.data != NULL;
    bool is_bound[3] = {false, false, false};
    bool any = false;
    x3pio_matrix in[3];
    x3pio_matrix valid;
    for (size_t k = 0; k < 3; ++k)
    {
        is_bound[k] = fields[k]->data != NULL;
        any = any || is_bound[k];
        if (is_bound[k] && count != 0
            && (!metres_type(fields[k]->layout.type)
                || !x3pio_matrix_init(&in[k], fields[k]->data,
                                      &fields[k]->layout, count, 1, false)))
        {
            return X3PIO_ERR_ARGUMENT;
        }
    }
    if (!any
        || (has_valid && count != 0
            && (points->valid.layout.type != X3PIO_TYPE_UINT8
                || !x3pio_matrix_init(&valid, points->valid.data,
                                      &points->valid.layout, count, 1, false))))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    double lowest[3] = {INFINITY, INFINITY, INFINITY};
    double highest[3] = {-INFINITY, -INFINITY, -INFINITY};
    double block[3][BLOCK];
    double mask[BLOCK];
    for (size_t at = 0; at < count; at += BLOCK)
    {
        const size_t n = count - at < BLOCK ? count - at : BLOCK;
        for (size_t k = 0; k < 3; ++k)
        {
            if (is_bound[k])
            {
                x3pio_matrix_load(&in[k], at, block[k], n);
            }
        }
        if (has_valid)
        {
            x3pio_matrix_load(&valid, at, mask, n);
        }
        for (size_t i = 0; i < n; ++i)
        {
            bool measured = !has_valid || mask[i] != 0.0;
            for (size_t k = 0; k < 3; ++k)
            {
                measured = measured && (!is_bound[k] || isfinite(block[k][i]));
            }
            for (size_t k = 0; measured && k < 3; ++k)
            {
                if (is_bound[k])
                {
                    lowest[k] =
                        block[k][i] < lowest[k] ? block[k][i] : lowest[k];
                    highest[k] =
                        block[k][i] > highest[k] ? block[k][i] : highest[k];
                }
            }
        }
    }
    for (size_t k = 0; k < 3; ++k)
    {
        if (is_bound[k] && lowest[k] <= highest[k])
        {
            /* Not the mean of the two, whose sum may overflow. */
            transformation->offset[k] = 0.5 * lowest[k] + 0.5 * highest[k];
        }
    }
    return X3PIO_OK;
}
