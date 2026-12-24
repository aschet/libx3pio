/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Rigid transformations.
 */

#include "transform.h"
#include "channel.h"
#include <math.h>

/* The largest deviation of a rotation from an orthonormal matrix, which covers
 * numbers that a file states with six digits. */
#define ROTATION_TOLERANCE 1e-5
/* What is rounding of an element of 0, 1 or -1. */
#define ROUNDING 1e-12

x3pio_transformation x3pio_identity(void)
{
    return (x3pio_transformation){{1, 0, 0, 0, 1, 0, 0, 0, 1}, {0, 0, 0}};
}

bool x3pio_transformation_check(const x3pio_transformation *transformation,
                                const char **message)
{
    const double *r = transformation->rotation;
    for (size_t i = 0; i < 3; ++i)
    {
        if (!isfinite(transformation->offset[i]))
        {
            *message = "The offset of an axis must be finite";
            return false;
        }
    }
    for (size_t i = 0; i < 3; ++i)
    {
        for (size_t j = 0; j < 3; ++j)
        {
            double dot = 0.0;
            for (size_t k = 0; k < 3; ++k)
            {
                dot += r[3 * i + k] * r[3 * j + k];
            }
            if (!(fabs(dot - (i == j ? 1.0 : 0.0)) <= ROTATION_TOLERANCE))
            {
                *message = "The rotation matrix must be orthonormal";
                return false;
            }
        }
    }
    const double det = r[0] * (r[4] * r[8] - r[5] * r[7])
                       - r[1] * (r[3] * r[8] - r[5] * r[6])
                       + r[2] * (r[3] * r[7] - r[4] * r[6]);
    if (!(fabs(det - 1.0) <= ROTATION_TOLERANCE))
    {
        *message = "The rotation matrix must not mirror (determinant 1)";
        return false;
    }
    return true;
}

x3pio_transformation x3pio_snapped(const x3pio_transformation *transformation)
{
    x3pio_transformation t = *transformation;
    for (size_t i = 0; i < 9; ++i)
    {
        const double r = t.rotation[i];
        if (fabs(r) < ROUNDING)
        {
            t.rotation[i] = 0.0;
        }
        else if (fabs(fabs(r) - 1.0) < ROUNDING)
        {
            t.rotation[i] = r > 0.0 ? 1.0 : -1.0;
        }
    }
    return t;
}

bool x3pio_rotates(const x3pio_transformation *snapped)
{
    static const double identity[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    for (size_t i = 0; i < 9; ++i)
    {
        if (snapped->rotation[i] != identity[i])
        {
            return true;
        }
    }
    return false;
}

x3pio_transformation x3pio_compose(x3pio_transformation outer,
                                   x3pio_transformation inner)
{
    x3pio_transformation composed;
    for (size_t i = 0; i < 3; ++i)
    {
        for (size_t j = 0; j < 3; ++j)
        {
            double sum = 0.0;
            for (size_t k = 0; k < 3; ++k)
            {
                sum += outer.rotation[3 * i + k] * inner.rotation[3 * k + j];
            }
            composed.rotation[3 * i + j] = sum;
        }
        composed.offset[i] = outer.rotation[3 * i] * inner.offset[0]
                             + outer.rotation[3 * i + 1] * inner.offset[1]
                             + outer.rotation[3 * i + 2] * inner.offset[2]
                             + outer.offset[i];
    }
    return composed;
}

x3pio_transformation x3pio_invert(x3pio_transformation t)
{
    x3pio_transformation inverse;
    for (size_t i = 0; i < 3; ++i)
    {
        for (size_t j = 0; j < 3; ++j)
        {
            /* The inverse of a rotation is its transpose. */
            inverse.rotation[3 * i + j] = t.rotation[3 * j + i];
        }
    }
    for (size_t i = 0; i < 3; ++i)
    {
        inverse.offset[i] = -(inverse.rotation[3 * i] * t.offset[0]
                              + inverse.rotation[3 * i + 1] * t.offset[1]
                              + inverse.rotation[3 * i + 2] * t.offset[2]);
    }
    return inverse;
}

x3pio_status x3pio_from_axis_angle(const double axis[3], double radians,
                                   x3pio_transformation *transformation)
{
    if (axis == NULL || transformation == NULL || !isfinite(radians))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    const double length =
        sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]);
    if (!isfinite(length) || length == 0.0)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    const double x = axis[0] / length;
    const double y = axis[1] / length;
    const double z = axis[2] / length;
    const double c = cos(radians);
    const double s = sin(radians);
    const double t = 1.0 - c;
    /* Rodrigues' formula. */
    const double rotation[9] = {
        c + x * x * t,     x * y * t - z * s, x * z * t + y * s,
        y * x * t + z * s, c + y * y * t,     y * z * t - x * s,
        z * x * t - y * s, z * y * t + x * s, c + z * z * t};
    *transformation = x3pio_identity();
    memcpy(transformation->rotation, rotation, sizeof rotation);
    return X3PIO_OK;
}

x3pio_status x3pio_from_frame(const double origin[3], const double x_axis[3],
                              const double in_xy[3],
                              x3pio_transformation *transformation)
{
    if (origin == NULL || x_axis == NULL || in_xy == NULL
        || transformation == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    for (size_t i = 0; i < 3; ++i)
    {
        if (!isfinite(origin[i]) || !isfinite(x_axis[i]) || !isfinite(in_xy[i]))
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
    double z[3] = {x[1] * in_xy[2] - x[2] * in_xy[1],
                   x[2] * in_xy[0] - x[0] * in_xy[2],
                   x[0] * in_xy[1] - x[1] * in_xy[0]};
    const double zl = sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    /* A vector nearly parallel to the x axis defines no plane. */
    const double pl =
        sqrt(in_xy[0] * in_xy[0] + in_xy[1] * in_xy[1] + in_xy[2] * in_xy[2]);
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
        transformation->rotation[3 * i] = x[i];
        transformation->rotation[3 * i + 1] = y[i];
        transformation->rotation[3 * i + 2] = z[i];
        transformation->offset[i] = origin[i];
    }
    return X3PIO_OK;
}

x3pio_status x3pio_from_quaternion(const double wxyz[4],
                                   x3pio_transformation *transformation)
{
    if (wxyz == NULL || transformation == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    for (size_t i = 0; i < 4; ++i)
    {
        if (!isfinite(wxyz[i]))
        {
            return X3PIO_ERR_ARGUMENT;
        }
    }
    const double length = sqrt(wxyz[0] * wxyz[0] + wxyz[1] * wxyz[1]
                               + wxyz[2] * wxyz[2] + wxyz[3] * wxyz[3]);
    if (!isfinite(length) || length == 0.0)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    const double w = wxyz[0] / length;
    const double x = wxyz[1] / length;
    const double y = wxyz[2] / length;
    const double z = wxyz[3] / length;
    const double rotation[9] = {1 - 2 * (y * y + z * z), 2 * (x * y - w * z),
                                2 * (x * z + w * y),     2 * (x * y + w * z),
                                1 - 2 * (x * x + z * z), 2 * (y * z - w * x),
                                2 * (x * z - w * y),     2 * (y * z + w * x),
                                1 - 2 * (x * x + y * y)};
    *transformation = x3pio_identity();
    memcpy(transformation->rotation, rotation, sizeof rotation);
    return X3PIO_OK;
}

void x3pio_to_quaternion(x3pio_transformation transformation, double wxyz[4])
{
    const double *r = transformation.rotation;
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
    wxyz[0] = w / length;
    wxyz[1] = x / length;
    wxyz[2] = y / length;
    wxyz[3] = z / length;
    /* q and -q are the same rotation: the scalar part is not negative, and for
     * a half turn, whose scalar part is 0 up to rounding, the first number
     * that is not 0 is positive. */
    if (fabs(wxyz[0]) < 1e-12)
    {
        wxyz[0] = 0.0;
    }
    size_t first = 0;
    while (first < 3 && fabs(wxyz[first]) < 1e-12)
    {
        ++first;
    }
    if (wxyz[first] < 0.0)
    {
        for (size_t i = 0; i < 4; ++i)
        {
            wxyz[i] = -wxyz[i];
        }
    }
}

void x3pio_to_matrix4(x3pio_transformation transformation, double matrix[16])
{
    for (size_t i = 0; i < 3; ++i)
    {
        for (size_t j = 0; j < 3; ++j)
        {
            matrix[4 * i + j] = transformation.rotation[3 * i + j];
        }
        matrix[4 * i + 3] = transformation.offset[i];
    }
    matrix[12] = 0.0;
    matrix[13] = 0.0;
    matrix[14] = 0.0;
    matrix[15] = 1.0;
}

/* The values that are looked at at a time. */
#define BLOCK 256

x3pio_status x3pio_center(x3pio_transformation *transformation,
                          const x3pio_const_buffers *global, size_t count)
{
    if (transformation == NULL || global == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    const x3pio_const_channel *const channels[4] = {&global->x, &global->y,
                                                    &global->z, &global->valid};
    const size_t shape[3] = {count, 1, 1};
    x3pio_span span[4];
    bool bound[4];
    for (size_t k = 0; k < 4; ++k)
    {
        const x3pio_const_channel *c = channels[k];
        bound[k] = c->data != NULL;
        const bool type_ok =
            k < 3 ? c->type == X3PIO_FLOAT || c->type == X3PIO_DOUBLE
                  : c->type == X3PIO_UINT8;
        if (bound[k]
            && (!type_ok || c->stride[1] != 0 || c->stride[2] != 0
                || (count != 0
                    && !x3pio_span_init(&span[k], c->data, c->type, c->stride,
                                        shape, false))))
        {
            return X3PIO_ERR_ARGUMENT;
        }
    }
    if (!bound[0] && !bound[1] && !bound[2])
    {
        return X3PIO_ERR_ARGUMENT;
    }
    double lowest[3] = {INFINITY, INFINITY, INFINITY};
    double highest[3] = {-INFINITY, -INFINITY, -INFINITY};
    double block[4][BLOCK];
    for (size_t at = 0; at < count; at += BLOCK)
    {
        const size_t n = count - at < BLOCK ? count - at : BLOCK;
        for (size_t k = 0; k < 4; ++k)
        {
            if (bound[k])
            {
                x3pio_span_load(&span[k], at, 0, 0, block[k], n);
            }
        }
        for (size_t i = 0; i < n; ++i)
        {
            bool measured = !bound[3] || block[3][i] != 0.0;
            for (size_t k = 0; k < 3; ++k)
            {
                measured = measured && (!bound[k] || isfinite(block[k][i]));
            }
            for (size_t k = 0; measured && k < 3; ++k)
            {
                if (bound[k])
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
        if (bound[k] && lowest[k] <= highest[k])
        {
            /* Not the mean of the two, whose sum may overflow. */
            transformation->offset[k] = 0.5 * lowest[k] + 0.5 * highest[k];
        }
    }
    return X3PIO_OK;
}
