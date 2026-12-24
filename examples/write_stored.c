#include <x3pio/x3pio.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define COLUMNS 200
#define ROWS 100

/* The image of a sensor in counts of int16_t, 1000 counts being 2.5
 * micrometres. It is written as it is, without a number in floating point in
 * the memory of the program. Integers have no value for a point that was not
 * measured, so the program passes a mask: a byte for each point, 1 for a point
 * that was measured and 0 for one that was not. */
static int16_t counts[ROWS * COLUMNS];
static unsigned char mask[ROWS * COLUMNS];

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "counts.x3p";
    for (size_t row = 0; row < ROWS; ++row)
    {
        for (size_t column = 0; column < COLUMNS; ++column)
        {
            const size_t at = row * COLUMNS + column;
            counts[at] = (int16_t)((int)row * 7 - (int)column * 3);
            /* The sensor delivers no value in a corner. */
            mask[at] = (unsigned char)(row < 30 && column < 30 ? 0 : 1);
        }
    }

    x3pio_info info = x3pio_surface(COLUMNS, ROWS, 1e-6, 1e-6, X3PIO_INT16);
    /* One count is 2.5 nanometres. */
    info.axes[2].increment = 2.5e-9;

    x3pio_writer *writer = NULL;
    const char *message = NULL;
    x3pio_status status =
        x3pio_create_file(path, &info, NULL, &writer, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return EXIT_FAILURE;
    }
    /* Stored numbers have the type in which the file stores the axis. */
    const x3pio_const_buffers from = {.z = {counts, X3PIO_INT16, {0}},
                                      .valid = {mask, X3PIO_UINT8, {0}}};
    status = x3pio_write(writer, X3PIO_STORED, &from, (size_t)ROWS * COLUMNS);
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
