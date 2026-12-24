/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief The conversion of a block of points between the three kinds of
 * numbers, which the reader, the writer and x3pio_convert() share.
 *
 * A block goes from its source to metres in the view system, and from there to
 * what is asked for.
 */

#ifndef X3PIO_SRC_POINTS_H
#define X3PIO_SRC_POINTS_H

#include "common.h"

/** A block of points: the arrays have room for the same number of points. */
typedef struct x3pio_points
{
    /** The numbers of x, y and z. */
    double *v[3];
    /** For each point, 0 if it is not measured. */
    unsigned char *flags;
} x3pio_points;

/**
 * Tells which view coordinates can be had from a source: those of incremental
 * axes always, since the grid gives them, and those of stored axes from the
 * channels that are bound.
 *
 * @param[in] info The description.
 * @param[in] snapped Its transformation, from x3pio_snapped().
 * @param from What the numbers of the source mean.
 * @param[in] bound Which of x, y and z the source has.
 * @param[out] derived Which view coordinates follow from the source alone,
 * without the grid.
 */
void x3pio_points_derived(const x3pio_info *info,
                          const x3pio_transformation *snapped,
                          x3pio_values from, const bool bound[3],
                          bool derived[3]);

/**
 * The view coordinates that a coordinate of a target depends on.
 *
 * @param[in] snapped The transformation.
 * @param to What the numbers of the target mean.
 * @param axis The coordinate of the target.
 * @param[in,out] needed Gets true for each view coordinate that is needed.
 */
void x3pio_points_need(const x3pio_transformation *snapped, x3pio_values to,
                       size_t axis, bool needed[3]);

/**
 * Turns the numbers of a source into view coordinates, in place. A view
 * coordinate that is not derived is left as it is.
 *
 * @param[in] info The description.
 * @param[in] snapped Its transformation, from x3pio_snapped().
 * @param from What the numbers mean.
 * @param[in] derived What x3pio_points_derived() gave.
 * @param[in,out] points The block; the z of a point that is not measured
 * becomes NaN.
 * @param n The number of points.
 */
void x3pio_points_to_view(const x3pio_info *info,
                          const x3pio_transformation *snapped,
                          x3pio_values from, const bool derived[3],
                          const x3pio_points *points, size_t n);

/**
 * Sets the view coordinate of an incremental axis to the grid.
 *
 * @param[in] info The description.
 * @param axis The axis, which is incremental.
 * @param first The index of the first point of the block in the file.
 * @param[out] out Receives the coordinates.
 * @param n The number of points.
 */
void x3pio_points_grid(const x3pio_info *info, size_t axis, size_t first,
                       double *out, size_t n);

/**
 * Turns view coordinates into what a target asks for, in place. In the global
 * system all three view coordinates are needed where the transformation mixes
 * them; the ones that are not needed are not read.
 *
 * @param[in] info The description.
 * @param[in] snapped Its transformation, from x3pio_snapped().
 * @param to What the numbers have to mean.
 * @param[in] wanted Which coordinates of the target are wanted.
 * @param[in,out] points The block.
 * @param n The number of points.
 */
void x3pio_points_from_view(const x3pio_info *info,
                            const x3pio_transformation *snapped,
                            x3pio_values to, const bool wanted[3],
                            const x3pio_points *points, size_t n);

#endif /* X3PIO_SRC_POINTS_H */
