#include <x3pio/x3pio.h>

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

/* The points of the application, with other members around the coordinates. */
typedef struct point
{
    float x;
    float y;
    float z;
    unsigned char intensity;
} point;

/* Writes a cloud of 1000 points that lie on a spiral. */
static int write_cloud(const char *path)
{
    enum
    {
        COUNT = 1000
    };
    static point points[COUNT];
    for (size_t i = 0; i < COUNT; ++i)
    {
        const double angle = 0.05 * (double)i;
        points[i] =
            (point){(float)(1e-3 * cos(angle) * (1.0 + 0.002 * (double)i)),
                    (float)(1e-3 * sin(angle) * (1.0 + 0.002 * (double)i)),
                    (float)(1e-6 * (double)i), (unsigned char)(i & 0xFF)};
    }
    const x3pio_info info = x3pio_point_cloud(COUNT, X3PIO_FLOAT);
    /* The coordinates are members of the structure: the stride along u is the
     * size of the structure. A list of points is written in any number of
     * parts. */
    const ptrdiff_t stride = sizeof(point);
    const x3pio_const_buffers from = {
        .x = {&points[0].x, X3PIO_FLOAT, {stride}},
        .y = {&points[0].y, X3PIO_FLOAT, {stride}},
        .z = {&points[0].z, X3PIO_FLOAT, {stride}}};
    x3pio_writer *writer = NULL;
    const char *message = NULL;
    x3pio_status status =
        x3pio_create_file(path, &info, NULL, &writer, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return EXIT_FAILURE;
    }
    status = x3pio_write(writer, X3PIO_VIEW, &from, COUNT);
    if (status == X3PIO_OK)
    {
        status = x3pio_finish(writer);
    }
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", x3pio_writer_message(writer));
    }
    x3pio_writer_close(writer);
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}

/* Reads the points of any file, whether it holds a cloud, a profile or a
 * surface: the program does not need to know. A grid has no stored x and y, and
 * the reader gives them from the place of the point. The points come in pieces
 * that fit an array of the program, so a cloud of any size needs the memory of
 * one piece. */
static int read_points(const char *path)
{
    enum
    {
        PIECE = 256
    };
    point piece[PIECE];
    const ptrdiff_t stride = sizeof(point);
    const x3pio_buffers into = {.x = {&piece[0].x, X3PIO_FLOAT, {stride}},
                                .y = {&piece[0].y, X3PIO_FLOAT, {stride}},
                                .z = {&piece[0].z, X3PIO_FLOAT, {stride}}};
    size_t count = 0;
    size_t measured = 0;
    point last = {0, 0, 0, 0};
    x3pio_reader *reader = NULL;
    const char *message = NULL;
    x3pio_status status = x3pio_open_file(path, NULL, &reader, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return EXIT_FAILURE;
    }
    const x3pio_info *info = x3pio_reader_info(reader);
    /* A part of a row of the matrix; a point cloud is one row. */
    x3pio_region region = {{0, 0, 0}, {0, 1, 1}};
    for (size_t row = 0;
         status == X3PIO_OK && row < info->size[1] * info->size[2]; ++row)
    {
        region.first[1] = row % info->size[1];
        region.first[2] = row / info->size[1];
        for (size_t u = 0; status == X3PIO_OK && u < info->size[0];
             u += region.count[0])
        {
            region.first[0] = u;
            region.count[0] =
                info->size[0] - u < PIECE ? info->size[0] - u : PIECE;
            status = x3pio_read(reader, X3PIO_VIEW, &region, &into);
            for (size_t i = 0; status == X3PIO_OK && i < region.count[0]; ++i)
            {
                measured += isnan(piece[i].z) ? 0U : 1U;
                last = piece[i];
            }
            count += region.count[0];
        }
    }
    if (status == X3PIO_OK)
    {
        printf("%zu points, %zu measured; the last one is (%g, %g, %g) m\n",
               count, measured, (double)last.x, (double)last.y, (double)last.z);
    }
    else
    {
        fprintf(stderr, "%s\n", x3pio_reader_message(reader));
    }
    x3pio_reader_close(reader);
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "cloud.x3p";
    return write_cloud(path) | read_points(path);
}
