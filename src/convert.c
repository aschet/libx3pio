/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Conversion of points that are in memory.
 */

#include "channel.h"
#include "info.h"
#include "points.h"
#include "transform.h"
#include <math.h>

/* The points that are converted at a time. */
#define BLOCK 256

/* The channels of a call, in the order x, y, z, valid. */
typedef struct call
{
    x3pio_span src[4];
    x3pio_span dst[4];
    bool from_bound[4];
    bool to_bound[4];
    /* Which view coordinates follow from the source. */
    bool derived[3];
} call;

static bool metres_type(x3pio_type type)
{
    return type == X3PIO_FLOAT || type == X3PIO_DOUBLE;
}

static bool type_fits(const x3pio_info *info, x3pio_values values, size_t axis,
                      x3pio_type type)
{
    if (axis == 3)
    {
        return type == X3PIO_UINT8;
    }
    if (values != X3PIO_STORED)
    {
        return metres_type(type);
    }
    return !info->axes[axis].incremental && type == info->axes[axis].type
           && info->axes[axis].increment > 0.0;
}

static bool bind(const x3pio_info *info, x3pio_values from,
                 const x3pio_const_buffers *src, x3pio_values to,
                 const x3pio_buffers *dst, const size_t shape[3], call *c)
{
    const x3pio_const_channel *const in[4] = {&src->x, &src->y, &src->z,
                                              &src->valid};
    const x3pio_channel *const out[4] = {&dst->x, &dst->y, &dst->z,
                                         &dst->valid};
    bool any = false;
    for (size_t k = 0; k < 4; ++k)
    {
        c->from_bound[k] = in[k]->data != NULL;
        c->to_bound[k] = out[k]->data != NULL;
        any = any || c->to_bound[k];
        if (c->from_bound[k]
            && (!type_fits(info, from, k, in[k]->type)
                || !x3pio_span_init(&c->src[k], in[k]->data, in[k]->type,
                                    in[k]->stride, shape, false)))
        {
            return false;
        }
        if (c->to_bound[k]
            && (!type_fits(info, to, k, out[k]->type)
                || !x3pio_span_init(&c->dst[k], out[k]->data, out[k]->type,
                                    out[k]->stride, shape, true)))
        {
            return false;
        }
    }
    return any;
}

/* Whether every coordinate of the target can be had. */
static bool sources_complete(const x3pio_info *info,
                             const x3pio_transformation *t, x3pio_values from,
                             x3pio_values to, call *c)
{
    bool needed[3] = {false, false, false};
    for (size_t k = 0; k < 3; ++k)
    {
        if (c->to_bound[k])
        {
            x3pio_points_need(t, to, k, needed);
        }
    }
    x3pio_points_derived(info, t, from, c->from_bound, c->derived);
    for (size_t j = 0; j < 3; ++j)
    {
        if (needed[j] && !info->axes[j].incremental && !c->derived[j])
        {
            return false;
        }
    }
    return true;
}

/* Converts a run of points along u. */
static x3pio_status convert_run(const x3pio_info *info,
                                const x3pio_transformation *t,
                                x3pio_values from, x3pio_values to,
                                const call *c, const size_t at[3], size_t first,
                                size_t n)
{
    double values[3][BLOCK];
    double mask[BLOCK];
    unsigned char flags[BLOCK];
    const x3pio_points points = {{values[0], values[1], values[2]}, flags};
    memset(flags, 1, n);
    if (c->from_bound[3])
    {
        x3pio_span_load(&c->src[3], at[0], at[1], at[2], mask, n);
        for (size_t i = 0; i < n; ++i)
        {
            flags[i] = (unsigned char)(mask[i] != 0.0 ? 1 : 0);
        }
    }
    for (size_t k = 0; k < 3; ++k)
    {
        if (!c->from_bound[k])
        {
            for (size_t i = 0; i < n; ++i)
            {
                values[k][i] = NAN;
            }
            continue;
        }
        x3pio_span_load(&c->src[k], at[0], at[1], at[2], values[k], n);
        for (size_t i = 0; i < n; ++i)
        {
            if (!isfinite(values[k][i]))
            {
                flags[i] = 0;
            }
        }
    }
    /* The numbers of the file need no detour through metres. */
    if (from != X3PIO_STORED || to != X3PIO_STORED)
    {
        x3pio_points_to_view(info, t, from, c->derived, &points, n);
        for (size_t j = 0; j < 3; ++j)
        {
            if (info->axes[j].incremental)
            {
                x3pio_points_grid(info, j, first, values[j], n);
            }
        }
        x3pio_points_from_view(info, t, to, c->to_bound, &points, n);
    }
    for (size_t k = 0; k < 3; ++k)
    {
        if (!c->to_bound[k])
        {
            continue;
        }
        const x3pio_status status =
            x3pio_span_store(&c->dst[k], at[0], at[1], at[2], values[k], n);
        if (status != X3PIO_OK)
        {
            return status;
        }
    }
    if (c->to_bound[3])
    {
        for (size_t i = 0; i < n; ++i)
        {
            mask[i] = flags[i];
        }
        return x3pio_span_store(&c->dst[3], at[0], at[1], at[2], mask, n);
    }
    return X3PIO_OK;
}

static bool values_valid(x3pio_values values)
{
    return values == X3PIO_STORED || values == X3PIO_VIEW
           || values == X3PIO_GLOBAL;
}

x3pio_status x3pio_convert(const x3pio_info *info, const x3pio_region *region,
                           x3pio_values from, const x3pio_const_buffers *src,
                           x3pio_values to, const x3pio_buffers *dst)
{
    const char *message = "";
    if (info == NULL || src == NULL || dst == NULL || !values_valid(from)
        || !values_valid(to) || !x3pio_info_check(info, true, &message))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    x3pio_region box = {{0, 0, 0},
                        {info->size[0], info->size[1], info->size[2]}};
    if (region != NULL)
    {
        box = *region;
        for (size_t d = 0; d < 3; ++d)
        {
            if (box.count[d] == 0 || box.first[d] > info->size[d]
                || box.count[d] > info->size[d] - box.first[d])
            {
                return X3PIO_ERR_ARGUMENT;
            }
        }
    }
    const x3pio_transformation t = x3pio_snapped(&info->transformation);
    call c;
    if (!bind(info, from, src, to, dst, box.count, &c)
        || !sources_complete(info, &t, from, to, &c))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    for (size_t k = 0; k < box.count[2]; ++k)
    {
        for (size_t j = 0; j < box.count[1]; ++j)
        {
            const size_t row =
                ((box.first[2] + k) * info->size[1] + box.first[1] + j)
                    * info->size[0]
                + box.first[0];
            for (size_t i = 0; i < box.count[0]; i += BLOCK)
            {
                const size_t n =
                    box.count[0] - i < BLOCK ? box.count[0] - i : BLOCK;
                const size_t at[3] = {i, j, k};
                const x3pio_status status =
                    convert_run(info, &t, from, to, &c, at, row + i, n);
                if (status != X3PIO_OK)
                {
                    return status;
                }
            }
        }
    }
    return X3PIO_OK;
}

double x3pio_suggest_increment(x3pio_type type, double lowest, double highest)
{
    double range = 0.0;
    if (type == X3PIO_INT16)
    {
        range = 32767.0;
    }
    else if (type == X3PIO_INT32)
    {
        range = 2147483647.0;
    }
    else
    {
        return 1.0;
    }
    const double largest =
        fabs(lowest) > fabs(highest) ? fabs(lowest) : fabs(highest);
    const double step = largest / range;
    return (step > 0.0 && isfinite(step)) ? step : 1.0;
}
