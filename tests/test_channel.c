/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* The buffers of the program: types, strides, rounding and range. */

#include "channel.h"
#include "check.h"

#include <stdint.h>

static const ptrdiff_t PACKED[3] = {0, 0, 0};

static x3pio_span span_of(void *data, x3pio_type type,
                          const ptrdiff_t stride[3], const size_t shape[3])
{
    x3pio_span span;
    CHECK(x3pio_span_init(&span, data, type, stride, shape, true));
    return span;
}

/* Every type stores and loads its numbers, rounded to the nearest. */
static void test_types(void)
{
    const size_t shape[3] = {3, 1, 1};
    const double values[3] = {1.4, 2.5, 3.0};
    double back[3];
    static const x3pio_type types[5] = {X3PIO_INT16, X3PIO_INT32, X3PIO_FLOAT,
                                        X3PIO_DOUBLE, X3PIO_UINT8};
    for (size_t t = 0; t < 5; ++t)
    {
        double room[3];
        const x3pio_span span = span_of(room, types[t], PACKED, shape);
        CHECK_OK(x3pio_span_store(&span, 0, 0, 0, values, 3));
        x3pio_span_load(&span, 0, 0, 0, back, 3);
        const bool whole = types[t] != X3PIO_FLOAT && types[t] != X3PIO_DOUBLE;
        CHECK(equals(back[2], 3.0));
        CHECK_NEAR(back[0], whole ? 1.0 : (double)(float)1.4, 1e-7);
        CHECK(equals(back[1], 2.5) || (whole && fabs(back[1] - 2.5) <= 0.5));
    }
}

static x3pio_status store_one(x3pio_type type, double value)
{
    double room = 0;
    const size_t shape[3] = {1, 1, 1};
    const x3pio_span span = span_of(&room, type, PACKED, shape);
    return x3pio_span_store(&span, 0, 0, 0, &value, 1);
}

static void test_range(void)
{
    CHECK_OK(store_one(X3PIO_INT16, 32767.0));
    CHECK_OK(store_one(X3PIO_INT16, -32768.0));
    CHECK_STATUS(X3PIO_ERR_RANGE, store_one(X3PIO_INT16, 32768.0));
    /* Integers have no NaN: the validity marks such a point. */
    CHECK_OK(store_one(X3PIO_INT16, (double)NAN));
    CHECK_OK(store_one(X3PIO_INT32, 2147483647.0));
    CHECK_STATUS(X3PIO_ERR_RANGE, store_one(X3PIO_INT32, 2147483648.0));
    CHECK_OK(store_one(X3PIO_UINT8, 255.0));
    CHECK_STATUS(X3PIO_ERR_RANGE, store_one(X3PIO_UINT8, -1.0));
    CHECK_OK(store_one(X3PIO_FLOAT, (double)NAN));
    CHECK_STATUS(X3PIO_ERR_RANGE, store_one(X3PIO_FLOAT, 1e300));
    CHECK_OK(store_one(X3PIO_DOUBLE, 1e300));
}

/* Strides along u, v and w, also negative ones. */
static void test_strides(void)
{
    const size_t shape[3] = {3, 2, 2};
    int32_t data[12];
    const x3pio_span packed = span_of(data, X3PIO_INT32, PACKED, shape);
    for (size_t k = 0; k < 2; ++k)
    {
        for (size_t j = 0; j < 2; ++j)
        {
            const double row[3] = {(double)(100 * k + 10 * j),
                                   (double)(100 * k + 10 * j + 1),
                                   (double)(100 * k + 10 * j + 2)};
            CHECK_OK(x3pio_span_store(&packed, 0, j, k, row, 3));
        }
    }
    CHECK(data[0] == 0 && data[3] == 10 && data[6] == 100 && data[11] == 112);

    /* An image whose first row is at the bottom. */
    const ptrdiff_t up[3] = {0, -3 * (ptrdiff_t)sizeof(int32_t), 0};
    int32_t image[6] = {0};
    const size_t flat[3] = {3, 2, 1};
    const x3pio_span bottom = span_of(image + 3, X3PIO_INT32, up, flat);
    const double first[3] = {1, 2, 3};
    const double second[3] = {4, 5, 6};
    CHECK_OK(x3pio_span_store(&bottom, 0, 0, 0, first, 3));
    CHECK_OK(x3pio_span_store(&bottom, 0, 1, 0, second, 3));
    CHECK(image[0] == 4 && image[3] == 1 && image[5] == 3);

    /* Columns first: a stride along u that steps over a column. */
    const ptrdiff_t columns[3] = {2 * (ptrdiff_t)sizeof(int32_t),
                                  (ptrdiff_t)sizeof(int32_t), 0};
    const x3pio_span turned = span_of(image, X3PIO_INT32, columns, flat);
    CHECK_OK(x3pio_span_store(&turned, 0, 0, 0, first, 3));
    CHECK_OK(x3pio_span_store(&turned, 0, 1, 0, second, 3));
    CHECK(image[0] == 1 && image[1] == 4 && image[2] == 2 && image[5] == 6);
}

/* Numbers that would lie on top of each other are refused for writing, and
 * allowed for reading. */
static void test_overlap(void)
{
    const size_t shape[3] = {3, 2, 1};
    double data[8] = {0};
    x3pio_span span;
    const ptrdiff_t short_rows[3] = {sizeof(double), 2 * sizeof(double), 0};
    CHECK(!x3pio_span_init(&span, data, X3PIO_DOUBLE, short_rows, shape, true));
    CHECK(x3pio_span_init(&span, data, X3PIO_DOUBLE, short_rows, shape, false));
    const ptrdiff_t half[3] = {sizeof(float), 0, 0};
    CHECK(!x3pio_span_init(&span, data, X3PIO_DOUBLE, half, shape, true));
    const ptrdiff_t huge[3] = {0, PTRDIFF_MAX, 0};
    CHECK(!x3pio_span_init(&span, data, X3PIO_DOUBLE, huge, shape, false));
    CHECK(!x3pio_span_init(&span, NULL, X3PIO_DOUBLE, PACKED, shape, false));
    CHECK(!x3pio_span_init(&span, data, (x3pio_type)9, PACKED, shape, false));
}

int main(void)
{
    test_types();
    test_range();
    test_strides();
    test_overlap();
    return finish_tests();
}
