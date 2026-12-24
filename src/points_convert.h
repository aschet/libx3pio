/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief From the stored numbers of points to their coordinates in metres.
 */

#ifndef X3PIO_SRC_POINTS_CONVERT_H
#define X3PIO_SRC_POINTS_CONVERT_H

#include "common.h"
#include "document.h"

/** What the numbers of a call turn into. */
typedef enum x3pio_points_mode
{
    /** The numbers of the file, as they are. */
    X3PIO_MODE_DATA,
    /** Metres in the view coordinate system. */
    X3PIO_MODE_POINTS,
    /** Metres in the global coordinate system. */
    X3PIO_MODE_GLOBAL
} x3pio_points_mode;

/**
 * Turns the stored numbers of points into what a call asks for.
 *
 * The points `first` to `first + n - 1` of the file are converted. An absolute
 * axis takes its numbers from `raw` and gives NaN where the point is missing;
 * an incremental one gives the index of the point times its increment.
 * X3PIO_MODE_GLOBAL computes all three coordinates, bound or not, so it needs
 * `raw` and `values` of all three.
 *
 * @param[in] document The document with the axes.
 * @param mode What the numbers turn into.
 * @param is_bound Whether a coordinate is wanted.
 * @param[in] raw The stored numbers of the coordinates that are wanted and
 * absolute.
 * @param[in] flags For each point, 0 if it is missing.
 * @param[out] values Receives the numbers of the coordinates that are wanted.
 * @param first The index of the first point in the file.
 * @param n The number of points.
 */
void x3pio_points_convert(const x3pio_document *document,
                          x3pio_points_mode mode, const bool is_bound[3],
                          double *const raw[3], const unsigned char *flags,
                          double *const values[3], size_t first, size_t n);

/**
 * x3pio_suggest_increment() for the z coordinates of a buffer minus `level`,
 * which is what a file holds of z coordinates of the global system.
 */
x3pio_status x3pio_suggest_increment_below(x3pio_type type,
                                           const x3pio_layout *layout,
                                           const void *z, size_t rows,
                                           size_t columns, double level,
                                           double *increment);

#endif /* X3PIO_SRC_POINTS_CONVERT_H */
