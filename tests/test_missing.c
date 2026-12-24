/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* Points that were not measured: NaN for floats, the mask of bits for integers,
 * and integer data that never becomes a float. */

#include "helpers.h"

#include <stdint.h>

#define COLUMNS 6
#define ROWS 4
#define COUNT (COLUMNS * ROWS)

static bool is_hole(size_t i)
{
    return i == 3 || i == 4 || i == 13 || i == 23;
}

static x3pio_info grid(x3pio_type type, double increment)
{
    x3pio_info info = x3pio_surface(COLUMNS, ROWS, 1e-6, 1e-6, type);
    info.axes[2].increment = increment;
    return info;
}

static void write_file(const x3pio_info *info, bool text, x3pio_values values,
                       const x3pio_const_buffers *from, x3pio_buffer *out)
{
    const x3pio_write_options options = {text, 0};
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory_into(info, &options, out, &writer));
    CHECK_OK(x3pio_write(writer, values, from, points_of(info)));
    CHECK_OK(x3pio_finish(writer));
    x3pio_writer_close(writer);
}

static bool has_member(const x3pio_buffer *bytes, const char *name)
{
    archive a = {0};
    CHECK(archive_unzip(&a, bytes->data, bytes->size));
    const bool has = archive_find(&a, name) != NULL;
    archive_free(&a);
    return has;
}

/* A file of floats marks a point by NaN; the mask of the program marks the
 * same points, and the file is the same. */
static void test_floats(void)
{
    for (int text = 0; text < 2; ++text)
    {
        x3pio_info info = grid(X3PIO_FLOAT, 1.0);
        float z[COUNT];
        float with_nan[COUNT];
        unsigned char mask[COUNT];
        for (size_t i = 0; i < COUNT; ++i)
        {
            z[i] = 0.001F * (float)(i + 1);
            with_nan[i] = is_hole(i) ? NAN : z[i];
            mask[i] = is_hole(i) ? 0 : 1;
        }
        x3pio_buffer by_mask;
        x3pio_buffer by_nan;
        x3pio_buffer_init(&by_mask);
        x3pio_buffer_init(&by_nan);
        const x3pio_const_buffers masked = {
            .z = CHANNEL(z, X3PIO_FLOAT), .valid = CHANNEL(mask, X3PIO_UINT8)};
        const x3pio_const_buffers marked = {.z =
                                                CHANNEL(with_nan, X3PIO_FLOAT)};
        write_file(&info, text != 0, X3PIO_STORED, &masked, &by_mask);
        write_file(&info, text != 0, X3PIO_STORED, &marked, &by_nan);
        CHECK(by_mask.size == by_nan.size
              && memcmp(by_mask.data, by_nan.data, by_mask.size) == 0);
        CHECK(!has_member(&by_mask, "bindata/valid.bin"));

        x3pio_reader *reader = open_bytes(&by_mask);
        float back[COUNT];
        unsigned char valid[COUNT];
        const x3pio_buffers into = {.z = CHANNEL(back, X3PIO_FLOAT),
                                    .valid = CHANNEL(valid, X3PIO_UINT8)};
        CHECK_OK(x3pio_read(reader, X3PIO_STORED, NULL, &into));
        for (size_t i = 0; i < COUNT; ++i)
        {
            CHECK(valid[i] == mask[i]);
            CHECK(isnan(back[i]) == is_hole(i));
        }
        x3pio_reader_close(reader);
        x3pio_buffer_free(&by_mask);
        x3pio_buffer_free(&by_nan);
    }
}

/* Integers keep their numbers; the mask of bits says which count. In metres the
 * points that were not measured are NaN. */
static void test_integers(void)
{
    for (int text = 0; text < 2; ++text)
    {
        for (int wide = 0; wide < 2; ++wide)
        {
            const x3pio_type type = wide != 0 ? X3PIO_INT32 : X3PIO_INT16;
            x3pio_info info = grid(type, 1e-9);
            int32_t stored32[COUNT];
            int16_t stored16[COUNT];
            unsigned char mask[COUNT];
            for (size_t i = 0; i < COUNT; ++i)
            {
                stored32[i] = (int32_t)(1000 + i);
                stored16[i] = (int16_t)(1000 + i);
                mask[i] = is_hole(i) ? 0 : 1;
            }
            const void *numbers =
                wide != 0 ? (const void *)stored32 : (const void *)stored16;
            const x3pio_const_buffers from = {.z = CHANNEL(numbers, type),
                                              .valid =
                                                  CHANNEL(mask, X3PIO_UINT8)};
            x3pio_buffer bytes;
            x3pio_buffer_init(&bytes);
            write_file(&info, text != 0, X3PIO_STORED, &from, &bytes);
            CHECK(has_member(&bytes, "bindata/valid.bin") == (text == 0));

            x3pio_reader *reader = open_bytes(&bytes);
            CHECK(x3pio_reader_info(reader)->axes[2].type == type);
            int32_t back32[COUNT];
            int16_t back16[COUNT];
            unsigned char valid[COUNT];
            void *target = wide != 0 ? (void *)back32 : (void *)back16;
            const x3pio_buffers into = {.z = CHANNEL(target, type),
                                        .valid = CHANNEL(valid, X3PIO_UINT8)};
            CHECK_OK(x3pio_read(reader, X3PIO_STORED, NULL, &into));
            for (size_t i = 0; i < COUNT; ++i)
            {
                const int32_t got = wide != 0 ? back32[i] : back16[i];
                CHECK(valid[i] == mask[i]);
                /* Text holds nothing for a point that was not measured. */
                CHECK(got == (is_hole(i) && text != 0 ? 0 : stored32[i]));
            }
            double *z = read_heights_of(reader);
            for (size_t i = 0; i < COUNT; ++i)
            {
                CHECK(isnan(z[i]) == is_hole(i));
                CHECK(is_hole(i)
                      || fabs(z[i] - 1e-9 * (double)stored32[i]) < 1e-18);
            }
            free(z);
            x3pio_reader_close(reader);
            x3pio_buffer_free(&bytes);
        }
    }
}

/* Metres with NaN into integers: the mask of bits is made by the writer, and an
 * automatic increment leaves the holes out. */
static void test_metres_into_integers(void)
{
    x3pio_info info = grid(X3PIO_INT16, X3PIO_AUTO_INCREMENT);
    double z[COUNT];
    for (size_t i = 0; i < COUNT; ++i)
    {
        z[i] = is_hole(i) ? (double)NAN : 1e-6 * (double)i;
    }
    const x3pio_const_buffers from = {.z = CHANNEL(z, X3PIO_DOUBLE)};
    for (int text = 0; text < 2; ++text)
    {
        x3pio_buffer bytes;
        x3pio_buffer_init(&bytes);
        write_file(&info, text != 0, X3PIO_VIEW, &from, &bytes);
        x3pio_reader *reader = open_bytes(&bytes);
        const double step = x3pio_reader_info(reader)->axes[2].increment;
        CHECK_NEAR(step, 1e-6 * (COUNT - 2) / 32767.0, 1e-15);
        double *back = read_heights_of(reader);
        for (size_t i = 0; i < COUNT; ++i)
        {
            CHECK(isnan(back[i]) == is_hole(i));
            CHECK(is_hole(i) || fabs(back[i] - z[i]) <= step);
        }
        free(back);
        x3pio_reader_close(reader);
        x3pio_buffer_free(&bytes);
    }
}

/* All axes stored: a missing point keeps the x and y that are known. */
static void test_absolute_axes(void)
{
    x3pio_info info = grid(X3PIO_DOUBLE, 1.0);
    info.axes[0] = (x3pio_axis){false, X3PIO_DOUBLE, 1.0};
    info.axes[1] = (x3pio_axis){false, X3PIO_DOUBLE, 1.0};
    double x[COUNT];
    double y[COUNT];
    double z[COUNT];
    for (size_t i = 0; i < COUNT; ++i)
    {
        x[i] = (double)(i % COLUMNS);
        const size_t row = i / COLUMNS;
        y[i] = (double)row;
        z[i] = is_hole(i) ? (double)NAN : (double)i;
    }
    const x3pio_const_buffers from = {.x = CHANNEL(x, X3PIO_DOUBLE),
                                      .y = CHANNEL(y, X3PIO_DOUBLE),
                                      .z = CHANNEL(z, X3PIO_DOUBLE)};
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    write_file(&info, false, X3PIO_VIEW, &from, &bytes);
    x3pio_reader *reader = open_bytes(&bytes);
    double bx[COUNT];
    double bz[COUNT];
    const x3pio_buffers into = {.x = CHANNEL(bx, X3PIO_DOUBLE),
                                .z = CHANNEL(bz, X3PIO_DOUBLE)};
    CHECK_OK(x3pio_read(reader, X3PIO_VIEW, NULL, &into));
    for (size_t i = 0; i < COUNT; ++i)
    {
        CHECK_SAME(bx[i], x[i]);
        CHECK_SAME(bz[i], z[i]);
    }
    x3pio_reader_close(reader);
    x3pio_buffer_free(&bytes);

    /* A cloud has no missing points. */
    const x3pio_info cloud = x3pio_point_cloud(COUNT, X3PIO_DOUBLE);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory(&cloud, NULL, &writer, NULL));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_write(writer, X3PIO_VIEW, &from, COUNT));
    CHECK_STATUS(X3PIO_ERR_STATE, x3pio_finish(writer));
    x3pio_writer_close(writer);
}

int main(void)
{
    test_floats();
    test_integers();
    test_metres_into_integers();
    test_absolute_axes();
    return finish_tests();
}
