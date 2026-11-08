/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * Conversion between stored values and metres.
 *
 * @par Stored Values and Metres
 * A file holds the values of an absolute axis in a type: int16_t, int32_t,
 * float or double. A stored value multiplied by the increment of the axis is
 * the coordinate in metres in the view coordinate system. A program uses the
 * highest of three layers that suffices:
 * - x3pio_read_data() and x3pio_write_data() transfer the stored values as the
 *   file has them, in the type of the axis, with the mask of the points that
 *   were measured.
 * - x3pio_decode_values() and x3pio_encode_values() convert between stored
 *   values and metres. They need the axis and no reader, writer or document.
 * - x3pio_read_points() and x3pio_write_points() transfer 3-d points in metres,
 *   and x3pio_read_z() and x3pio_write_z() transfer the z coordinates of all
 *   points.
 *
 * @par Points That Were Not Measured
 * A file of floats marks a point that was not measured by NaN in z. A file of
 * integers has no such value and keeps a mask of one bit for each point. Metres
 * mark it by NaN. The stored values of a point that was not measured are
 * whatever the file holds.
 *
 * @par Coordinate Systems
 * Metres are in the view coordinate system of the file. The transformation of
 * the document puts them in the global one: x3pio_read_points_in() and
 * x3pio_write_points_in() do it while the points are transferred, in double
 * precision, and x3pio_transformation_to_global() converts a single point.
 *
 * @par Increment
 * A file of integers trades range against resolution by the increment of its
 * axis. x3pio_suggest_increment_for_range() and x3pio_suggest_increment() give
 * the smallest increment that fits the values, and x3pio_write_z() uses
 * it if the z axis of the document has X3PIO_AUTO_INCREMENT.
 */

#ifndef X3PIO_CONVERT_H
#define X3PIO_CONVERT_H

#include <x3pio/document.h>
#include <x3pio/layout.h>
#include <x3pio/types.h>
#include <x3pio/x3pio_export.h>

#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * Converts stored values of an axis into coordinates in metres.
 *
 * `count` values in the type of the axis, as x3pio_read_data() delivers them in
 * the byte order of the machine, are multiplied by the increment of the axis.
 * The coordinate i is stored at `metres + i * layout->element_stride`. The
 * function needs neither a reader nor a document, so it works on data from any
 * source.
 *
 * A file of integers has no value for a point that was not measured, and
 * stores whatever it likes there. Pass the mask that x3pio_read_data()
 * delivered as `valid`, and such a point becomes NaN. Without a mask all points
 * count as measured, and a NaN of a file of floats stays NaN.
 *
 * @param[in] axis The axis of the values, for example the result of
 * x3pio_document_axis(). It has to be an absolute one with an increment.
 * @param[in] stored The values, which follow each other.
 * @param[in] valid The mask, a byte for each value that follows the others: 0
 * for a value that was not measured, any other number for one that was. May be
 * null.
 * @param count The number of values.
 * @param[in] layout The layout of the output buffer, of floats or doubles. Its
 * row stride is not used.
 * @param[out] metres The output buffer.
 * @retval X3PIO_ERR_ARGUMENT A pointer other than `valid` is null, the axis is
 * not an absolute one with an increment, or the layout is invalid.
 * @retval X3PIO_ERR_RANGE A coordinate does not fit the type of the buffer.
 */
X3PIO_API x3pio_status x3pio_decode_values(
    const x3pio_axis *axis, const void *stored, const unsigned char *valid,
    size_t count, const x3pio_layout *layout, void *metres);

/**
 * Converts coordinates in metres into stored values of an axis. It is the
 * inverse of x3pio_decode_values(), and the values are those that
 * x3pio_write_data() takes.
 *
 * The coordinates are divided by the increment of the axis. Integer results are
 * rounded to the nearest value, a tie to the even one. A NaN is a point that
 * was not measured: it becomes 0 for an integer type, which has no value for
 * it, and stays NaN for a float type. `valid` receives the mask that
 * x3pio_write_data() needs to keep such a point of a file of integers.
 *
 * @param[in] axis The axis of the values. It has to be an absolute one with an
 * increment, so the axis of a document that has X3PIO_AUTO_INCREMENT is not
 * valid before x3pio_suggest_increment() has determined one.
 * @param[in] metres The coordinates.
 * @param count The number of coordinates.
 * @param[in] layout The layout of the input buffer, of floats or doubles. Its
 * row stride is not used.
 * @param[out] stored The values, which follow each other.
 * @param[out] valid Receives a byte for each value: 0 for a NaN, else 1. May be
 * null.
 * @retval X3PIO_ERR_ARGUMENT A pointer other than `valid` is null, the axis is
 * not an absolute one with an increment, or the layout is invalid.
 * @retval X3PIO_ERR_RANGE A coordinate does not fit the type of the axis.
 */
X3PIO_API x3pio_status x3pio_encode_values(const x3pio_axis *axis,
                                           const void *metres, size_t count,
                                           const x3pio_layout *layout,
                                           void *stored, unsigned char *valid);

/**
 * Returns the increment that uses the range of an integer type best for z
 * coordinates between `lowest` and `highest` metres, or 1 for a floating point
 * type.
 *
 * @param type The type of the axis.
 * @param lowest The lowest z coordinate in metres.
 * @param highest The highest z coordinate in metres.
 */
X3PIO_API double x3pio_suggest_increment_for_range(x3pio_type type,
                                                   double lowest,
                                                   double highest);

/**
 * Determines the increment for a matrix of z coordinates in metres, as
 * x3pio_write_z() does: the range of the finite z coordinates is determined and
 * passed to x3pio_suggest_increment_for_range(). It is for x3pio_write_data()
 * with an integer type.
 *
 * @param type The type of the axis.
 * @param[in] layout The layout of the buffer.
 * @param[in] z The z coordinates.
 * @param rows The number of rows of the matrix of the program.
 * @param columns The number of columns of the matrix of the program.
 * @param[out] increment Receives the increment.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null or the layout is invalid.
 */
X3PIO_API x3pio_status x3pio_suggest_increment(x3pio_type type,
                                               const x3pio_layout *layout,
                                               const void *z, size_t rows,
                                               size_t columns,
                                               double *increment);

#ifdef __cplusplus
}
#endif

#endif /* X3PIO_CONVERT_H */
