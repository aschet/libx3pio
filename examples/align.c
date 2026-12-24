#include <x3pio/x3pio.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define CHUNK 4096

/* Moves the points of a file in the global coordinate system, as an alignment
 * to a model does, and leaves the stored numbers alone: the points are copied
 * as the file has them, so nothing is converted or rounded again. The
 * transformation of the new file is the old one with the correction applied
 * after it. The correction is a turn about z by an angle in degrees and a
 * shift in millimetres. The files of vendors are not copied. */
int main(int argc, char **argv)
{
    if (argc != 7)
    {
        fprintf(stderr,
                "usage: %s in.x3p out.x3p angle_deg dx_mm dy_mm dz_mm\n",
                argv[0]);
        return EXIT_FAILURE;
    }
    double numbers[4];
    for (size_t k = 0; k < 4; ++k)
    {
        char *end = NULL;
        numbers[k] = strtod(argv[3 + k], &end);
        if (end == argv[3 + k] || *end != '\0')
        {
            fprintf(stderr, "%s is not a number\n", argv[3 + k]);
            return EXIT_FAILURE;
        }
    }
    x3pio_transformation correction;
    const double z_axis[3] = {0.0, 0.0, 1.0};
    x3pio_from_axis_angle(z_axis, numbers[0] * acos(-1.0) / 180.0, &correction);
    for (size_t k = 0; k < 3; ++k)
    {
        correction.offset[k] = 1e-3 * numbers[1 + k];
    }

    x3pio_reader *reader = NULL;
    const char *message = NULL;
    x3pio_status status = x3pio_open_file(argv[1], NULL, &reader, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return EXIT_FAILURE;
    }
    const x3pio_info *info = x3pio_reader_info(reader);

    /* The new description is a copy with the moved transformation. */
    x3pio_info moved = *info;
    moved.transformation = x3pio_compose(correction, info->transformation);

    /* A file stores the values of its absolute axes: x, y and z for a cloud or
     * absolute x and y axes, z for incremental ones. A buffer has the type of
     * the axis and a place for every point of a part. The mask of the points
     * that were measured travels with the numbers. */
    static unsigned char mask[CHUNK];
    static double values[3][CHUNK];
    x3pio_buffers into = {.valid = {mask, X3PIO_UINT8, {0}}};
    x3pio_const_buffers from = {.valid = {mask, X3PIO_UINT8, {0}}};
    x3pio_channel *to[3] = {&into.x, &into.y, &into.z};
    x3pio_const_channel *source[3] = {&from.x, &from.y, &from.z};
    for (size_t k = 0; k < 3; ++k)
    {
        if (!info->axes[k].incremental)
        {
            *to[k] = (x3pio_channel){values[k], info->axes[k].type, {0}};
            *source[k] =
                (x3pio_const_channel){values[k], info->axes[k].type, {0}};
        }
    }

    x3pio_writer *writer = NULL;
    status = x3pio_create_file(argv[2], &moved, NULL, &writer, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        x3pio_reader_close(reader);
        return EXIT_FAILURE;
    }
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
                info->size[0] - u < CHUNK ? info->size[0] - u : CHUNK;
            status = x3pio_read(reader, X3PIO_STORED, &region, &into);
            if (status == X3PIO_OK)
            {
                status =
                    x3pio_write(writer, X3PIO_STORED, &from, region.count[0]);
            }
        }
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_finish(writer);
    }
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s %s\n", x3pio_reader_message(reader),
                x3pio_writer_message(writer));
    }
    x3pio_writer_close(writer);
    x3pio_reader_close(reader);
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
