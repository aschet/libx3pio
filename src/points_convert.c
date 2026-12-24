/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief From the stored numbers of points to their coordinates in metres.
 */

#include "points_convert.h"
#include <math.h>

void x3pio_points_convert(const x3pio_document *d, x3pio_points_mode mode,
                          const bool is_bound[3], double *const raw[3],
                          const unsigned char *flags, double *const values[3],
                          size_t first, size_t n)
{
    /* A rotation mixes the coordinates, so the global system needs all three,
     * whichever of them the program takes. */
    const bool global = mode == X3PIO_MODE_GLOBAL;
    for (size_t k = 0; k < 3; ++k)
    {
        if (!is_bound[k] && !global)
        {
            continue;
        }
        double *out = values[k];
        const x3pio_axis *axis = &d->axes[k];
        if (mode == X3PIO_MODE_DATA)
        {
            /* The numbers of the file, as they are. */
            memcpy(out, raw[k], n * sizeof *out);
        }
        else if (axis->type == X3PIO_AXIS_ABSOLUTE)
        {
            for (size_t i = 0; i < n; ++i)
            {
                out[i] =
                    flags[i] != 0 ? raw[k][i] * axis->increment : (double)NAN;
            }
        }
        else
        {
            for (size_t i = 0; i < n; ++i)
            {
                const size_t at = first + i;
                const size_t index =
                    k == 0 ? at % d->dims.size_x
                           : (at / d->dims.size_x) % d->dims.size_y;
                out[i] = (double)index * axis->increment;
            }
        }
    }
    for (size_t i = 0; global && i < n; ++i)
    {
        double point[3] = {values[0][i], values[1][i], values[2][i]};
        x3pio_transformation_to_global(&d->transformation, point, point);
        values[0][i] = point[0];
        values[1][i] = point[1];
        values[2][i] = point[2];
    }
}
