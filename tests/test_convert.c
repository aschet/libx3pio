/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* The conversion between the stored values of the program and metres: the
 * mask, the types of an axis, the layout of the output, the arguments, and
 * more values than a block. */

#include "check.h"

#include <x3pio/convert.h>

#include <math.h>
#include <stdint.h>

static x3pio_axis absolute_axis(x3pio_type storage, double increment)
{
    return (x3pio_axis){X3PIO_AXIS_ABSOLUTE, storage, increment};
}

static void test_decode(void)
{
    /* A quarter is exact in a double, so the results are compared exactly. */
    const x3pio_axis axis = absolute_axis(X3PIO_TYPE_INT16, 0.25);
    const int16_t counts[5] = {4, -8, 100, 7, 0};
    const unsigned char valid[5] = {1, 1, 0, 2, 0};
    double metres[5];
    const x3pio_layout *packed = x3pio_layout_packed(X3PIO_TYPE_DOUBLE);

    CHECK_OK(x3pio_decode_values(&axis, counts, NULL, 5, packed, metres));
    CHECK(equals(metres[0], 1.0) && equals(metres[1], -2.0)
          && equals(metres[2], 25.0) && equals(metres[3], 1.75)
          && equals(metres[4], 0.0));

    /* A point that was not measured is NaN, whatever the file stored. */
    CHECK_OK(x3pio_decode_values(&axis, counts, valid, 5, packed, metres));
    CHECK(equals(metres[0], 1.0) && equals(metres[1], -2.0) && isnan(metres[2])
          && equals(metres[3], 1.75) && isnan(metres[4]));

    /* No points is nothing to do. */
    CHECK_OK(x3pio_decode_values(&axis, counts, valid, 0, packed, metres));

    /* The other stored types. */
    const int32_t wide[2] = {-3, 1000000};
    const x3pio_axis axis32 = absolute_axis(X3PIO_TYPE_INT32, 0.5);
    CHECK_OK(x3pio_decode_values(&axis32, wide, NULL, 2, packed, metres));
    CHECK(equals(metres[0], -1.5) && equals(metres[1], 500000.0));

    const float floats[3] = {1.5F, NAN, -2.0F};
    const x3pio_axis axisf = absolute_axis(X3PIO_TYPE_FLOAT, 2.0);
    CHECK_OK(x3pio_decode_values(&axisf, floats, NULL, 3, packed, metres));
    CHECK(equals(metres[0], 3.0) && isnan(metres[1])
          && equals(metres[2], -4.0));

    const double doubles[2] = {0.125, -8.0};
    const x3pio_axis axisd = absolute_axis(X3PIO_TYPE_DOUBLE, 1.0);
    CHECK_OK(x3pio_decode_values(&axisd, doubles, NULL, 2, packed, metres));
    CHECK(equals(metres[0], 0.125) && equals(metres[1], -8.0));
}

static void test_output_layout(void)
{
    /* The metres go into a member of an array of structures. */
    typedef struct record
    {
        float metres;
        int tag;
    } record;
    record records[3] = {{0.0F, 7}, {0.0F, 8}, {0.0F, 9}};
    const x3pio_axis axis = absolute_axis(X3PIO_TYPE_INT16, 0.5);
    const int16_t counts[3] = {2, 4, 6};
    const x3pio_layout layout =
        x3pio_layout_strided(X3PIO_TYPE_FLOAT, (ptrdiff_t)sizeof(record));
    CHECK(layout.type == X3PIO_TYPE_FLOAT);
    CHECK(layout.element_stride == (ptrdiff_t)sizeof(record));
    CHECK(layout.row_stride == 0);
    CHECK_OK(x3pio_decode_values(&axis, counts, NULL, 3, &layout,
                                 &records[0].metres));
    CHECK(equals(records[0].metres, 1.0) && equals(records[1].metres, 2.0)
          && equals(records[2].metres, 3.0));
    CHECK(records[0].tag == 7 && records[1].tag == 8 && records[2].tag == 9);
}

static void test_encode(void)
{
    const x3pio_axis axis = absolute_axis(X3PIO_TYPE_INT16, 0.25);
    const double metres[4] = {1.0, NAN, -2.0, 0.26};
    int16_t counts[4] = {99, 99, 99, 99};
    unsigned char valid[4] = {9, 9, 9, 9};
    const x3pio_layout *packed = x3pio_layout_packed(X3PIO_TYPE_DOUBLE);

    CHECK_OK(x3pio_encode_values(&axis, metres, 4, packed, counts, valid));
    /* A NaN has no value in a file of integers: it is 0 there, and the mask
     * keeps it. 0.26 is rounded to the nearest count. */
    CHECK(counts[0] == 4 && counts[1] == 0 && counts[2] == -8
          && counts[3] == 1);
    CHECK(valid[0] == 1 && valid[1] == 0 && valid[2] == 1 && valid[3] == 1);

    /* Back to metres with the mask, the NaN is back. */
    double back[4];
    CHECK_OK(x3pio_decode_values(&axis, counts, valid, 4, packed, back));
    CHECK(equals(back[0], 1.0) && isnan(back[1]) && equals(back[2], -2.0)
          && equals(back[3], 0.25));

    /* The mask is optional. */
    counts[1] = 99;
    CHECK_OK(x3pio_encode_values(&axis, metres, 4, packed, counts, NULL));
    CHECK(counts[1] == 0);

    /* A file of floats keeps the NaN itself. */
    const x3pio_axis axisf = absolute_axis(X3PIO_TYPE_FLOAT, 0.5);
    float floats[4] = {0};
    CHECK_OK(x3pio_encode_values(&axisf, metres, 4, packed, floats, valid));
    CHECK(equals(floats[0], 2.0) && isnan(floats[1]) && equals(floats[2], -4.0)
          && valid[1] == 0 && valid[0] == 1);

    /* Metres of floats. */
    const float single[2] = {1.0F, 2.0F};
    int16_t two[2];
    CHECK_OK(x3pio_encode_values(
        &axis, single, 2, x3pio_layout_packed(X3PIO_TYPE_FLOAT), two, NULL));
    CHECK(two[0] == 4 && two[1] == 8);
}

static void test_many_values(void)
{
    /* More values than a block, with a mask that changes. */
    enum
    {
        COUNT = 1000
    };
    static int16_t counts[COUNT];
    static unsigned char valid[COUNT];
    static double metres[COUNT];
    const x3pio_axis axis = absolute_axis(X3PIO_TYPE_INT16, 0.5);
    for (int i = 0; i < COUNT; ++i)
    {
        counts[i] = (int16_t)(i - 500);
        valid[i] = (unsigned char)(i % 3 != 0);
    }
    CHECK_OK(x3pio_decode_values(&axis, counts, valid, COUNT,
                                 x3pio_layout_packed(X3PIO_TYPE_DOUBLE),
                                 metres));
    bool all = true;
    for (int i = 0; i < COUNT; ++i)
    {
        all = all
              && (valid[i] != 0 ? equals(metres[i], 0.5 * (double)(i - 500))
                                : isnan(metres[i]));
    }
    CHECK(all);

    static int16_t again[COUNT];
    static unsigned char mask[COUNT];
    CHECK_OK(x3pio_encode_values(&axis, metres, COUNT,
                                 x3pio_layout_packed(X3PIO_TYPE_DOUBLE), again,
                                 mask));
    all = true;
    for (int i = 0; i < COUNT; ++i)
    {
        all = all && mask[i] == valid[i]
              && (valid[i] != 0 ? again[i] == counts[i] : again[i] == 0);
    }
    CHECK(all);
}

static void test_arguments(void)
{
    const x3pio_axis axis = absolute_axis(X3PIO_TYPE_INT16, 0.25);
    const int16_t counts[2] = {1, 2};
    double metres[2];
    int16_t stored[2];
    const x3pio_layout *packed = x3pio_layout_packed(X3PIO_TYPE_DOUBLE);

    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_decode_values(NULL, counts, NULL, 2, packed, metres));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_decode_values(&axis, NULL, NULL, 2, packed, metres));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_decode_values(&axis, counts, NULL, 2, NULL, metres));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_decode_values(&axis, counts, NULL, 2, packed, NULL));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_encode_values(NULL, metres, 2, packed, stored, NULL));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_encode_values(&axis, NULL, 2, packed, stored, NULL));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_encode_values(&axis, metres, 2, NULL, stored, NULL));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_encode_values(&axis, metres, 2, packed, NULL, NULL));

    /* The metres are floats or doubles. */
    const x3pio_layout *integers = x3pio_layout_packed(X3PIO_TYPE_INT16);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_decode_values(&axis, counts, NULL, 2, integers, metres));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_encode_values(&axis, metres, 2, integers, stored, NULL));

    /* The axis is an absolute one that has an increment and a stored type. */
    const x3pio_axis incremental = {X3PIO_AXIS_INCREMENTAL, X3PIO_TYPE_DOUBLE,
                                    1.0};
    const x3pio_axis automatic =
        absolute_axis(X3PIO_TYPE_INT16, X3PIO_AUTO_INCREMENT);
    const x3pio_axis negative = absolute_axis(X3PIO_TYPE_INT16, -1.0);
    const x3pio_axis not_a_number = absolute_axis(X3PIO_TYPE_INT16, NAN);
    const x3pio_axis bytes = absolute_axis(X3PIO_TYPE_UINT8, 1.0);
    const x3pio_axis *invalid[] = {&incremental, &automatic, &negative,
                                   &not_a_number, &bytes};
    for (size_t i = 0; i < sizeof invalid / sizeof invalid[0]; ++i)
    {
        CHECK_STATUS(
            X3PIO_ERR_ARGUMENT,
            x3pio_decode_values(invalid[i], counts, NULL, 2, packed, metres));
        CHECK_STATUS(
            X3PIO_ERR_ARGUMENT,
            x3pio_encode_values(invalid[i], metres, 2, packed, stored, NULL));
    }

    /* A coordinate has to fit the type of the axis. */
    const double far[1] = {1e6};
    int16_t one[1];
    CHECK_STATUS(X3PIO_ERR_RANGE,
                 x3pio_encode_values(&axis, far, 1, packed, one, NULL));
    const int32_t large[1] = {2000000000};
    const x3pio_axis axis32 = absolute_axis(X3PIO_TYPE_INT32, 1e30);
    float small[1];
    CHECK_STATUS(X3PIO_ERR_RANGE,
                 x3pio_decode_values(&axis32, large, NULL, 1,
                                     x3pio_layout_packed(X3PIO_TYPE_FLOAT),
                                     small));
}

int main(void)
{
    test_decode();
    test_output_layout();
    test_encode();
    test_many_values();
    test_arguments();
    return finish_tests();
}
