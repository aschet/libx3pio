#include <x3pio/x3pio.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* How a measurement program handles coordinate systems. A file holds a
 * measurement in the view system, that of the sensor, and its transformation is
 * the pose of the view in the global system, here the system of a part. The
 * program evaluates a surface in the view system and uses the pose only to say
 * where something is on the part. Points that it has in the part system, as a
 * coordinate measuring machine delivers them, go in and come out as they are.
 */

enum
{
    WIDTH = 64,
    HEIGHT = 48,
    /* The region that is cut out. */
    U0 = 16,
    V0 = 8,
    CUT_WIDTH = 32,
    CUT_HEIGHT = 24
};

#define STEP 2e-6

/* The pose of the sensor when it measures: turned by 90 degrees about z and
 * moved to the place of the patch on the part. A program knows it before the
 * measurement, from its machine or robot and the alignment of the part. */
static x3pio_transformation sensor_pose(void)
{
    const double z_axis[3] = {0.0, 0.0, 1.0};
    x3pio_transformation pose = x3pio_identity();
    x3pio_from_axis_angle(z_axis, acos(-1.0) / 2.0, &pose);
    pose.offset[0] = 0.250;
    pose.offset[1] = -0.120;
    pose.offset[2] = 0.005;
    return pose;
}

/* Writes a surface in the view system with the pose of the view. The numbers
 * are those of the sensor; the pose is stored beside them, not applied. The
 * matrix is the region of a larger image with rows of `row` numbers. */
static x3pio_status save(const char *path, size_t width, size_t height,
                         const x3pio_transformation *pose, const double *z,
                         size_t row)
{
    x3pio_info info = x3pio_surface(width, height, STEP, STEP, X3PIO_DOUBLE);
    info.transformation = *pose;
    const x3pio_const_buffers from = {
        .z = {z, X3PIO_DOUBLE, {0, (ptrdiff_t)(row * sizeof *z)}}};
    x3pio_writer *writer = NULL;
    const char *message = NULL;
    x3pio_status status =
        x3pio_create_file(path, &info, NULL, &writer, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return status;
    }
    status = x3pio_write(writer, X3PIO_VIEW, &from, width * height);
    if (status == X3PIO_OK)
    {
        status = x3pio_finish(writer);
    }
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", x3pio_writer_message(writer));
    }
    x3pio_writer_close(writer);
    return status;
}

/* Where a point of a file lies on the part: a region of one point, read in the
 * global system. */
static x3pio_status print_on_part(const char *name, const char *path, size_t u,
                                  size_t v)
{
    double part[3];
    const x3pio_buffers into = {.x = {&part[0], X3PIO_DOUBLE, {0}},
                                .y = {&part[1], X3PIO_DOUBLE, {0}},
                                .z = {&part[2], X3PIO_DOUBLE, {0}}};
    const x3pio_region point = {{u, v, 0}, {1, 1, 1}};
    x3pio_reader *reader = NULL;
    const char *message = NULL;
    x3pio_status status = x3pio_open_file(path, NULL, &reader, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return status;
    }
    status = x3pio_read(reader, X3PIO_GLOBAL, &point, &into);
    if (status == X3PIO_OK)
    {
        printf("%-28s (%.6f, %.6f, %.6f) m\n", name, part[0], part[1], part[2]);
    }
    else
    {
        fprintf(stderr, "%s\n", x3pio_reader_message(reader));
    }
    x3pio_reader_close(reader);
    return status;
}

/* Points probed on the part, in part coordinates. The offset moves to their
 * centre, the file holds view coordinates around it, and the program reads part
 * coordinates again. */
static x3pio_status probed_points(const char *path)
{
    enum
    {
        POINTS = 4
    };
    static const double part[POINTS][3] = {{0.250, -0.120, 0.005},
                                           {0.262, -0.120, 0.005},
                                           {0.262, -0.108, 0.006},
                                           {0.250, -0.108, 0.006}};
    const ptrdiff_t stride = sizeof part[0];
    const x3pio_const_buffers from = {
        .x = {&part[0][0], X3PIO_DOUBLE, {stride}},
        .y = {&part[0][1], X3PIO_DOUBLE, {stride}},
        .z = {&part[0][2], X3PIO_DOUBLE, {stride}}};
    x3pio_info info = x3pio_point_cloud(POINTS, X3PIO_DOUBLE);
    x3pio_center(&info.transformation, &from, POINTS);

    x3pio_writer *writer = NULL;
    const char *message = NULL;
    x3pio_status status =
        x3pio_create_file(path, &info, NULL, &writer, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return status;
    }
    status = x3pio_write(writer, X3PIO_GLOBAL, &from, POINTS);
    if (status == X3PIO_OK)
    {
        status = x3pio_finish(writer);
    }
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", x3pio_writer_message(writer));
    }
    x3pio_writer_close(writer);
    if (status == X3PIO_OK)
    {
        status = print_on_part("third probed point:", path, 2, 0);
    }
    return status;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "coordinates.x3p";
    const char *cut_path = argc > 2 ? argv[2] : "coordinates_cut.x3p";
    const char *probed_path = argc > 3 ? argv[3] : "coordinates_probed.x3p";
    static double z[WIDTH * HEIGHT];
    for (size_t v = 0; v < HEIGHT; ++v)
    {
        for (size_t u = 0; u < WIDTH; ++u)
        {
            z[v * WIDTH + u] = 1e-7 * (double)(u % 8) + 1e-8 * (double)v;
        }
    }
    const x3pio_transformation pose = sensor_pose();
    x3pio_status status = save(path, WIDTH, HEIGHT, &pose, z, WIDTH);

    /* Evaluating happens in the view system, where the surface is a function
     * of x and y; no transformation takes part. Only the question where a point
     * is on the part uses the pose. */
    if (status == X3PIO_OK)
    {
        status = print_on_part("point (16, 8) on the part:", path, U0, V0);
    }

    /* Cutting a region: its first point becomes the origin of its view, so its
     * pose is the old one after a shift by the position of that point. */
    if (status == X3PIO_OK)
    {
        x3pio_transformation shift = x3pio_identity();
        shift.offset[0] = (double)U0 * STEP;
        shift.offset[1] = (double)V0 * STEP;
        const x3pio_transformation cut_pose = x3pio_compose(pose, shift);
        status = save(cut_path, CUT_WIDTH, CUT_HEIGHT, &cut_pose,
                      &z[V0 * WIDTH + U0], WIDTH);
    }
    if (status == X3PIO_OK)
    {
        status = print_on_part("point (0, 0) of the region:", cut_path, 0, 0);
    }
    if (status == X3PIO_OK)
    {
        status = probed_points(probed_path);
    }
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
