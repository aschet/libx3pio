#include <x3pio/x3pio.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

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
        fprintf(stderr, "%s: %s\n", argv[1], message);
        return EXIT_FAILURE;
    }

    /* The description is read when the file is opened, before any point. The
     * program learns the size from it and allocates the buffer itself. */
    const x3pio_info *info = x3pio_reader_info(reader);
    const size_t count = info->size[0] * info->size[1] * info->size[2];
    printf("%zu by %zu points in %zu layers, x step %g m, y step %g m\n",
           info->size[0], info->size[1], info->size[2], info->axes[0].increment,
           info->axes[1].increment);
    if (info->metadata != NULL)
    {
        printf("created by %s\n", info->metadata->creator);
    }

    double *z = malloc(count * sizeof *z);
    if (z == NULL)
    {
        x3pio_reader_close(reader);
        return EXIT_FAILURE;
    }
    const x3pio_buffers into = {.z = {z, X3PIO_DOUBLE, {0}}};
    status = x3pio_read(reader, X3PIO_VIEW, NULL, &into);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", x3pio_reader_message(reader));
    }
    else
    {
        /* A point that was not measured is NaN. */
        size_t measured = 0;
        double sum = 0.0;
        for (size_t i = 0; i < count; ++i)
        {
            if (!isnan(z[i]))
            {
                ++measured;
                sum += z[i];
            }
        }
        printf("%zu points measured, mean z %g m\n", measured,
               measured > 0 ? sum / (double)measured : 0.0);
    }
    free(z);
    x3pio_reader_close(reader);
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
