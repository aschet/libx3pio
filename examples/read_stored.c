#include <x3pio/x3pio.h>

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* Reads the numbers of a file of int16_t as they are stored, with the mask of
 * the points that were measured, and converts the first ones to metres. The
 * file must store its z coordinates in int16_t. */
int main(int argc, char **argv)
{
    if (argc != 2)
    {
        fprintf(stderr, "usage: %s file.x3p\n", argv[0]);
        return EXIT_FAILURE;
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
    if (info->axes[2].type != X3PIO_INT16)
    {
        fprintf(stderr, "the file does not store int16_t\n");
        x3pio_reader_close(reader);
        return EXIT_FAILURE;
    }
    const size_t count = info->size[0] * info->size[1] * info->size[2];
    int16_t *counts = malloc(count * sizeof *counts);
    unsigned char *mask = malloc(count);
    if (counts == NULL || mask == NULL)
    {
        status = X3PIO_ERR_MEMORY;
    }
    if (status == X3PIO_OK)
    {
        const x3pio_buffers into = {.z = {counts, X3PIO_INT16, {0}},
                                    .valid = {mask, X3PIO_UINT8, {0}}};
        status = x3pio_read(reader, X3PIO_STORED, NULL, &into);
    }
    if (status == X3PIO_OK)
    {
        size_t measured = 0;
        for (size_t i = 0; i < count; ++i)
        {
            measured += mask[i];
        }
        printf("%zu of %zu points measured, a count is %g m\n", measured, count,
               info->axes[2].increment);

        /* The conversion needs the description and the mask, and no reader.
         * The region says which points the buffers hold; here the first ones of
         * the middle row. A point that was not measured becomes NaN. */
        const size_t shown = info->size[0] < 8 ? info->size[0] : 8;
        const x3pio_region part = {{0, info->size[1] / 2, 0}, {shown, 1, 1}};
        const size_t start = part.first[1] * info->size[0];
        double metres[8];
        const x3pio_const_buffers stored = {
            .z = {counts + start, X3PIO_INT16, {0}},
            .valid = {mask + start, X3PIO_UINT8, {0}}};
        const x3pio_buffers view = {.z = {metres, X3PIO_DOUBLE, {0}}};
        status = x3pio_convert(info, &part, X3PIO_STORED, &stored, X3PIO_VIEW,
                               &view);
        for (size_t i = 0; status == X3PIO_OK && i < shown; ++i)
        {
            if (isnan(metres[i]))
            {
                printf(" -");
            }
            else
            {
                printf(" %g", metres[i]);
            }
        }
        printf("\n");
    }
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", x3pio_status_string(status));
    }
    free(counts);
    free(mask);
    x3pio_reader_close(reader);
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
