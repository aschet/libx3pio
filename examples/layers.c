#include <x3pio/x3pio.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define LAYERS 3
#define COLUMNS 64
#define ROWS 48

/* A file can hold several layers of a surface. The layer, w, is the slowest
 * index of the points, so the layers follow each other in the file. A layer is
 * written by as many points as it has, and each call can name another array:
 * the images of an application are separate arrays. A region reads any layer
 * alone. */
int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "layers.x3p";
    static float images[LAYERS][ROWS * COLUMNS];
    for (size_t l = 0; l < LAYERS; ++l)
    {
        for (size_t i = 0; i < (size_t)ROWS * COLUMNS; ++i)
        {
            images[l][i] =
                (float)(1e-6 * (double)(l + 1) * sin(0.01 * (double)i));
        }
    }

    x3pio_info info = x3pio_surface(COLUMNS, ROWS, 1e-6, 1e-6, X3PIO_FLOAT);
    info.size[2] = LAYERS;
    x3pio_writer *writer = NULL;
    const char *message = NULL;
    x3pio_status status =
        x3pio_create_file(path, &info, NULL, &writer, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return EXIT_FAILURE;
    }
    for (size_t l = 0; status == X3PIO_OK && l < LAYERS; ++l)
    {
        const x3pio_const_buffers from = {.z = {images[l], X3PIO_FLOAT, {0}}};
        status = x3pio_write(writer, X3PIO_VIEW, &from, (size_t)ROWS * COLUMNS);
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_finish(writer);
    }
    x3pio_writer_close(writer);
    if (status != X3PIO_OK)
    {
        return EXIT_FAILURE;
    }

    /* The last layer alone. */
    static float back[ROWS * COLUMNS];
    x3pio_reader *reader = NULL;
    status = x3pio_open_file(path, NULL, &reader, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return EXIT_FAILURE;
    }
    {
        const x3pio_region last = {{0, 0, LAYERS - 1}, {COLUMNS, ROWS, 1}};
        const x3pio_buffers into = {.z = {back, X3PIO_FLOAT, {0}}};
        status = x3pio_read(reader, X3PIO_VIEW, &last, &into);
    }
    if (status == X3PIO_OK)
    {
        printf("the last layer: z %g m at (1, 0)\n", (double)back[1]);
    }
    else
    {
        fprintf(stderr, "%s\n", x3pio_reader_message(reader));
    }
    x3pio_reader_close(reader);
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
