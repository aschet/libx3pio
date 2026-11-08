/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Texts of the status codes, sizes of the types, and the initial values
 * of the plain structures.
 */

#include "common.h"
#include "document.h"
#include <limits.h>
#include <math.h>

/* The format counts in 8-bit bytes and stores IEEE 754 numbers. */
_Static_assert(CHAR_BIT == 8, "the format counts in 8-bit bytes");
_Static_assert(sizeof(float) == 4, "float has to be binary32");
_Static_assert(sizeof(double) == 8, "double has to be binary64");

const char *x3pio_status_string(x3pio_status status)
{
    switch (status)
    {
    case X3PIO_OK:
        return "no error";
    case X3PIO_ERR_ARGUMENT:
        return "invalid argument";
    case X3PIO_ERR_STATE:
        return "the call does not fit the state of the handle";
    case X3PIO_ERR_IO:
        return "input or output error";
    case X3PIO_ERR_FORMAT:
        return "not an x3p file, or a damaged one";
    case X3PIO_ERR_UNSUPPORTED:
        return "a feature of the file is not supported";
    case X3PIO_ERR_RANGE:
        return "a number does not fit its type";
    case X3PIO_ERR_CHECKSUM:
        return "a checksum does not match the data";
    case X3PIO_ERR_MEMORY:
        return "out of memory";
    }
    return "unknown status";
}

x3pio_compression x3pio_compression_default(void)
{
    return (x3pio_compression){X3PIO_COMPRESS_DEFLATE, -1};
}

x3pio_transformation x3pio_transformation_identity(void)
{
    return (x3pio_transformation){{1, 0, 0, 0, 1, 0, 0, 0, 1}, {0, 0, 0}};
}

void x3pio_transformation_init(x3pio_transformation *transformation)
{
    if (transformation != NULL)
    {
        *transformation = x3pio_transformation_identity();
    }
}

void x3pio_compression_init(x3pio_compression *compression)
{
    if (compression != NULL)
    {
        *compression = x3pio_compression_default();
    }
}

bool x3pio_transformation_has_rotation(
    const x3pio_transformation *transformation)
{
    static const double identity[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (size_t i = 0; i < 9; ++i)
    {
        if (transformation->rotation[i] != identity[i])
        {
            return true;
        }
    }
    return false;
}

void x3pio_transformation_to_global(const x3pio_transformation *transformation,
                                    const double v[3], double g[3])
{
    const double a = v[0];
    const double b = v[1];
    const double c = v[2];
    g[0] = transformation->rotation[0] * a + transformation->rotation[1] * b
           + transformation->rotation[2] * c + transformation->offset[0];
    g[1] = transformation->rotation[3] * a + transformation->rotation[4] * b
           + transformation->rotation[5] * c + transformation->offset[1];
    g[2] = transformation->rotation[6] * a + transformation->rotation[7] * b
           + transformation->rotation[8] * c + transformation->offset[2];
}

void x3pio_transformation_to_view(const x3pio_transformation *transformation,
                                  const double g[3], double v[3])
{
    const double a = g[0] - transformation->offset[0];
    const double b = g[1] - transformation->offset[1];
    const double c = g[2] - transformation->offset[2];
    /* The inverse of a rotation is its transpose. */
    v[0] = transformation->rotation[0] * a + transformation->rotation[3] * b
           + transformation->rotation[6] * c;
    v[1] = transformation->rotation[1] * a + transformation->rotation[4] * b
           + transformation->rotation[7] * c;
    v[2] = transformation->rotation[2] * a + transformation->rotation[5] * b
           + transformation->rotation[8] * c;
}

bool x3pio_transformation_is_valid(const x3pio_transformation *transformation,
                                   const char **message)
{
    const char *reason = "";
    if (transformation == NULL)
    {
        reason = "No transformation";
    }
    else if (x3pio_transformation_valid(transformation, &reason))
    {
        return true;
    }
    if (message != NULL)
    {
        *message = reason;
    }
    return false;
}

x3pio_status x3pio_transformation_compose(const x3pio_transformation *outer,
                                          const x3pio_transformation *inner,
                                          x3pio_transformation *result)
{
    if (outer == NULL || inner == NULL || result == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    x3pio_transformation composed;
    for (size_t i = 0; i < 3; ++i)
    {
        for (size_t j = 0; j < 3; ++j)
        {
            double sum = 0.0;
            for (size_t k = 0; k < 3; ++k)
            {
                sum += outer->rotation[3 * i + k] * inner->rotation[3 * k + j];
            }
            composed.rotation[3 * i + j] = sum;
        }
        composed.offset[i] = outer->rotation[3 * i] * inner->offset[0]
                             + outer->rotation[3 * i + 1] * inner->offset[1]
                             + outer->rotation[3 * i + 2] * inner->offset[2]
                             + outer->offset[i];
    }
    *result = composed;
    return X3PIO_OK;
}

x3pio_status x3pio_transformation_invert(const x3pio_transformation *t,
                                         x3pio_transformation *result)
{
    if (t == NULL || result == NULL || !x3pio_transformation_is_valid(t, NULL))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    x3pio_transformation inverse;
    for (size_t i = 0; i < 3; ++i)
    {
        for (size_t j = 0; j < 3; ++j)
        {
            inverse.rotation[3 * i + j] = t->rotation[3 * j + i];
        }
    }
    for (size_t i = 0; i < 3; ++i)
    {
        inverse.offset[i] = -(inverse.rotation[3 * i] * t->offset[0]
                              + inverse.rotation[3 * i + 1] * t->offset[1]
                              + inverse.rotation[3 * i + 2] * t->offset[2]);
    }
    *result = inverse;
    return X3PIO_OK;
}

/* The number of the unit in a full turn, or 0 for something that is not a
 * unit. */
static double turn_in(x3pio_angle_unit unit)
{
    switch (unit)
    {
    case X3PIO_ANGLE_RADIANS:
        return 2.0 * 3.14159265358979323846;
    case X3PIO_ANGLE_DEGREES:
        return 360.0;
    case X3PIO_ANGLE_GRADIANS:
        return 400.0;
    }
    return 0.0;
}

x3pio_status x3pio_transformation_from_axis_angle(const double axis[3],
                                                  double angle,
                                                  x3pio_angle_unit unit,
                                                  x3pio_transformation *result)
{
    const double turn = turn_in(unit);
    if (axis == NULL || result == NULL || !isfinite(angle) || turn == 0.0)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    angle = angle / turn * 2.0 * 3.14159265358979323846;
    const double length =
        sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    if (!isfinite(length) || length == 0.0)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    const double x = axis[0] / length;
    const double y = axis[1] / length;
    const double z = axis[2] / length;
    const double c = cos(angle);
    const double s = sin(angle);
    const double t = 1.0 - c;
    /* Rodrigues' formula. */
    const double rotation[9] = {
        c + x * x * t,     x * y * t - z * s, x * z * t + y * s,
        y * x * t + z * s, c + y * y * t,     y * z * t - x * s,
        z * x * t - y * s, z * y * t + x * s, c + z * z * t};
    *result = x3pio_transformation_identity();
    memcpy(result->rotation, rotation, sizeof rotation);
    return X3PIO_OK;
}

x3pio_status x3pio_transformation_to_axis_angle(const x3pio_transformation *t,
                                                double axis[3], double *angle,
                                                x3pio_angle_unit unit)
{
    const double turn = turn_in(unit);
    double q[4];
    if (axis == NULL || angle == NULL || turn == 0.0
        || x3pio_transformation_to_quaternion(t, q) != X3PIO_OK)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    /* The scalar part is not negative, so the angle is at most a half turn. */
    const double sine = sqrt(q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (sine < 1e-15)
    {
        axis[0] = 0.0;
        axis[1] = 0.0;
        axis[2] = 1.0;
        *angle = 0.0;
        return X3PIO_OK;
    }
    axis[0] = q[1] / sine;
    axis[1] = q[2] / sine;
    axis[2] = q[3] / sine;
    *angle = 2.0 * atan2(sine, q[0]) / (2.0 * 3.14159265358979323846) * turn;
    return X3PIO_OK;
}

x3pio_status x3pio_transformation_from_frame(const double origin[3],
                                             const double x_axis[3],
                                             const double xy_plane[3],
                                             x3pio_transformation *result)
{
    if (origin == NULL || x_axis == NULL || xy_plane == NULL || result == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    for (size_t i = 0; i < 3; ++i)
    {
        if (!isfinite(origin[i]) || !isfinite(x_axis[i])
            || !isfinite(xy_plane[i]))
        {
            return X3PIO_ERR_ARGUMENT;
        }
    }
    const double xl = sqrt(x_axis[0] * x_axis[0] + x_axis[1] * x_axis[1]
                           + x_axis[2] * x_axis[2]);
    if (xl == 0.0)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    const double x[3] = {x_axis[0] / xl, x_axis[1] / xl, x_axis[2] / xl};
    double z[3] = {x[1] * xy_plane[2] - x[2] * xy_plane[1],
                   x[2] * xy_plane[0] - x[0] * xy_plane[2],
                   x[0] * xy_plane[1] - x[1] * xy_plane[0]};
    const double zl = sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    /* A vector nearly parallel to the x axis defines no plane. */
    const double pl = sqrt(xy_plane[0] * xy_plane[0] + xy_plane[1] * xy_plane[1]
                           + xy_plane[2] * xy_plane[2]);
    if (pl == 0.0 || zl <= 1e-9 * pl)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    for (size_t i = 0; i < 3; ++i)
    {
        z[i] /= zl;
    }
    const double y[3] = {z[1] * x[2] - z[2] * x[1], z[2] * x[0] - z[0] * x[2],
                         z[0] * x[1] - z[1] * x[0]};
    /* The axes are the columns of the rotation. */
    for (size_t i = 0; i < 3; ++i)
    {
        result->rotation[3 * i] = x[i];
        result->rotation[3 * i + 1] = y[i];
        result->rotation[3 * i + 2] = z[i];
        result->offset[i] = origin[i];
    }
    return X3PIO_OK;
}

x3pio_status x3pio_transformation_from_quaternion(const double q[4],
                                                  x3pio_transformation *result)
{
    if (q == NULL || result == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    for (size_t i = 0; i < 4; ++i)
    {
        if (!isfinite(q[i]))
        {
            return X3PIO_ERR_ARGUMENT;
        }
    }
    const double length =
        sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (!isfinite(length) || length == 0.0)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    const double w = q[0] / length;
    const double x = q[1] / length;
    const double y = q[2] / length;
    const double z = q[3] / length;
    const double rotation[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - w * z),
                                2 * (x * z + w * y),     2 * (x * y + w * z),
                                1 - 2 * (x * x + z * z), 2 * (y * z - w * x),
                                2 * (x * z - w * y),     2 * (y * z + w * x),
                                1 - 2 * (x * x + y * y)};
    *result = x3pio_transformation_identity();
    memcpy(result->rotation, rotation, sizeof rotation);
    return X3PIO_OK;
}

x3pio_status x3pio_transformation_to_quaternion(const x3pio_transformation *t,
                                                double q[4])
{
    if (t == NULL || q == NULL || !x3pio_transformation_is_valid(t, NULL))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    const double *r = t->rotation;
    const double trace = r[0] + r[4] + r[8];
    double w;
    double x;
    double y;
    double z;
    /* The largest of the four squares gives the best conditioned divisor. */
    if (trace > r[0] && trace > r[4] && trace > r[8])
    {
        const double s = 2.0 * sqrt(1.0 + trace);
        w = 0.25 * s;
        x = (r[7] - r[5]) / s;
        y = (r[2] - r[6]) / s;
        z = (r[3] - r[1]) / s;
    }
    else if (r[0] >= r[4] && r[0] >= r[8])
    {
        const double s = 2.0 * sqrt(1.0 + r[0] - r[4] - r[8]);
        w = (r[7] - r[5]) / s;
        x = 0.25 * s;
        y = (r[1] + r[3]) / s;
        z = (r[2] + r[6]) / s;
    }
    else if (r[4] >= r[8])
    {
        const double s = 2.0 * sqrt(1.0 + r[4] - r[0] - r[8]);
        w = (r[2] - r[6]) / s;
        x = (r[1] + r[3]) / s;
        y = 0.25 * s;
        z = (r[5] + r[7]) / s;
    }
    else
    {
        const double s = 2.0 * sqrt(1.0 + r[8] - r[0] - r[4]);
        w = (r[3] - r[1]) / s;
        x = (r[2] + r[6]) / s;
        y = (r[5] + r[7]) / s;
        z = 0.25 * s;
    }
    const double length = sqrt(w * w + x * x + y * y + z * z);
    q[0] = w / length;
    q[1] = x / length;
    q[2] = y / length;
    q[3] = z / length;
    /* q and -q are the same rotation: the scalar part is not negative, and for
     * a half turn, whose scalar part is 0 up to rounding, the first number
     * that is not 0 is positive. */
    if (fabs(q[0]) < 1e-12)
    {
        q[0] = 0.0;
    }
    size_t first = 0;
    while (first < 3 && fabs(q[first]) < 1e-12)
    {
        ++first;
    }
    if (q[first] < 0.0)
    {
        for (size_t i = 0; i < 4; ++i)
        {
            q[i] = -q[i];
        }
    }
    return X3PIO_OK;
}

void x3pio_transformation_to_matrix(const x3pio_transformation *t,
                                    double matrix[16])
{
    for (size_t i = 0; i < 3; ++i)
    {
        for (size_t j = 0; j < 3; ++j)
        {
            matrix[4 * i + j] = t->rotation[3 * i + j];
        }
        matrix[4 * i + 3] = t->offset[i];
    }
    matrix[12] = 0.0;
    matrix[13] = 0.0;
    matrix[14] = 0.0;
    matrix[15] = 1.0;
}

x3pio_status x3pio_transformation_from_matrix(const double matrix[16],
                                              x3pio_transformation *result)
{
    if (matrix == NULL || result == NULL || matrix[12] != 0.0
        || matrix[13] != 0.0 || matrix[14] != 0.0 || matrix[15] != 1.0)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    x3pio_transformation t;
    for (size_t i = 0; i < 3; ++i)
    {
        for (size_t j = 0; j < 3; ++j)
        {
            t.rotation[3 * i + j] = matrix[4 * i + j];
        }
        t.offset[i] = matrix[4 * i + 3];
    }
    if (!x3pio_transformation_is_valid(&t, NULL))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    *result = t;
    return X3PIO_OK;
}

const char *x3pio_version(void)
{
    return X3PIO_VERSION_STRING;
}
