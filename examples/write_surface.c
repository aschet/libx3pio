#include <x3pio/x3pio.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define COLUMNS 256
#define ROWS 192

static float heights[ROWS * COLUMNS];

/* Generates a ripple of z coordinates in metres, with a region of points that
 * are not measured, which are NaN. */
static void generate_heights(void)
{
    for (size_t row = 0; row < ROWS; ++row)
    {
        const bool in_region = row > 100 && row < 110;
        const double row_factor = 2e-6 * sin(0.1 * (double)row);
        float *line = heights + row * COLUMNS;
        for (size_t column = 0; column < COLUMNS; ++column)
        {
            line[column] =
                in_region && column < 40
                    ? NAN
                    : (float)(row_factor * cos(0.07 * (double)column));
        }
    }
}

/* Writes a surface of 256 by 192 points 1 micrometre apart, whose z
 * coordinates are stored as `type`. The increment of an integer type is left to
 * the writer, which selects it from the z coordinates. */
static int write_surface(const char *path, x3pio_revision revision,
                         x3pio_type type)
{
    x3pio_info info = x3pio_surface(COLUMNS, ROWS, 1e-6, 1e-6, type);
    info.revision = revision;

    /* The metadata is optional. A file that has it needs the kind of the
     * probing system; without a date, the writer takes the time. The revision
     * of 2017 requires the date of a calibration. */
    x3pio_metadata metadata = {0};
    metadata.creator = "Jane Doe";
    metadata.model = "write_surface";
    metadata.probing = X3PIO_SOFTWARE;
    if (revision == X3PIO_2017)
    {
        metadata.calibration_date =
            (x3pio_time){.year = 2026, .month = 1, .day = 15, .hour = 9};
    }
    info.metadata = &metadata;

    /* The z coordinates in metres, floats that follow each other. A channel
     * that is not set, here x and y, is not bound: the grid gives them. */
    const x3pio_const_buffers from = {.z = {heights, X3PIO_FLOAT, {0}}};

    x3pio_writer *writer = NULL;
    const char *message = NULL;
    x3pio_status status =
        x3pio_create_file(path, &info, NULL, &writer, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return EXIT_FAILURE;
    }
    status = x3pio_write(writer, X3PIO_VIEW, &from, (size_t)ROWS * COLUMNS);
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

int main(int argc, char **argv)
{
    const char *prefix = argc > 1 ? argv[1] : "surface";
    generate_heights();
    char path[512];
    int failed = 0;
    snprintf(path, sizeof path, "%s_float.x3p", prefix);
    failed |= write_surface(path, X3PIO_AMD1, X3PIO_FLOAT);
    snprintf(path, sizeof path, "%s_int16.x3p", prefix);
    failed |= write_surface(path, X3PIO_AMD1, X3PIO_INT16);
    snprintf(path, sizeof path, "%s_2017.x3p", prefix);
    failed |= write_surface(path, X3PIO_2017, X3PIO_INT32);
    return failed;
}
