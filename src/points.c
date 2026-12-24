/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief The conversion of a block of points between the three kinds of
 * numbers.
 */

#include "points.h"
#include <math.h>

void x3pio_points_derived(const x3pio_info *info,
                          const x3pio_transformation *snapped,
                          x3pio_values from, const bool bound[3],
                          bool derived[3])
{
    for (size_t j = 0; j < 3; ++j)
    {
        if (from == X3PIO_GLOBAL)
        {
            /* view = transposed rotation times (global - offset): the column j
             * of the rotation names what goes into the coordinate j. */
            derived[j] = true;
            for (size_t i = 0; i < 3; ++i)
            {
                derived[j] =
                    derived[j]
                    && (snapped->rotation[3 * i + j] == 0.0 || bound[i]);
            }
        }
        else
        {
            derived[j] =
                bound[j]
                && !(from == X3PIO_STORED && info->axes[j].incremental);
        }
    }
}

void x3pio_points_need(const x3pio_transformation *snapped, x3pio_values to,
                       size_t axis, bool needed[3])
{
    if (to != X3PIO_GLOBAL)
    {
        needed[axis] = true;
        return;
    }
    for (size_t j = 0; j < 3; ++j)
    {
        needed[j] = needed[j] || snapped->rotation[3 * axis + j] != 0.0;
    }
}

void x3pio_points_to_view(const x3pio_info *info,
                          const x3pio_transformation *snapped,
                          x3pio_values from, const bool derived[3],
                          const x3pio_points *points, size_t n)
{
    const double *r = snapped->rotation;
    if (from == X3PIO_STORED)
    {
        for (size_t j = 0; j < 3; ++j)
        {
            for (size_t i = 0; derived[j] && i < n; ++i)
            {
                points->v[j][i] *= info->axes[j].increment;
            }
        }
    }
    else if (from == X3PIO_GLOBAL)
    {
        for (size_t i = 0; i < n; ++i)
        {
            double g[3];
            for (size_t k = 0; k < 3; ++k)
            {
                g[k] = points->v[k][i] - snapped->offset[k];
            }
            for (size_t j = 0; j < 3; ++j)
            {
                if (!derived[j])
                {
                    continue;
                }
                /* A term with a rotation element of 0 is left out, so that a
                 * number that is not known does not spread. */
                double sum = 0.0;
                for (size_t k = 0; k < 3; ++k)
                {
                    if (r[3 * k + j] != 0.0)
                    {
                        sum += r[3 * k + j] * g[k];
                    }
                }
                points->v[j][i] = sum;
            }
        }
    }
    for (size_t i = 0; derived[2] && i < n; ++i)
    {
        if (points->flags[i] == 0)
        {
            points->v[2][i] = NAN;
        }
    }
}

void x3pio_points_grid(const x3pio_info *info, size_t axis, size_t first,
                       double *out, size_t n)
{
    const size_t columns = info->size[0];
    const size_t rows = info->size[1];
    const double step = info->axes[axis].increment;
    for (size_t i = 0; i < n; ++i)
    {
        const size_t at = first + i;
        size_t index = at % columns;
        if (axis == 1)
        {
            index = at / columns % rows;
        }
        out[i] = (double)index * step;
    }
}

void x3pio_points_from_view(const x3pio_info *info,
                            const x3pio_transformation *snapped,
                            x3pio_values to, const bool wanted[3],
                            const x3pio_points *points, size_t n)
{
    if (to == X3PIO_STORED)
    {
        for (size_t k = 0; k < 3; ++k)
        {
            for (size_t i = 0; wanted[k] && i < n; ++i)
            {
                points->v[k][i] /= info->axes[k].increment;
            }
        }
        return;
    }
    if (to != X3PIO_GLOBAL)
    {
        return;
    }
    const double *r = snapped->rotation;
    for (size_t i = 0; i < n; ++i)
    {
        double view[3];
        for (size_t j = 0; j < 3; ++j)
        {
            view[j] = points->v[j][i];
        }
        for (size_t k = 0; k < 3; ++k)
        {
            if (!wanted[k])
            {
                continue;
            }
            double sum = snapped->offset[k];
            for (size_t j = 0; j < 3; ++j)
            {
                if (r[3 * k + j] != 0.0)
                {
                    sum += r[3 * k + j] * view[j];
                }
            }
            /* The z of a point that is not measured is NaN in every system. */
            points->v[k][i] =
                k == 2 && points->flags[i] == 0 ? (double)NAN : sum;
        }
    }
}
