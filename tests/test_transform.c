/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* Transformations as a measurement procedure uses them: the pose of a sensor
 * in the machine and the alignment of the part are composed and set before the
 * measurement, the points arrive in the part system and are stored in the
 * system of the view, and a later alignment moves the points without a change
 * of the stored numbers. */

#include "helpers.h"

#include <x3pio/convert.h>

#include <math.h>
#include <string.h>

#define PI 3.14159265358979323846

static void check_transformation(const x3pio_transformation *t,
                                 const x3pio_transformation *expected,
                                 double tolerance)
{
    for (size_t i = 0; i < 9; ++i)
    {
        CHECK_NEAR(t->rotation[i], expected->rotation[i], tolerance);
    }
    for (size_t i = 0; i < 3; ++i)
    {
        CHECK_NEAR(t->offset[i], expected->offset[i], tolerance);
    }
}

static x3pio_transformation turned(double ax, double ay, double az,
                                   double angle)
{
    const double axis[3] = {ax, ay, az};
    x3pio_transformation t;
    CHECK_OK(x3pio_transformation_from_axis_angle(axis, angle,
                                                  X3PIO_ANGLE_RADIANS, &t));
    return t;
}

static x3pio_transformation pose(double ax, double ay, double az, double angle,
                                 double x, double y, double z)
{
    x3pio_transformation t = turned(ax, ay, az, angle);
    t.offset[0] = x;
    t.offset[1] = y;
    t.offset[2] = z;
    return t;
}

static void test_validity(void)
{
    const char *why = "";
    const x3pio_transformation identity = x3pio_transformation_identity();
    CHECK(x3pio_transformation_is_valid(&identity, &why));
    CHECK(x3pio_transformation_is_valid(&identity, NULL));
    CHECK(!x3pio_transformation_is_valid(NULL, &why));

    x3pio_transformation mirror = identity;
    mirror.rotation[0] = -1.0;
    CHECK(!x3pio_transformation_is_valid(&mirror, &why));
    CHECK(why[0] != '\0');
    x3pio_transformation scaled = identity;
    scaled.rotation[4] = 1.1;
    CHECK(!x3pio_transformation_is_valid(&scaled, NULL));
    x3pio_transformation far = identity;
    far.offset[2] = INFINITY;
    CHECK(!x3pio_transformation_is_valid(&far, NULL));
    x3pio_transformation not_a_number = identity;
    not_a_number.rotation[1] = NAN;
    CHECK(!x3pio_transformation_is_valid(&not_a_number, NULL));
}

static void test_axis_angle(void)
{
    /* A quarter turn about z takes x to y, counterclockwise seen from +z. */
    const x3pio_transformation quarter = turned(0, 0, 1, PI / 2);
    const double x[3] = {1, 0, 0};
    double g[3];
    x3pio_transformation_to_global(&quarter, x, g);
    CHECK_NEAR(g[0], 0.0, 1e-15);
    CHECK_NEAR(g[1], 1.0, 1e-15);
    CHECK_NEAR(g[2], 0.0, 1e-15);
    CHECK(x3pio_transformation_is_valid(&quarter, NULL));
    CHECK(x3pio_transformation_has_rotation(&quarter));

    /* The axis needs no unit length, and any direction is a rotation. */
    const x3pio_transformation skew = turned(1, 2, -3, 0.7);
    CHECK(x3pio_transformation_is_valid(&skew, NULL));
    const x3pio_transformation unit =
        turned(1 / sqrt(14), 2 / sqrt(14), -3 / sqrt(14), 0.7);
    check_transformation(&skew, &unit, 1e-15);

    const double zero[3] = {0, 0, 0};
    const double nan_axis[3] = {NAN, 0, 1};
    const double z[3] = {0, 0, 1};
    x3pio_transformation t;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_from_axis_angle(
                                         zero, 1.0, X3PIO_ANGLE_RADIANS, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_axis_angle(nan_axis, 1.0,
                                                      X3PIO_ANGLE_RADIANS, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_from_axis_angle(
                                         z, NAN, X3PIO_ANGLE_RADIANS, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_from_axis_angle(
                                         NULL, 1.0, X3PIO_ANGLE_RADIANS, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_from_axis_angle(
                                         z, 1.0, X3PIO_ANGLE_RADIANS, NULL));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_from_axis_angle(
                                         z, 1.0, (x3pio_angle_unit)7, &t));
}

static void test_units(void)
{
    /* A quarter turn is 90 degrees, 100 gradians and pi / 2 radians. */
    const double z[3] = {0, 0, 1};
    x3pio_transformation radians;
    x3pio_transformation degrees;
    x3pio_transformation gradians;
    CHECK_OK(x3pio_transformation_from_axis_angle(
        z, PI / 2, X3PIO_ANGLE_RADIANS, &radians));
    CHECK_OK(x3pio_transformation_from_axis_angle(z, 90.0, X3PIO_ANGLE_DEGREES,
                                                  &degrees));
    CHECK_OK(x3pio_transformation_from_axis_angle(
        z, 100.0, X3PIO_ANGLE_GRADIANS, &gradians));
    check_transformation(&degrees, &radians, 1e-15);
    check_transformation(&gradians, &radians, 1e-15);

    /* The way back, in each unit. */
    const double tilted[3] = {1, -2, 0.5};
    x3pio_transformation t;
    CHECK_OK(x3pio_transformation_from_axis_angle(tilted, 37.5,
                                                  X3PIO_ANGLE_DEGREES, &t));
    double axis[3];
    double angle = 0;
    CHECK_OK(x3pio_transformation_to_axis_angle(&t, axis, &angle,
                                                X3PIO_ANGLE_DEGREES));
    CHECK_NEAR(angle, 37.5, 1e-12);
    const double length = sqrt(1 + 4 + 0.25);
    CHECK_NEAR(axis[0], 1 / length, 1e-14);
    CHECK_NEAR(axis[1], -2 / length, 1e-14);
    CHECK_NEAR(axis[2], 0.5 / length, 1e-14);
    CHECK_OK(x3pio_transformation_to_axis_angle(&t, axis, &angle,
                                                X3PIO_ANGLE_GRADIANS));
    CHECK_NEAR(angle, 37.5 / 360.0 * 400.0, 1e-12);
    CHECK_OK(x3pio_transformation_to_axis_angle(&t, axis, &angle,
                                                X3PIO_ANGLE_RADIANS));
    CHECK_NEAR(angle, 37.5 * PI / 180.0, 1e-14);

    /* A turn of more than a half turn is the same turn the other way round. */
    CHECK_OK(x3pio_transformation_from_axis_angle(z, 270.0, X3PIO_ANGLE_DEGREES,
                                                  &t));
    CHECK_OK(x3pio_transformation_to_axis_angle(&t, axis, &angle,
                                                X3PIO_ANGLE_DEGREES));
    CHECK_NEAR(angle, 90.0, 1e-12);
    CHECK_NEAR(axis[2], -1.0, 1e-14);
    /* The identity has no axis: z, and the angle 0. */
    const x3pio_transformation identity = x3pio_transformation_identity();
    CHECK_OK(x3pio_transformation_to_axis_angle(&identity, axis, &angle,
                                                X3PIO_ANGLE_DEGREES));
    CHECK(angle == 0.0 && axis[0] == 0.0 && axis[1] == 0.0 && axis[2] == 1.0);
    /* A half turn. */
    CHECK_OK(x3pio_transformation_from_axis_angle(z, 180.0, X3PIO_ANGLE_DEGREES,
                                                  &t));
    CHECK_OK(x3pio_transformation_to_axis_angle(&t, axis, &angle,
                                                X3PIO_ANGLE_DEGREES));
    CHECK_NEAR(angle, 180.0, 1e-9);

    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_to_axis_angle(&t, axis, &angle,
                                                    (x3pio_angle_unit)9));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_to_axis_angle(NULL, axis, &angle,
                                                    X3PIO_ANGLE_DEGREES));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_to_axis_angle(&t, NULL, &angle,
                                                    X3PIO_ANGLE_DEGREES));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_to_axis_angle(
                                         &t, axis, NULL, X3PIO_ANGLE_DEGREES));
}

static void test_compose_and_invert(void)
{
    const x3pio_transformation a = pose(1, 0, 0, 0.4, 0.5, -0.2, 0.1);
    const x3pio_transformation b = pose(0, 1, 1, -1.1, 0.01, 0.02, 0.03);
    const x3pio_transformation c = pose(0, 0, 1, 2.0, -3, 4, 5);

    /* The inner transformation is applied first. */
    x3pio_transformation ab;
    CHECK_OK(x3pio_transformation_compose(&a, &b, &ab));
    const double p[3] = {0.3, -0.7, 0.9};
    double inner[3];
    double stepwise[3];
    double at_once[3];
    x3pio_transformation_to_global(&b, p, inner);
    x3pio_transformation_to_global(&a, inner, stepwise);
    x3pio_transformation_to_global(&ab, p, at_once);
    for (size_t i = 0; i < 3; ++i)
    {
        CHECK_NEAR(at_once[i], stepwise[i], 1e-14);
    }
    CHECK(x3pio_transformation_is_valid(&ab, NULL));

    /* Composition is associative. */
    x3pio_transformation bc;
    x3pio_transformation left;
    x3pio_transformation right;
    CHECK_OK(x3pio_transformation_compose(&b, &c, &bc));
    CHECK_OK(x3pio_transformation_compose(&a, &bc, &right));
    CHECK_OK(x3pio_transformation_compose(&ab, &c, &left));
    check_transformation(&left, &right, 1e-13);

    /* The inverse undoes a transformation, and the result may be an argument.
     */
    x3pio_transformation inverse;
    CHECK_OK(x3pio_transformation_invert(&a, &inverse));
    x3pio_transformation unit;
    CHECK_OK(x3pio_transformation_compose(&inverse, &a, &unit));
    const x3pio_transformation identity = x3pio_transformation_identity();
    check_transformation(&unit, &identity, 1e-14);
    double moved[3];
    double back[3];
    x3pio_transformation_to_global(&a, p, moved);
    x3pio_transformation_to_global(&inverse, moved, back);
    for (size_t i = 0; i < 3; ++i)
    {
        CHECK_NEAR(back[i], p[i], 1e-14);
    }
    x3pio_transformation again = a;
    CHECK_OK(x3pio_transformation_invert(&again, &again));
    check_transformation(&again, &inverse, 0.0);
    x3pio_transformation twice = a;
    CHECK_OK(x3pio_transformation_compose(&twice, &twice, &twice));
    x3pio_transformation square;
    CHECK_OK(x3pio_transformation_compose(&a, &a, &square));
    check_transformation(&twice, &square, 0.0);

    x3pio_transformation invalid = identity;
    invalid.rotation[8] = -1.0;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_invert(&invalid, &inverse));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_invert(NULL, &inverse));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_invert(&a, NULL));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_compose(NULL, &a, &inverse));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_compose(&a, NULL, &inverse));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_compose(&a, &a, NULL));
}

static void test_matrix(void)
{
    const x3pio_transformation t = pose(0.3, -0.2, 1, 0.9, 10, 20, 30);
    double m[16];
    x3pio_transformation_to_matrix(&t, m);
    CHECK(m[3] == 10 && m[7] == 20 && m[11] == 30);
    CHECK(m[12] == 0 && m[13] == 0 && m[14] == 0 && m[15] == 1);
    CHECK(m[0] == t.rotation[0] && m[5] == t.rotation[4]
          && m[10] == t.rotation[8] && m[4] == t.rotation[3]);
    x3pio_transformation back;
    CHECK_OK(x3pio_transformation_from_matrix(m, &back));
    check_transformation(&back, &t, 0.0);

    double bad[16];
    memcpy(bad, m, sizeof bad);
    bad[15] = 2.0;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_matrix(bad, &back));
    memcpy(bad, m, sizeof bad);
    bad[12] = 0.5;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_matrix(bad, &back));
    memcpy(bad, m, sizeof bad);
    bad[0] *= 2.0; /* scales */
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_matrix(bad, &back));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_matrix(NULL, &back));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_from_matrix(m, NULL));
}

static void test_quaternion(void)
{
    /* A quarter turn about z. */
    const double s = sqrt(0.5);
    const double quarter[4] = {s, 0, 0, s};
    x3pio_transformation t;
    CHECK_OK(x3pio_transformation_from_quaternion(quarter, &t));
    const x3pio_transformation expected = turned(0, 0, 1, PI / 2);
    check_transformation(&t, &expected, 1e-15);
    /* Any length, and the sign of the quaternion does not matter. */
    const double scaled[4] = {-2 * s, 0, 0, -2 * s};
    x3pio_transformation u;
    CHECK_OK(x3pio_transformation_from_quaternion(scaled, &u));
    check_transformation(&u, &expected, 1e-15);

    /* The way back gives the quaternion of the length 1 with w not negative. */
    double q[4];
    CHECK_OK(x3pio_transformation_to_quaternion(&u, q));
    CHECK_NEAR(q[0], s, 1e-15);
    CHECK_NEAR(q[3], s, 1e-15);
    CHECK_NEAR(q[1], 0.0, 1e-15);

    /* Every branch of the conversion, including half turns about each axis. */
    const double axes[][3] = {{1, 0, 0}, {0, 1, 0},    {0, 0, 1},
                              {1, 2, 3}, {-1, 0.5, 2}, {0, 1, 1}};
    const double angles[] = {0.0, 0.3, 1.5, PI / 2, 2.5, PI, -2.8};
    for (size_t a = 0; a < sizeof axes / sizeof axes[0]; ++a)
    {
        for (size_t k = 0; k < sizeof angles / sizeof angles[0]; ++k)
        {
            x3pio_transformation original;
            CHECK_OK(x3pio_transformation_from_axis_angle(
                axes[a], angles[k], X3PIO_ANGLE_RADIANS, &original));
            double quaternion[4];
            CHECK_OK(x3pio_transformation_to_quaternion(&original, quaternion));
            CHECK_NEAR(quaternion[0] * quaternion[0]
                           + quaternion[1] * quaternion[1]
                           + quaternion[2] * quaternion[2]
                           + quaternion[3] * quaternion[3],
                       1.0, 1e-14);
            CHECK(quaternion[0] >= 0.0);
            x3pio_transformation back;
            CHECK_OK(x3pio_transformation_from_quaternion(quaternion, &back));
            check_transformation(&back, &original, 1e-13);
        }
    }

    const double zero[4] = {0, 0, 0, 0};
    const double nan_quaternion[4] = {1, 0, NAN, 0};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_quaternion(zero, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_quaternion(nan_quaternion, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_quaternion(NULL, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_quaternion(quarter, NULL));
    x3pio_transformation mirror = x3pio_transformation_identity();
    mirror.rotation[0] = -1.0;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_to_quaternion(&mirror, q));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_to_quaternion(NULL, q));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_to_quaternion(&t, NULL));
}

static void test_frame(void)
{
    x3pio_transformation t;
    const double origin[3] = {1, 2, 3};
    const double along_x[3] = {1, 0, 0};
    const double along_y[3] = {0, 1, 0};
    CHECK_OK(x3pio_transformation_from_frame(origin, along_x, along_y, &t));
    x3pio_transformation expected = x3pio_transformation_identity();
    expected.offset[0] = 1;
    expected.offset[1] = 2;
    expected.offset[2] = 3;
    check_transformation(&t, &expected, 0.0);

    /* The x axis along y, and the plane towards -x: a quarter turn about z. */
    const double up[3] = {0, 5, 0};
    const double left[3] = {-2, 0, 0};
    CHECK_OK(x3pio_transformation_from_frame(origin, up, left, &t));
    const x3pio_transformation quarter = pose(0, 0, 1, PI / 2, 1, 2, 3);
    check_transformation(&t, &quarter, 1e-15);
    CHECK(x3pio_transformation_is_valid(&t, NULL));

    /* The vector of the plane need not be perpendicular: the y axis is. */
    const double slanted[3] = {1, 2, 0};
    CHECK_OK(x3pio_transformation_from_frame(origin, along_x, slanted, &t));
    CHECK_NEAR(t.rotation[1], 0.0, 1e-15);
    CHECK_NEAR(t.rotation[4], 1.0, 1e-15);
    CHECK_NEAR(t.rotation[8], 1.0, 1e-15);

    /* A frame of a tilted plane is a rotation too. */
    const double tilted_x[3] = {1, 1, 0};
    const double tilted_plane[3] = {0, 0.3, 1};
    CHECK_OK(
        x3pio_transformation_from_frame(origin, tilted_x, tilted_plane, &t));
    CHECK(x3pio_transformation_is_valid(&t, NULL));

    const double zero[3] = {0, 0, 0};
    const double parallel[3] = {-3, 0, 0};
    const double nan_vector[3] = {NAN, 0, 0};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_frame(origin, zero, along_y, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_from_frame(
                                         origin, along_x, parallel, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_frame(origin, along_x, zero, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_from_frame(
                                         origin, nan_vector, along_y, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_transformation_from_frame(NULL, along_x, along_y, &t));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_transformation_from_frame(
                                         origin, along_x, along_y, NULL));
}

static void test_document(void)
{
    x3pio_document *d = NULL;
    CHECK_OK(x3pio_document_create(&d));
    const x3pio_transformation first = pose(1, 0, 0, 0.3, 0.1, 0.2, 0.3);
    const x3pio_transformation by = pose(0, 0, 1, 1.2, -1, 2, -3);
    CHECK_OK(x3pio_document_set_transformation(d, &first));
    CHECK_OK(x3pio_document_transform(d, &by));
    x3pio_transformation expected;
    CHECK_OK(x3pio_transformation_compose(&by, &first, &expected));
    const x3pio_transformation now = x3pio_document_transformation(d);
    check_transformation(&now, &expected, 0.0);

    /* A transformation that is not a rotation changes nothing. */
    x3pio_transformation mirror = x3pio_transformation_identity();
    mirror.rotation[0] = -1.0;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_document_transform(d, &mirror));
    const x3pio_transformation unchanged = x3pio_document_transformation(d);
    check_transformation(&unchanged, &expected, 0.0);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_document_transform(NULL, &by));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_document_transform(d, NULL));
    x3pio_document_free(d);
}

enum
{
    COLUMNS = 6,
    ROWS = 5,
    COUNT = COLUMNS * ROWS
};

/* The points of a patch in the view system of the sensor: a grid of 1 mm with a
 * curved surface. */
static void patch_in_view(double *x, double *y, double *z)
{
    for (size_t i = 0; i < COUNT; ++i)
    {
        const size_t u = i % COLUMNS;
        const size_t v = i / COLUMNS;
        x[i] = (double)u * 1e-3;
        y[i] = (double)v * 1e-3;
        z[i] = 2e-5 * sin(0.7 * (double)i);
    }
}

static x3pio_document *patch_document(const x3pio_transformation *t)
{
    x3pio_document *d = NULL;
    CHECK_OK(x3pio_document_create(&d));
    CHECK_OK(x3pio_document_set_feature_surface(d, COLUMNS, ROWS, 1e-3, 1e-3,
                                                X3PIO_TYPE_DOUBLE, 1.0, 1));
    CHECK_OK(x3pio_document_set_transformation(d, t));
    return d;
}

/* Reads the points of a file and places them with its transformation. */
static void read_placed(x3pio_reader *reader, const x3pio_fields *into,
                        size_t count)
{
    CHECK_OK(x3pio_read_points(reader, into, count));
    const x3pio_transformation pose =
        x3pio_document_transformation(x3pio_reader_document(reader));
    x3pio_const_fields view;
    x3pio_const_fields_init(&view);
    view.x = (x3pio_const_field){into->x.data, into->x.layout};
    view.y = (x3pio_const_field){into->y.data, into->y.layout};
    view.z = (x3pio_const_field){into->z.data, into->z.layout};
    CHECK_OK(x3pio_transformation_apply(&pose, &view, into, count));
}

/* A sensor on a machine, a part on the table: the pose of the sensor in the
 * machine, and the alignment of the part in the machine, which a measurement
 * program sets before the first point. The patch lies in the part system. */
static void test_measurement(void)
{
    const x3pio_transformation sensor_in_machine =
        pose(0, 1, 0, 0.35, 412.5e-3, 180.25e-3, 95.0e-3);
    const x3pio_transformation part_in_machine =
        pose(0, 0, 1, -0.6, 400.0e-3, 150.0e-3, 80.0e-3);
    x3pio_transformation machine_in_part;
    CHECK_OK(x3pio_transformation_invert(&part_in_machine, &machine_in_part));
    x3pio_transformation sensor_in_part;
    CHECK_OK(x3pio_transformation_compose(&machine_in_part, &sensor_in_machine,
                                          &sensor_in_part));

    double vx[COUNT];
    double vy[COUNT];
    double vz[COUNT];
    patch_in_view(vx, vy, vz);
    double gx[COUNT];
    double gy[COUNT];
    double gz[COUNT];
    for (size_t i = 0; i < COUNT; ++i)
    {
        const double view[3] = {vx[i], vy[i], vz[i]};
        double global[3];
        x3pio_transformation_to_global(&sensor_in_part, view, global);
        gx[i] = global[0];
        gy[i] = global[1];
        gz[i] = global[2];
    }

    /* The points arrive in the part system; the file stores the view. */
    x3pio_document *d = patch_document(&sensor_in_part);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_writer_create(&writer));
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    CHECK_OK(create_in_buffer(writer, d, &bytes));
    const x3pio_layout *packed = x3pio_layout_packed(X3PIO_TYPE_DOUBLE);
    x3pio_const_fields part;
    x3pio_const_fields_init(&part);
    part.x = (x3pio_const_field){gx, *packed};
    part.y = (x3pio_const_field){gy, *packed};
    part.z = (x3pio_const_field){gz, *packed};
    x3pio_transformation part_to_sensor;
    CHECK_OK(x3pio_transformation_invert(&sensor_in_part, &part_to_sensor));
    double sx[COUNT];
    double sy[COUNT];
    double sz[COUNT];
    x3pio_fields sensor;
    x3pio_fields_init(&sensor);
    sensor.x = (x3pio_field){sx, *packed};
    sensor.y = (x3pio_field){sy, *packed};
    sensor.z = (x3pio_field){sz, *packed};
    CHECK_OK(
        x3pio_transformation_apply(&part_to_sensor, &part, &sensor, COUNT));
    CHECK_OK(x3pio_write_z_matrix(writer, packed, sz));
    CHECK_OK(x3pio_end_file(writer));
    x3pio_writer_free(writer);

    /* The view is what the sensor measured, the global points are the input. */
    x3pio_reader *reader = NULL;
    CHECK_OK(x3pio_reader_create(&reader));
    CHECK_OK(x3pio_open_memory(reader, bytes.data, bytes.size));
    double rx[COUNT];
    double ry[COUNT];
    double rz[COUNT];
    x3pio_fields into;
    x3pio_fields_init(&into);
    into.x = (x3pio_field){rx, *packed};
    into.y = (x3pio_field){ry, *packed};
    into.z = (x3pio_field){rz, *packed};
    CHECK_OK(x3pio_read_points(reader, &into, COUNT));
    x3pio_reader_free(reader);
    for (size_t i = 0; i < COUNT; ++i)
    {
        CHECK_NEAR(rx[i], vx[i], 1e-12);
        CHECK_NEAR(ry[i], vy[i], 1e-12);
        CHECK_NEAR(rz[i], vz[i], 1e-12);
    }
    CHECK_OK(x3pio_reader_create(&reader));
    CHECK_OK(x3pio_open_memory(reader, bytes.data, bytes.size));
    read_placed(reader, &into, COUNT);
    x3pio_reader_free(reader);
    for (size_t i = 0; i < COUNT; ++i)
    {
        CHECK_NEAR(rx[i], gx[i], 1e-12);
        CHECK_NEAR(ry[i], gy[i], 1e-12);
        CHECK_NEAR(rz[i], gz[i], 1e-12);
    }

    /* A later alignment to a model moves the points in the part system. The
     * file is copied with the stored numbers unchanged. */
    const x3pio_transformation correction =
        pose(1, 0.2, 0, 0.002, 30e-6, -12e-6, 8e-6);
    CHECK_OK(x3pio_reader_create(&reader));
    CHECK_OK(x3pio_open_memory(reader, bytes.data, bytes.size));
    x3pio_document *moved = NULL;
    CHECK_OK(x3pio_document_create(&moved));
    CHECK_OK(x3pio_document_copy(moved, x3pio_reader_document(reader)));
    CHECK_OK(x3pio_document_transform(moved, &correction));
    double stored[COUNT];
    x3pio_fields raw;
    x3pio_fields_init(&raw);
    raw.z = (x3pio_field){stored, *packed};
    CHECK_OK(x3pio_read_data(reader, &raw, COUNT));
    x3pio_reader_free(reader);

    CHECK_OK(x3pio_writer_create(&writer));
    x3pio_buffer second;
    x3pio_buffer_init(&second);
    CHECK_OK(create_in_buffer(writer, moved, &second));
    x3pio_const_fields copy;
    x3pio_const_fields_init(&copy);
    copy.z = (x3pio_const_field){stored, *packed};
    CHECK_OK(x3pio_write_data(writer, &copy, COUNT));
    CHECK_OK(x3pio_end_file(writer));
    x3pio_writer_free(writer);

    CHECK_OK(x3pio_reader_create(&reader));
    CHECK_OK(x3pio_open_memory(reader, second.data, second.size));
    double again[COUNT];
    raw.z = (x3pio_field){again, *packed};
    CHECK_OK(x3pio_read_data(reader, &raw, COUNT));
    for (size_t i = 0; i < COUNT; ++i)
    {
        CHECK(equals(stored[i], again[i]));
    }
    x3pio_reader_free(reader);
    CHECK_OK(x3pio_reader_create(&reader));
    CHECK_OK(x3pio_open_memory(reader, second.data, second.size));
    read_placed(reader, &into, COUNT);
    x3pio_reader_free(reader);
    for (size_t i = 0; i < COUNT; ++i)
    {
        const double before[3] = {gx[i], gy[i], gz[i]};
        double after[3];
        x3pio_transformation_to_global(&correction, before, after);
        CHECK_NEAR(rx[i], after[0], 1e-12);
        CHECK_NEAR(ry[i], after[1], 1e-12);
        CHECK_NEAR(rz[i], after[2], 1e-12);
    }
    x3pio_buffer_free(&second);
    x3pio_buffer_free(&bytes);
    x3pio_document_free(moved);
    x3pio_document_free(d);
}

int main(void)
{
    test_validity();
    test_axis_angle();
    test_units();
    test_compose_and_invert();
    test_matrix();
    test_quaternion();
    test_frame();
    test_document();
    test_measurement();
    return finish_tests();
}
