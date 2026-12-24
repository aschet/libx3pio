/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* A file holds the points in the view coordinate system.
 * x3pio_transformation_apply() takes them to the global one with the
 * transformation of the document, and back with its inverse. */

#include "helpers.h"

#include <stdint.h>

enum
{
    COLUMNS = 4,
    ROWS = 3,
    COUNT = COLUMNS * ROWS
};

/* A turn by 90 degrees about z, then a large shift: the machine coordinates of
 * a part that sits far from the origin. */
static x3pio_transformation transformation(void)
{
    x3pio_transformation p = x3pio_transformation_identity();
    p.rotation[0] = 0.0;
    p.rotation[1] = -1.0;
    p.rotation[3] = 1.0;
    p.rotation[4] = 0.0;
    p.offset[0] = 1000.0;
    p.offset[1] = -2000.0;
    p.offset[2] = 3.0;
    return p;
}

static x3pio_reader *open_bytes(const x3pio_buffer *bytes)
{
    x3pio_reader *reader = NULL;
    CHECK_OK(x3pio_reader_create(&reader));
    CHECK_OK(x3pio_open_memory(reader, bytes->data, bytes->size));
    return reader;
}

static const x3pio_layout *packed(x3pio_type type)
{
    return x3pio_layout_packed(type);
}

static x3pio_fields fields_of(void *x, void *y, void *z)
{
    x3pio_fields f;
    x3pio_fields_init(&f);
    f.x = (x3pio_field){x, *packed(X3PIO_TYPE_DOUBLE)};
    f.y = (x3pio_field){y, *packed(X3PIO_TYPE_DOUBLE)};
    f.z = (x3pio_field){z, *packed(X3PIO_TYPE_DOUBLE)};
    return f;
}

static x3pio_const_fields const_fields_of(const double *x, const double *y,
                                          const double *z)
{
    x3pio_const_fields f;
    x3pio_const_fields_init(&f);
    f.x = (x3pio_const_field){x, *packed(X3PIO_TYPE_DOUBLE)};
    f.y = (x3pio_const_field){y, *packed(X3PIO_TYPE_DOUBLE)};
    f.z = (x3pio_const_field){z, *packed(X3PIO_TYPE_DOUBLE)};
    return f;
}

/* Applies a transformation to points in packed arrays of doubles. */
static void place(const x3pio_transformation *p, const double *x,
                  const double *y, const double *z, double *to_x, double *to_y,
                  double *to_z, size_t count)
{
    const x3pio_const_fields from = const_fields_of(x, y, z);
    const x3pio_fields to = fields_of(to_x, to_y, to_z);
    CHECK_OK(x3pio_transformation_apply(p, &from, &to, count));
}

/* Points of a machine are stored in the view system of a cloud by the inverse
 * of the transformation, and are placed again after they are read. */
static void test_cloud(x3pio_type type, double increment, double tolerance)
{
    const x3pio_transformation p = transformation();
    double vx[COUNT];
    double vy[COUNT];
    double vz[COUNT];
    double gx[COUNT];
    double gy[COUNT];
    double gz[COUNT];
    for (size_t i = 0; i < COUNT; ++i)
    {
        vx[i] = 1e-3 * (double)i;
        const size_t row = i % 5;
        vy[i] = 2e-3 * (double)row;
        vz[i] = 1e-4 * (double)(i * i);
    }
    place(&p, vx, vy, vz, gx, gy, gz, COUNT);
    for (size_t i = 0; i < COUNT; ++i)
    {
        const double view[3] = {vx[i], vy[i], vz[i]};
        double global[3];
        x3pio_transformation_to_global(&p, view, global);
        CHECK(gx[i] == global[0] && gy[i] == global[1] && gz[i] == global[2]);
    }

    x3pio_transformation inverse;
    CHECK_OK(x3pio_transformation_invert(&p, &inverse));
    double x[COUNT];
    double y[COUNT];
    double z[COUNT];
    place(&inverse, gx, gy, gz, x, y, z, COUNT);

    x3pio_document *doc = NULL;
    CHECK_OK(x3pio_document_create(&doc));
    CHECK_OK(
        x3pio_document_set_feature_point_cloud(doc, COUNT, type, increment));
    CHECK_OK(x3pio_document_set_transformation(doc, &p));
    CHECK(!x3pio_document_has_z_matrix(doc));
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_writer_create(&writer));
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    CHECK_OK(create_in_buffer(writer, doc, &bytes));
    const x3pio_const_fields from = const_fields_of(x, y, z);
    CHECK_OK(x3pio_write_points(writer, &from, COUNT));
    CHECK_OK(x3pio_end_file(writer));
    x3pio_writer_free(writer);

    x3pio_reader *reader = open_bytes(&bytes);
    x3pio_fields into = fields_of(x, y, z);
    CHECK_OK(x3pio_read_points(reader, &into, COUNT));
    for (size_t i = 0; i < COUNT; ++i)
    {
        CHECK_NEAR(x[i], vx[i], tolerance);
        CHECK_NEAR(y[i], vy[i], tolerance);
        CHECK_NEAR(z[i], vz[i], tolerance);
    }
    /* In the buffers of the points, with the transformation of the file. */
    const x3pio_transformation stored =
        x3pio_document_transformation(x3pio_reader_document(reader));
    place(&stored, x, y, z, x, y, z, COUNT);
    for (size_t i = 0; i < COUNT; ++i)
    {
        CHECK_NEAR(x[i], gx[i], tolerance);
        CHECK_NEAR(y[i], gy[i], tolerance);
        CHECK_NEAR(z[i], gz[i], tolerance);
    }
    x3pio_reader_free(reader);
    x3pio_buffer_free(&bytes);
    x3pio_document_free(doc);
}

/* The arithmetic is in double precision, before a coordinate is narrowed to the
 * float of the program. */
static void test_float_buffers(void)
{
    const x3pio_transformation p = transformation();
    const double vx[2] = {1.234567e-3, 2.5e-3};
    const double vy[2] = {-7.654321e-3, 1e-3};
    const double vz[2] = {1.5e-6, 2.5e-6};
    float x[2];
    float y[2];
    float z[2];
    x3pio_fields to;
    x3pio_fields_init(&to);
    to.x = (x3pio_field){x, *packed(X3PIO_TYPE_FLOAT)};
    to.y = (x3pio_field){y, *packed(X3PIO_TYPE_FLOAT)};
    to.z = (x3pio_field){z, *packed(X3PIO_TYPE_FLOAT)};
    const x3pio_const_fields from = const_fields_of(vx, vy, vz);
    CHECK_OK(x3pio_transformation_apply(&p, &from, &to, 2));
    for (size_t i = 0; i < 2; ++i)
    {
        const double view[3] = {vx[i], vy[i], vz[i]};
        double global[3];
        x3pio_transformation_to_global(&p, view, global);
        CHECK(x[i] == (float)global[0]);
        CHECK(y[i] == (float)global[1]);
        CHECK(z[i] == (float)global[2]);
    }
}

/* The z matrix of a grid is in the view system. The points of the grid, placed,
 * are turned with the part, and a point that was not measured has no place. */
static void test_grid(void)
{
    const x3pio_transformation p = transformation();
    x3pio_document *doc = NULL;
    CHECK_OK(x3pio_document_create(&doc));
    CHECK_OK(x3pio_document_set_feature_surface(doc, COLUMNS, ROWS, 1e-3, 2e-3,
                                                X3PIO_TYPE_FLOAT, 1.0, 1));
    CHECK_OK(x3pio_document_set_transformation(doc, &p));
    CHECK(x3pio_document_has_z_matrix(doc));
    CHECK(!x3pio_document_has_z_matrix(NULL));
    double view_z[COUNT];
    for (size_t i = 0; i < COUNT; ++i)
    {
        view_z[i] = i == 5 ? NAN : 1e-6 * (double)i;
    }
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_writer_create(&writer));
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    CHECK_OK(create_in_buffer(writer, doc, &bytes));
    CHECK_OK(x3pio_write_z_matrix(writer, packed(X3PIO_TYPE_DOUBLE), view_z));
    CHECK_OK(x3pio_end_file(writer));
    x3pio_writer_free(writer);

    x3pio_reader *reader = open_bytes(&bytes);
    double back[COUNT];
    CHECK_OK(x3pio_read_z_matrix(reader, packed(X3PIO_TYPE_DOUBLE), back));
    for (size_t i = 0; i < COUNT; ++i)
    {
        CHECK(i == 5 ? isnan(back[i]) : fabs(back[i] - view_z[i]) < 1e-9);
    }
    x3pio_reader_free(reader);

    double x[COUNT];
    double y[COUNT];
    double z[COUNT];
    x3pio_fields into = fields_of(x, y, z);
    reader = open_bytes(&bytes);
    CHECK_OK(x3pio_read_points(reader, &into, COUNT));
    place(&p, x, y, z, x, y, z, COUNT);
    for (size_t i = 0; i < COUNT; ++i)
    {
        if (i == 5)
        {
            CHECK(isnan(x[i]) && isnan(y[i]) && isnan(z[i]));
            continue;
        }
        const size_t column = i % COLUMNS;
        const size_t row = i / COLUMNS;
        const double view[3] = {1e-3 * (double)column, 2e-3 * (double)row,
                                view_z[i]};
        double global[3];
        x3pio_transformation_to_global(&p, view, global);
        CHECK_NEAR(x[i], global[0], 1e-6);
        CHECK_NEAR(y[i], global[1], 1e-6);
        CHECK_NEAR(z[i], global[2], 1e-6);
    }
    x3pio_reader_free(reader);
    x3pio_buffer_free(&bytes);
    x3pio_document_free(doc);
}

static void test_arguments(void)
{
    const x3pio_transformation p = transformation();
    double a[2] = {1, NAN};
    double b[2] = {2, 3};
    double c[2] = {3, 4};
    double to_a[2];
    double to_b[2];
    double to_c[2];
    uint8_t mask[2] = {0, 1};
    x3pio_const_fields from = const_fields_of(a, b, c);
    x3pio_fields to = fields_of(to_a, to_b, to_c);

    /* A NaN, or a point that the mask marks, is NaN in all three coordinates,
     * also without a rotation. */
    const x3pio_transformation identity = x3pio_transformation_identity();
    CHECK_OK(x3pio_transformation_apply(&identity, &from, &to, 2));
    CHECK(to_a[0] == 1 && to_b[0] == 2 && to_c[0] == 3);
    CHECK(isnan(to_a[1]) && isnan(to_b[1]) && isnan(to_c[1]));
    from.valid = (x3pio_const_field){mask, *packed(X3PIO_TYPE_UINT8)};
    CHECK_OK(x3pio_transformation_apply(&identity, &from, &to, 2));
    CHECK(isnan(to_a[0]) && isnan(to_b[0]) && isnan(to_c[0]));
    from.valid.data = NULL;
    CHECK_OK(x3pio_transformation_apply(&p, &from, &to, 0));

    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_apply(NULL, &from, &to, 2));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_apply(&p, NULL, &to, 2));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_apply(&p, &from, NULL, 2));
    x3pio_transformation mirror = identity;
    mirror.rotation[0] = -1.0;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_apply(&mirror, &from, &to, 2));
    /* All three coordinates are needed. */
    x3pio_const_fields two = const_fields_of(a, b, NULL);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_apply(&p, &two, &to, 2));
    x3pio_fields partial = fields_of(to_a, NULL, to_c);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_apply(&p, &from, &partial, 2));
    /* The mask is not a result, and coordinates are floats or doubles. */
    x3pio_fields masked = to;
    masked.valid = (x3pio_field){mask, *packed(X3PIO_TYPE_UINT8)};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_apply(&p, &from, &masked, 2));
    x3pio_fields integers = to;
    integers.x.layout = *packed(X3PIO_TYPE_INT32);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_apply(&p, &from, &integers, 2));
    /* A float does not hold every double. */
    a[1] = 1e39;
    float narrow[2];
    x3pio_fields floats = to;
    floats.x = (x3pio_field){narrow, *packed(X3PIO_TYPE_FLOAT)};
    CHECK_STATUS(X3PIO_ERR_RANGE,
                 x3pio_transformation_apply(&identity, &from, &floats, 2));
}

/* The layers of a file are rows that follow each other: each call can read one
 * into an array of its own. */
static void test_layers_in_separate_buffers(void)
{
    enum
    {
        LAYERS = 3,
        PIXELS = COLUMNS * ROWS
    };
    x3pio_document *doc = NULL;
    CHECK_OK(x3pio_document_create(&doc));
    CHECK_OK(x3pio_document_set_feature_surface(
        doc, COLUMNS, ROWS, 1e-3, 1e-3, X3PIO_TYPE_DOUBLE, 1.0, LAYERS));
    double images[LAYERS][PIXELS];
    for (size_t l = 0; l < LAYERS; ++l)
    {
        for (size_t i = 0; i < PIXELS; ++i)
        {
            images[l][i] = 1e-6 * (double)(100 * l + i);
        }
    }
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_writer_create(&writer));
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    CHECK_OK(create_in_buffer(writer, doc, &bytes));
    for (size_t l = 0; l < LAYERS; ++l)
    {
        const x3pio_const_fields from = const_fields_of(NULL, NULL, images[l]);
        CHECK_OK(x3pio_write_points(writer, &from, PIXELS));
    }
    CHECK_OK(x3pio_end_file(writer));
    x3pio_writer_free(writer);

    double back[LAYERS][PIXELS];
    x3pio_reader *reader = open_bytes(&bytes);
    for (size_t l = 0; l < LAYERS; ++l)
    {
        const x3pio_fields into = fields_of(NULL, NULL, back[l]);
        CHECK_OK(x3pio_read_points(reader, &into, PIXELS));
    }
    for (size_t l = 0; l < LAYERS; ++l)
    {
        for (size_t i = 0; i < PIXELS; ++i)
        {
            CHECK_NEAR(back[l][i], images[l][i], 1e-15);
        }
    }
    /* All rows are used up. */
    const x3pio_fields more = fields_of(NULL, NULL, back[0]);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_read_points(reader, &more, COLUMNS));
    x3pio_reader_free(reader);
    x3pio_buffer_free(&bytes);
    x3pio_document_free(doc);
}

/* Points of the global system go in and come out as they are: the file holds
 * them in the view system, and the buffers of the program stay. */
static void test_global_points(x3pio_type type, double increment,
                               double tolerance)
{
    x3pio_transformation p = transformation();
    double gx[COUNT];
    double gy[COUNT];
    double gz[COUNT];
    double kept[COUNT];
    for (size_t i = 0; i < COUNT; ++i)
    {
        gx[i] = 1000.0 + 1e-3 * (double)i;
        const size_t row = i % 5;
        gy[i] = -2000.0 + 2e-3 * (double)row;
        gz[i] = 3.0 + 1e-4 * (double)(i * i);
        kept[i] = gx[i];
    }
    const x3pio_const_fields from = const_fields_of(gx, gy, gz);
    CHECK_OK(x3pio_transformation_center(&p, &from, COUNT));
    CHECK_NEAR(p.offset[0], 1000.0 + 5.5e-3, 1e-9);
    CHECK_NEAR(p.offset[1], -2000.0 + 4e-3, 1e-9);
    CHECK_NEAR(p.offset[2], 3.0 + 60.5e-4, 1e-9);

    x3pio_document *doc = NULL;
    CHECK_OK(x3pio_document_create(&doc));
    CHECK_OK(
        x3pio_document_set_feature_point_cloud(doc, COUNT, type, increment));
    CHECK_OK(x3pio_document_set_transformation(doc, &p));
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_writer_create(&writer));
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    CHECK_OK(create_in_buffer(writer, doc, &bytes));
    CHECK_OK(x3pio_write_global_points(writer, &from, COUNT));
    CHECK_OK(x3pio_end_file(writer));
    x3pio_writer_free(writer);
    for (size_t i = 0; i < COUNT; ++i)
    {
        CHECK(gx[i] == kept[i]);
    }

    double x[COUNT];
    double y[COUNT];
    double z[COUNT];
    const x3pio_fields into = fields_of(x, y, z);
    x3pio_reader *reader = open_bytes(&bytes);
    CHECK_OK(x3pio_read_points(reader, &into, COUNT));
    for (size_t i = 0; i < COUNT; ++i)
    {
        const double global[3] = {gx[i], gy[i], gz[i]};
        double view[3];
        x3pio_transformation_to_view(&p, global, view);
        CHECK_NEAR(x[i], view[0], tolerance);
        CHECK_NEAR(y[i], view[1], tolerance);
        CHECK_NEAR(z[i], view[2], tolerance);
    }
    x3pio_reader_free(reader);

    reader = open_bytes(&bytes);
    CHECK_OK(x3pio_read_global_points(reader, &into, COUNT));
    for (size_t i = 0; i < COUNT; ++i)
    {
        CHECK_NEAR(x[i], gx[i], tolerance);
        CHECK_NEAR(y[i], gy[i], tolerance);
        CHECK_NEAR(z[i], gz[i], tolerance);
    }
    x3pio_reader_free(reader);
    x3pio_buffer_free(&bytes);
    x3pio_document_free(doc);
}

/* Heights far from zero: the offset of z takes them into the range of the
 * type, and the matrix stays a matrix. */
static void test_global_z_matrix(void)
{
    x3pio_transformation p = x3pio_transformation_identity();
    p.offset[0] = 0.25;
    double global_z[COUNT];
    for (size_t i = 0; i < COUNT; ++i)
    {
        global_z[i] = i == 5 ? NAN : 0.3 + 1e-6 * (double)i;
    }
    x3pio_const_fields from = const_fields_of(NULL, NULL, global_z);
    CHECK_OK(x3pio_transformation_center(&p, &from, COUNT));
    CHECK(p.offset[0] == 0.25);
    CHECK_NEAR(p.offset[2], 0.3 + 5.5e-6, 1e-12);

    x3pio_document *doc = NULL;
    CHECK_OK(x3pio_document_create(&doc));
    CHECK_OK(x3pio_document_set_feature_surface(doc, COLUMNS, ROWS, 1e-3, 2e-3,
                                                X3PIO_TYPE_INT16,
                                                X3PIO_AUTO_INCREMENT, 1));
    CHECK_OK(x3pio_document_set_transformation(doc, &p));
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_writer_create(&writer));
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    CHECK_OK(create_in_buffer(writer, doc, &bytes));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_write_global_points(writer, &from, COUNT));
    CHECK_OK(x3pio_write_global_z_matrix(writer, packed(X3PIO_TYPE_DOUBLE),
                                         global_z));
    CHECK_OK(x3pio_end_file(writer));
    x3pio_writer_free(writer);

    double back[COUNT];
    x3pio_reader *reader = open_bytes(&bytes);
    CHECK_OK(
        x3pio_read_global_z_matrix(reader, packed(X3PIO_TYPE_DOUBLE), back));
    for (size_t i = 0; i < COUNT; ++i)
    {
        /* The increment fits half the range of 11 um, not the 0.3 m. */
        CHECK(i == 5 ? isnan(back[i]) : fabs(back[i] - global_z[i]) < 1e-9);
    }
    x3pio_reader_free(reader);

    reader = open_bytes(&bytes);
    CHECK_OK(x3pio_read_z_matrix(reader, packed(X3PIO_TYPE_DOUBLE), back));
    CHECK_NEAR(back[0], global_z[0] - p.offset[2], 1e-9);
    x3pio_reader_free(reader);
    x3pio_buffer_free(&bytes);

    /* Under a rotation z of the global system is no matrix. */
    const x3pio_transformation turned = transformation();
    CHECK_OK(x3pio_document_set_transformation(doc, &turned));
    CHECK_OK(x3pio_writer_create(&writer));
    x3pio_buffer_init(&bytes);
    CHECK_OK(create_in_buffer(writer, doc, &bytes));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_write_global_z_matrix(writer, packed(X3PIO_TYPE_DOUBLE),
                                             global_z));
    CHECK_OK(x3pio_write_z_matrix(writer, packed(X3PIO_TYPE_DOUBLE), global_z));
    CHECK_OK(x3pio_end_file(writer));
    x3pio_writer_free(writer);
    reader = open_bytes(&bytes);
    CHECK_STATUS(
        X3PIO_ERR_ARGUMENT,
        x3pio_read_global_z_matrix(reader, packed(X3PIO_TYPE_DOUBLE), back));
    /* Points are what the grid has there. */
    double x[COUNT];
    double y[COUNT];
    double z[COUNT];
    const x3pio_fields into = fields_of(x, y, z);
    CHECK_OK(x3pio_read_global_points(reader, &into, COUNT));
    const double view[3] = {1e-3, 0.0, global_z[1]};
    double expected[3];
    x3pio_transformation_to_global(&turned, view, expected);
    CHECK_NEAR(x[1], expected[0], 1e-6);
    CHECK_NEAR(y[1], expected[1], 1e-6);
    CHECK_NEAR(z[1], expected[2], 1e-6);
    CHECK(isnan(x[5]) && isnan(y[5]) && isnan(z[5]));
    x3pio_reader_free(reader);
    /* One coordinate alone, though the rotation takes it from the others. */
    double alone[COUNT];
    const x3pio_fields only_y = fields_of(NULL, alone, NULL);
    reader = open_bytes(&bytes);
    CHECK_OK(x3pio_read_global_points(reader, &only_y, COUNT));
    for (size_t i = 0; i < COUNT; ++i)
    {
        CHECK(i == 5 ? isnan(alone[i]) : alone[i] == y[i]);
    }
    x3pio_reader_free(reader);
    x3pio_buffer_free(&bytes);
    x3pio_document_free(doc);
}

/* The centre counts only the points that were measured. */
static void test_center(void)
{
    double a[3] = {1, 100, 3};
    double b[3] = {2, 100, 6};
    double c[3] = {5, NAN, 7};
    uint8_t mask[3] = {1, 1, 1};
    x3pio_transformation p = transformation();
    x3pio_const_fields from = const_fields_of(a, b, c);
    CHECK_OK(x3pio_transformation_center(&p, &from, 3));
    CHECK(p.offset[0] == 2 && p.offset[1] == 4 && p.offset[2] == 6);
    CHECK(x3pio_transformation_has_rotation(&p));
    mask[2] = 0;
    from.valid = (x3pio_const_field){mask, *packed(X3PIO_TYPE_UINT8)};
    CHECK_OK(x3pio_transformation_center(&p, &from, 3));
    CHECK(p.offset[0] == 1 && p.offset[1] == 2 && p.offset[2] == 5);
    CHECK_OK(x3pio_transformation_center(&p, &from, 0));
    CHECK(p.offset[2] == 5);

    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_center(NULL, &from, 3));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_center(&p, NULL, 3));
    const x3pio_const_fields none = const_fields_of(NULL, NULL, NULL);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_center(&p, &none, 3));
    from.valid.layout = *packed(X3PIO_TYPE_INT32);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_center(&p, &from, 3));
}

int main(void)
{
    test_cloud(X3PIO_TYPE_DOUBLE, 1.0, 1e-9);
    test_cloud(X3PIO_TYPE_INT32, 1e-9, 2e-9);
    test_float_buffers();
    test_grid();
    test_arguments();
    test_global_points(X3PIO_TYPE_DOUBLE, 1.0, 1e-9);
    test_global_points(X3PIO_TYPE_INT32, 1e-9, 2e-9);
    test_global_z_matrix();
    test_center();
    test_layers_in_separate_buffers();
    return finish_tests();
}
