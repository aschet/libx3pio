#include <x3pio/x3pio.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* Reads a file from standard input, for example from a pipe:
 *
 *     cat surface.x3p | read_stream
 *
 * A zip file lists its members at its end, so a reader needs the whole file
 * before it can read any of it. The program collects the bytes in a buffer
 * first, and opens that. The points are then read row by row, so the program
 * needs the memory of the zip file and of one row of z coordinates. */
static unsigned char *read_all(FILE *input, size_t *size)
{
    size_t capacity = 65536;
    size_t used = 0;
    unsigned char *bytes = malloc(capacity);
    while (bytes != NULL)
    {
        if (used == capacity)
        {
            capacity *= 2;
            unsigned char *grown = realloc(bytes, capacity);
            if (grown == NULL)
            {
                free(bytes);
                return NULL;
            }
            bytes = grown;
        }
        const size_t got = fread(bytes + used, 1, capacity - used, input);
        if (got == 0)
        {
            break;
        }
        used += got;
    }
    *size = used;
    return bytes;
}

int main(void)
{
    size_t size = 0;
    unsigned char *file = read_all(stdin, &size);
    if (file == NULL)
    {
        return EXIT_FAILURE;
    }
    x3pio_reader *reader = NULL;
    const char *message = NULL;
    x3pio_status status =
        x3pio_open_memory(file, size, NULL, &reader, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        free(file);
        return EXIT_FAILURE;
    }
    double lowest = INFINITY;
    double highest = -INFINITY;
    const x3pio_info *info = x3pio_reader_info(reader);
    double *z = malloc(info->size[0] * sizeof *z);
    status = z != NULL ? X3PIO_OK : X3PIO_ERR_MEMORY;
    if (status == X3PIO_OK)
    {
        const x3pio_buffers into = {.z = {z, X3PIO_DOUBLE, {0}}};
        /* A row of the matrix; a point cloud is one row. */
        x3pio_region row = {{0, 0, 0}, {info->size[0], 1, 1}};
        for (size_t w = 0; w < info->size[2] && status == X3PIO_OK; ++w)
        {
            for (size_t v = 0; v < info->size[1] && status == X3PIO_OK; ++v)
            {
                row.first[1] = v;
                row.first[2] = w;
                status = x3pio_read(reader, X3PIO_VIEW, &row, &into);
                for (size_t i = 0; status == X3PIO_OK && i < row.count[0]; ++i)
                {
                    if (!isnan(z[i]))
                    {
                        lowest = fmin(lowest, z[i]);
                        highest = fmax(highest, z[i]);
                    }
                }
            }
        }
    }
    if (status == X3PIO_OK)
    {
        printf("z from %g m to %g m\n", lowest, highest);
    }
    else
    {
        fprintf(stderr, "%s\n", x3pio_reader_message(reader));
    }
    free(z);
    x3pio_reader_close(reader);
    free(file);
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
