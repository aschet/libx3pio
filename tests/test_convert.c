/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* x3pio_convert() and x3pio_suggest_increment(), through the public headers. */

#include "helpers.h"

#include <stdint.h>

/* A surface of 3 x 2 points with integers for z. */
static x3pio_info surface(void)
{
    x3pio_info info = x3pio_surface(3, 2, 2e-6, 3e-6, X3PIO_INT16);
    info.axes[2].increment = 1e-9;
    return info;
}

static void test_to_view(void)
{
    const x3pio_info info = surface();
    const int16_t counts[6] = {1, 2, 3, 4, 5, 6};
    const unsigned char mask[6] = {1, 1, 0, 1, 1, 1};
    double x[6];
    double y[6];
    float z[6];
    unsigned char valid[6];
    const x3pio_const_buffers src = {.z = CHANNEL(counts, X3PIO_INT16),
                                     .valid = CHANNEL(mask, X3PIO_UINT8)};
    const x3pio_buffers dst = {.x = CHANNEL(x, X3PIO_DOUBLE),
                               .y = CHANNEL(y, X3PIO_DOUBLE),
                               .z = CHANNEL(z, X3PIO_FLOAT),
                               .valid = CHANNEL(valid, X3PIO_UINT8)};
    CHECK_OK(x3pio_convert(&info, NULL, X3PIO_STORED, &src, X3PIO_VIEW, &dst));
    CHECK(equals(x[2], 4e-6) && equals(x[3], 0.0));
    CHECK(equals(y[2], 0.0) && equals(y[3], 3e-6));
    CHECK_NEAR(z[0], 1e-9, 1e-15);
    CHECK(isnan(z[2]) && valid[2] == 0 && valid[3] == 1);

    /* And back: the point that was not measured is 0 in integers. */
    int16_t back[6];
    const float *const view = z;
    const x3pio_const_buffers metres = {.z = CHANNEL(view, X3PIO_FLOAT)};
    const x3pio_buffers stored = {.z = CHANNEL(back, X3PIO_INT16),
                                  .valid = CHANNEL(valid, X3PIO_UINT8)};
    CHECK_OK(
        x3pio_convert(&info, NULL, X3PIO_VIEW, &metres, X3PIO_STORED, &stored));
    CHECK(back[0] == 1 && back[2] == 0 && back[5] == 6 && valid[2] == 0);
}

static void test_region(void)
{
    const x3pio_info info = surface();
    const int16_t counts[2] = {7, 8};
    double x[2];
    double z[2];
    const x3pio_const_buffers src = {.z = CHANNEL(counts, X3PIO_INT16)};
    const x3pio_buffers dst = {.x = CHANNEL(x, X3PIO_DOUBLE),
                               .z = CHANNEL(z, X3PIO_DOUBLE)};
    const x3pio_region region = {{1, 1, 0}, {2, 1, 1}};
    CHECK_OK(
        x3pio_convert(&info, &region, X3PIO_STORED, &src, X3PIO_VIEW, &dst));
    CHECK(equals(x[0], 2e-6) && equals(x[1], 4e-6));
    CHECK_NEAR(z[1], 8e-9, 1e-18);
}

static void test_global(void)
{
    /* A quarter turn about z and a shift. */
    x3pio_info info = surface();
    const double axis[3] = {0, 0, 1};
    CHECK_OK(x3pio_from_axis_angle(axis, acos(-1.0) / 2, &info.transformation));
    info.transformation.offset[0] = 1.0;
    const int16_t counts[6] = {1, 2, 3, 4, 5, 6};
    double g[3][6];
    const x3pio_const_buffers src = {.z = CHANNEL(counts, X3PIO_INT16)};
    const x3pio_buffers dst = {.x = CHANNEL(g[0], X3PIO_DOUBLE),
                               .y = CHANNEL(g[1], X3PIO_DOUBLE),
                               .z = CHANNEL(g[2], X3PIO_DOUBLE)};
    CHECK_OK(
        x3pio_convert(&info, NULL, X3PIO_STORED, &src, X3PIO_GLOBAL, &dst));
    CHECK_NEAR(g[0][4], 1.0 - 3e-6, 1e-15);
    CHECK_NEAR(g[1][4], 2e-6, 1e-18);
    CHECK_NEAR(g[2][4], 5e-9, 1e-18);

    /* The way back needs all the coordinates that the rotation mixes. */
    double z[6];
    const x3pio_buffers view = {.z = CHANNEL(z, X3PIO_DOUBLE)};
    const double *const gz = g[2];
    const x3pio_const_buffers only_z = {.z = CHANNEL(gz, X3PIO_DOUBLE)};
    CHECK_OK(
        x3pio_convert(&info, NULL, X3PIO_GLOBAL, &only_z, X3PIO_VIEW, &view));
    CHECK_NEAR(z[4], 5e-9, 1e-18);
    const double about_x[3] = {1, 0, 0};
    CHECK_OK(x3pio_from_axis_angle(about_x, 0.1, &info.transformation));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_convert(&info, NULL, X3PIO_GLOBAL,
                                                   &only_z, X3PIO_VIEW, &view));
}

static void test_arguments(void)
{
    x3pio_info info = surface();
    const int16_t counts[6] = {0};
    double z[6];
    int16_t narrow[6];
    const x3pio_const_buffers src = {.z = CHANNEL(counts, X3PIO_INT16)};
    const x3pio_buffers dst = {.z = CHANNEL(z, X3PIO_DOUBLE)};
    const x3pio_buffers none = {0};
    const x3pio_buffers x_stored = {.x = CHANNEL(narrow, X3PIO_INT16)};
    const x3pio_buffers wrong_type = {.z = CHANNEL(narrow, X3PIO_INT16)};
    const x3pio_const_buffers empty = {0};
    const x3pio_region outside = {{2, 0, 0}, {2, 1, 1}};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_convert(NULL, NULL, X3PIO_STORED,
                                                   &src, X3PIO_VIEW, &dst));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_convert(&info, NULL, (x3pio_values)7,
                                                   &src, X3PIO_VIEW, &dst));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_convert(&info, NULL, X3PIO_STORED,
                                                   &src, X3PIO_VIEW, &none));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_convert(&info, NULL, X3PIO_STORED, &src, X3PIO_STORED,
                               &x_stored));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_convert(&info, NULL, X3PIO_STORED, &src, X3PIO_VIEW,
                               &wrong_type));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_convert(&info, NULL, X3PIO_STORED,
                                                   &empty, X3PIO_VIEW, &dst));
    CHECK_STATUS(
        X3PIO_ERR_ARGUMENT,
        x3pio_convert(&info, &outside, X3PIO_STORED, &src, X3PIO_VIEW, &dst));
    info.size[0] = 0;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_convert(&info, NULL, X3PIO_STORED,
                                                   &src, X3PIO_VIEW, &dst));
}

static void test_increment(void)
{
    CHECK_NEAR(x3pio_suggest_increment(X3PIO_INT16, -1e-3, 2e-3),
               2e-3 / 32767.0, 1e-20);
    CHECK_NEAR(x3pio_suggest_increment(X3PIO_INT32, -3e-3, 2e-3),
               3e-3 / 2147483647.0, 1e-24);
    CHECK(equals(x3pio_suggest_increment(X3PIO_DOUBLE, -1, 1), 1.0));
    CHECK(equals(x3pio_suggest_increment(X3PIO_INT16, 0, 0), 1.0));
    CHECK(
        equals(x3pio_suggest_increment(X3PIO_INT16, 0, (double)INFINITY), 1.0));
}

int main(void)
{
    test_to_view();
    test_region();
    test_global();
    test_arguments();
    test_increment();
    return finish_tests();
}
