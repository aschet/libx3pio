#include <x3pio/x3pio.h>

#include <stdio.h>
#include <stdlib.h>

/* Creates a file in memory, for example to send it over a network, and reads it
 * back from memory. The writer holds the bytes until it is closed. */
int main(void)
{
    const x3pio_info info = x3pio_surface(4, 3, 1e-6, 1e-6, X3PIO_FLOAT);
    const double heights[12] = {1e-7, 2e-7, 3e-7, 4e-7, 5e-7,   6e-7,
                                7e-7, 8e-7, 9e-7, 1e-6, 1.1e-6, 1.2e-6};
    const x3pio_const_buffers from = {.z = {heights, X3PIO_DOUBLE, {0}}};
    x3pio_writer *writer = NULL;
    const char *message = NULL;
    x3pio_status status = x3pio_create_memory(&info, NULL, &writer, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return EXIT_FAILURE;
    }
    status = x3pio_write(writer, X3PIO_VIEW, &from, 12);
    if (status == X3PIO_OK)
    {
        status = x3pio_finish(writer);
    }
    const void *file = NULL;
    size_t size = 0;
    if (status == X3PIO_OK)
    {
        status = x3pio_memory(writer, &file, &size);
    }
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", x3pio_writer_message(writer));
        x3pio_writer_close(writer);
        return EXIT_FAILURE;
    }
    printf("the file has %zu bytes\n", size);

    /* The bytes are the program's to send, store or open. */
    x3pio_reader *reader = NULL;
    status = x3pio_open_memory(file, size, NULL, &reader, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        x3pio_writer_close(writer);
        return EXIT_FAILURE;
    }
    double back[12];
    const x3pio_buffers into = {.z = {back, X3PIO_DOUBLE, {0}}};
    status = x3pio_read(reader, X3PIO_VIEW, NULL, &into);
    if (status == X3PIO_OK)
    {
        printf("the last z is %g m\n", back[11]);
    }
    x3pio_reader_close(reader);
    x3pio_writer_close(writer);
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
