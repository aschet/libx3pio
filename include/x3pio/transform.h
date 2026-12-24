/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * Rigid transformations: where the view coordinate system lies in the global
 * one.
 *
 * A transformation turns view coordinates into global ones, `global =
 * rotation * view + offset`. To apply one to points, set it in a description
 * and convert them with x3pio_convert().
 */

#ifndef X3PIO_TRANSFORM_H
#define X3PIO_TRANSFORM_H

#include <x3pio/types.h>
#include <x3pio/x3pio_export.h>

#ifdef __cplusplus
extern "C"
{
#endif

/**
 * @return The transformation that changes nothing.
 */
X3PIO_API x3pio_transformation x3pio_identity(void);

/**
 * Chains two transformations.
 *
 * @param outer The transformation that is applied second.
 * @param inner The transformation that is applied first.
 * @return The transformation that does both.
 */
X3PIO_API x3pio_transformation x3pio_compose(x3pio_transformation outer,
                                             x3pio_transformation inner);

/**
 * @param transformation A transformation with a rotation matrix.
 * @return The transformation that undoes it.
 */
X3PIO_API x3pio_transformation
x3pio_invert(x3pio_transformation transformation);

/**
 * A rotation about an axis through the origin, by the right-hand rule.
 *
 * @param[in] axis The direction of the axis, of any length but 0.
 * @param radians The angle.
 * @param[out] transformation Receives the rotation, without an offset.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, a number is not finite or the
 * axis has no length.
 */
X3PIO_API x3pio_status x3pio_from_axis_angle(
    const double axis[3], double radians, x3pio_transformation *transformation);

/**
 * The frame of a part, as an alignment of a measuring machine builds it: the
 * origin, a point on the x axis and a point in the xy plane give directions.
 *
 * @param[in] origin The origin of the view system in the global one.
 * @param[in] x_axis The direction of the x axis.
 * @param[in] in_xy A direction in the xy plane, on the side of positive y.
 * @param[out] transformation Receives the frame.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, a number is not finite or the
 * directions span no plane.
 */
X3PIO_API x3pio_status x3pio_from_frame(const double origin[3],
                                        const double x_axis[3],
                                        const double in_xy[3],
                                        x3pio_transformation *transformation);

/**
 * A rotation given as a quaternion.
 *
 * @param[in] wxyz The quaternion, scalar part first; it is normalized.
 * @param[out] transformation Receives the rotation, without an offset.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, a number is not finite or the
 * quaternion has no length.
 */
X3PIO_API x3pio_status x3pio_from_quaternion(
    const double wxyz[4], x3pio_transformation *transformation);

/**
 * The rotation of a transformation as a quaternion of length 1, scalar part
 * first and not negative.
 *
 * @param transformation A transformation with a rotation matrix.
 * @param[out] wxyz Receives the quaternion.
 */
X3PIO_API void x3pio_to_quaternion(x3pio_transformation transformation,
                                   double wxyz[4]);

/**
 * The transformation as a matrix of 4 by 4 in row-major order, for column
 * vectors, as graphics and point cloud libraries take it.
 *
 * @param transformation The transformation.
 * @param[out] matrix Receives the matrix.
 */
X3PIO_API void x3pio_to_matrix4(x3pio_transformation transformation,
                                double matrix[16]);

/**
 * Moves the offset of a transformation to the middle of the box around points,
 * as the standard recommends, so that the stored numbers are small. The
 * rotation stays. Writing the points as #X3PIO_GLOBAL then puts them around
 * the origin of the view. A position of an instrument that the offset held is
 * replaced.
 *
 * @param[in,out] transformation The transformation.
 * @param[in] global The points in the global system, as `float` or `double`,
 * with their strides along u. A channel that is not bound leaves its offset.
 * @param count The number of points.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, no coordinate is bound or a
 * channel is invalid.
 */
X3PIO_API x3pio_status x3pio_center(x3pio_transformation *transformation,
                                    const x3pio_const_buffers *global,
                                    size_t count);

#ifdef __cplusplus
}
#endif

#endif /* X3PIO_TRANSFORM_H */
