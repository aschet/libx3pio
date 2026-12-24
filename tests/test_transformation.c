/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* The place of the view in the global system: the functions that make and use
 * it, and points written and read in global coordinates. */

#include "helpers.h"

#include <stdint.h>

static const double PI = 3.14159265358979323846;

static void apply(const x3pio_transformation *t, const double view[3],
                  double global[3])
{
    for (size_t i = 0; i < 3; ++i)
    {
        global[i] = t->offset[i];
        for (size_t j = 0; j < 3; ++j)
        {
            global[i] += t->rotation[3 * i + j] * view[j];
        }
    }
}

static bool same_transformation(const x3pio_transformation *a,
                                const x3pio_transformation *b, double tolerance)
{
    bool same = true;
    for (size_t i = 0; i < 9; ++i)
    {
        same = same && fabs(a->rotation[i] - b->rotation[i]) <= tolerance;
    }
    for (size_t i = 0; i < 3; ++i)
    {
        same = same && fabs(a->offset[i] - b->offset[i]) <= tolerance;
    }
    return same;
}

static void test_axis_angle_and_quaternion(void)
{
    const double z[3] = {0, 0, 2};
    x3pio_transformation t;
    CHECK_OK(x3pio_from_axis_angle(z, PI / 2, &t));
    const double view[3] = {1, 0, 0};
    double g[3];
    apply(&t, view, g);
    CHECK_NEAR(g[0], 0, 1e-15);
    CHECK_NEAR(g[1], 1, 1e-15);
    const double none[3] = {0, 0, 0};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_from_axis_angle(none, 1, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_from_axis_angle(NULL, 1, &t));

    const double axes[5][3] = {
        {1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 2, 3}, {-1, 1, 0}};
    const double angles[4] = {0.1, 2.0, PI, -2.5};
    for (size_t a = 0; a < 5; ++a)
    {
        for (size_t b = 0; b < 4; ++b)
        {
            x3pio_transformation from;
            x3pio_transformation again;
            CHECK_OK(x3pio_from_axis_angle(axes[a], angles[b], &from));
            double q[4];
            x3pio_to_quaternion(from, q);
            CHECK(q[0] >= 0);
            CHECK_OK(x3pio_from_quaternion(q, &again));
            CHECK(same_transformation(&from, &again, 1e-12));
        }
    }
    const double zero[4] = {0, 0, 0, 0};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_from_quaternion(zero, &t));
}

static void test_compose_and_invert(void)
{
    const double axis[3] = {1, 1, 0};
    x3pio_transformation a;
    CHECK_OK(x3pio_from_axis_angle(axis, 0.7, &a));
    a.offset[0] = 1;
    a.offset[2] = -3;
    x3pio_transformation b = x3pio_identity();
    b.offset[1] = 5;
    const double view[3] = {0.5, -1, 2};
    double step[3];
    double twice[3];
    double once[3];
    apply(&b, view, step);
    apply(&a, step, twice);
    const x3pio_transformation ab = x3pio_compose(a, b);
    apply(&ab, view, once);
    for (size_t i = 0; i < 3; ++i)
    {
        CHECK_NEAR(once[i], twice[i], 1e-14);
    }
    const x3pio_transformation identity = x3pio_identity();
    const x3pio_transformation back = x3pio_compose(x3pio_invert(a), a);
    CHECK(same_transformation(&back, &identity, 1e-14));

    double m[16];
    x3pio_to_matrix4(a, m);
    CHECK(equals(m[3], 1) && equals(m[11], -3) && equals(m[15], 1));
    CHECK(equals(m[1], a.rotation[1]) && equals(m[4], a.rotation[3]));
}

static void test_frame(void)
{
    const double origin[3] = {1, 2, 3};
    const double x_axis[3] = {0, 2, 0};
    const double in_xy[3] = {-1, 1, 0};
    x3pio_transformation t;
    CHECK_OK(x3pio_from_frame(origin, x_axis, in_xy, &t));
    const double view[3] = {1, 1, 1};
    double g[3];
    apply(&t, view, g);
    CHECK_NEAR(g[0], 0, 1e-15);
    CHECK_NEAR(g[1], 3, 1e-15);
    CHECK_NEAR(g[2], 4, 1e-15);
    const double parallel[3] = {0, -1, 0};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_from_frame(origin, x_axis, parallel, &t));
}

static void test_center(void)
{
    const double x[4] = {1, 3, 100, 2};
    const double y[4] = {-4, 0, 100, -1};
    const unsigned char valid[4] = {1, 1, 0, 1};
    const x3pio_const_buffers global = {.x = CHANNEL(x, X3PIO_DOUBLE),
                                        .y = CHANNEL(y, X3PIO_DOUBLE),
                                        .valid = CHANNEL(valid, X3PIO_UINT8)};
    x3pio_transformation t = x3pio_identity();
    t.offset[2] = 7;
    CHECK_OK(x3pio_center(&t, &global, 4));
    CHECK(equals(t.offset[0], 2) && equals(t.offset[1], -2));
    CHECK(equals(t.offset[2], 7));
    const x3pio_const_buffers nothing = {0};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_center(&t, &nothing, 4));
}

#define COLUMNS 5
#define ROWS 4
#define COUNT (COLUMNS * ROWS)

typedef struct grid_points
{
    double view[3][COUNT];
    double global[3][COUNT];
} grid_points;

static void make_points(const x3pio_info *info, grid_points *p)
{
    for (size_t i = 0; i < COUNT; ++i)
    {
        const size_t row = i / COLUMNS;
        const double view[3] = {(double)(i % COLUMNS) * info->axes[0].increment,
                                (double)row * info->axes[1].increment,
                                1e-6 * (double)(i * i % 7)};
        double g[3];
        apply(&info->transformation, view, g);
        for (size_t k = 0; k < 3; ++k)
        {
            p->view[k][i] = view[k];
            p->global[k][i] = g[k];
        }
    }
}

static void check_read(x3pio_reader *reader, x3pio_values values,
                       double expected[3][COUNT])
{
    double got[3][COUNT];
    const x3pio_buffers into = {.x = CHANNEL(got[0], X3PIO_DOUBLE),
                                .y = CHANNEL(got[1], X3PIO_DOUBLE),
                                .z = CHANNEL(got[2], X3PIO_DOUBLE)};
    CHECK_OK(x3pio_read(reader, values, NULL, &into));
    for (size_t k = 0; k < 3; ++k)
    {
        for (size_t i = 0; i < COUNT; ++i)
        {
            CHECK_NEAR(got[k][i], expected[k][i], 1e-14);
        }
    }
}

/* Global points of a turned grid are written back to the grid they lie on, and
 * read in both systems. */
static void test_global_grid(void)
{
    x3pio_info info = x3pio_surface(COLUMNS, ROWS, 1e-4, 2e-4, X3PIO_DOUBLE);
    const double axis[3] = {1, 2, 3};
    CHECK_OK(x3pio_from_axis_angle(axis, 1.2, &info.transformation));
    info.transformation.offset[0] = 0.1;
    info.transformation.offset[1] = -0.2;
    info.transformation.offset[2] = 0.3;
    static grid_points p;
    make_points(&info, &p);
    for (int text = 0; text < 2; ++text)
    {
        const x3pio_write_options options = {text != 0, 0};
        x3pio_buffer bytes;
        x3pio_buffer_init(&bytes);
        x3pio_writer *writer = NULL;
        CHECK_OK(x3pio_create_memory_into(&info, &options, &bytes, &writer));
        const x3pio_const_buffers from = {
            .x = CHANNEL(p.global[0], X3PIO_DOUBLE),
            .y = CHANNEL(p.global[1], X3PIO_DOUBLE),
            .z = CHANNEL(p.global[2], X3PIO_DOUBLE)};
        /* A rotation that mixes all axes needs all of them. */
        const x3pio_const_buffers only_z = {.z = from.z};
        CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                     x3pio_write(writer, X3PIO_GLOBAL, &only_z, COUNT));
        CHECK_OK(x3pio_write(writer, X3PIO_GLOBAL, &from, COUNT));
        CHECK_OK(x3pio_finish(writer));
        x3pio_writer_close(writer);
        x3pio_reader *reader = open_bytes(&bytes);
        check_read(reader, X3PIO_GLOBAL, p.global);
        check_read(reader, X3PIO_VIEW, p.view);
        x3pio_reader_close(reader);
        x3pio_buffer_free(&bytes);
    }

    /* Points that are off the grid are refused. */
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory(&info, NULL, &writer, NULL));
    static double moved[COUNT];
    for (size_t i = 0; i < COUNT; ++i)
    {
        moved[i] = p.global[0][i] + 1e-5;
    }
    const x3pio_const_buffers off = {.x = CHANNEL(moved, X3PIO_DOUBLE),
                                     .y = CHANNEL(p.global[1], X3PIO_DOUBLE),
                                     .z = CHANNEL(p.global[2], X3PIO_DOUBLE)};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_write(writer, X3PIO_GLOBAL, &off, COUNT));
    CHECK(strstr(x3pio_writer_message(writer), "grid") != NULL);
    x3pio_writer_close(writer);
}

/* With a shift only, the global z of a surface gives its stored z alone. A full
 * turn is no rotation. */
static void test_shift_only(void)
{
    x3pio_info info = x3pio_surface(COLUMNS, ROWS, 1e-4, 1e-4, X3PIO_DOUBLE);
    const double axis[3] = {1, 0, 0};
    CHECK_OK(x3pio_from_axis_angle(axis, 2 * PI, &info.transformation));
    info.transformation.offset[2] = 0.5;
    double z[COUNT];
    for (size_t i = 0; i < COUNT; ++i)
    {
        z[i] = 0.5 + 1e-6 * (double)i;
    }
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory_into(&info, NULL, &bytes, &writer));
    const x3pio_const_buffers from = {.z = CHANNEL(z, X3PIO_DOUBLE)};
    CHECK_OK(x3pio_write(writer, X3PIO_GLOBAL, &from, COUNT));
    CHECK_OK(x3pio_finish(writer));
    x3pio_writer_close(writer);
    x3pio_reader *reader = open_bytes(&bytes);
    double *view = read_heights_of(reader);
    CHECK_NEAR(view[7], 7e-6, 1e-15);
    free(view);
    x3pio_reader_close(reader);
    x3pio_buffer_free(&bytes);
}

int main(void)
{
    test_axis_angle_and_quaternion();
    test_compose_and_invert();
    test_frame();
    test_center();
    test_global_grid();
    test_shift_only();
    return finish_tests();
}
