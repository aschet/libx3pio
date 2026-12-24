/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * Conversion of points that are in memory, without a file.
 */

#ifndef X3PIO_CONVERT_H
#define X3PIO_CONVERT_H

#include <x3pio/types.h>
#include <x3pio/x3pio_export.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * Converts points from one kind of numbers to another, as x3pio_read() and
 * x3pio_write() do.
 *
 * The description gives the axes and the transformation, and the size that
 * places the points of incremental axes. A coordinate of an incremental axis
 * comes from the index of a point, so `src` need not hold it. A channel of
 * `dst` needs the channels of `src` that it depends on: the same axis, or with
 * #X3PIO_GLOBAL on either side all axes that the rotation mixes into it. A
 * point is not measured if its number in `src.valid` is 0 or a coordinate that
 * is read is not finite; its z is NaN, and its x and y are NaN where they
 * depend on what is not known. `dst` may be the buffers of `src` with the same
 * types and strides.
 *
 * @param[in] info The description.
 * @param[in] region The points that the buffers hold, or null for all.
 * @param from What the numbers of `src` mean.
 * @param[in] src The buffers that give the points.
 * @param to What the numbers of `dst` have to mean.
 * @param[in] dst The buffers that receive them.
 * @retval X3PIO_ERR_ARGUMENT The description or the region is invalid, no
 * channel of `dst` is bound, one that it depends on is missing, or a type or a
 * stride is invalid.
 * @retval X3PIO_ERR_RANGE A number does not fit the type of its channel.
 */
X3PIO_API x3pio_status x3pio_convert(const x3pio_info *info,
                                     const x3pio_region *region,
                                     x3pio_values from,
                                     const x3pio_const_buffers *src,
                                     x3pio_values to, const x3pio_buffers *dst);

/**
 * The increment with which the integers of a type use their range for view
 * coordinates between two bounds. It is what #X3PIO_AUTO_INCREMENT stands for,
 * for a writer that gets the points in several calls and knows their range.
 *
 * @param type The type of the axis.
 * @param lowest The lowest coordinate in metres.
 * @param highest The highest coordinate in metres.
 * @return The increment; 1 for a type that is no integer and for a range that
 * is only 0 or not finite.
 */
X3PIO_API double x3pio_suggest_increment(x3pio_type type, double lowest,
                                         double highest);

#ifdef __cplusplus
}
#endif

#endif /* X3PIO_CONVERT_H */
