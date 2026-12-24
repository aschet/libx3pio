#include <x3pio/x3pio.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A vendor puts files of its own in the container, for example the settings of
 * the instrument. A file has an identifier, a URI of the vendor with a path,
 * whatever the revision of the standard: in Amd 1 the identifier also names the
 * file in the container, and in ISO 25178-72:2017 the vendor is the one
 * identifier of the extension and the path is the name of the file. A reader
 * reads only the file that it is asked for. */
int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "vendor.x3p";
    static const char settings[] = "exposure=12ms\nobjective=50x\n";
    static const char id[] = "http://www.example.com/settings.ini";
    const x3pio_info info = x3pio_surface(4, 3, 1e-6, 1e-6, X3PIO_FLOAT);
    const double heights[12] = {0};
    const x3pio_const_buffers from = {.z = {heights, X3PIO_DOUBLE, {0}}};

    x3pio_writer *writer = NULL;
    const char *message = NULL;
    x3pio_status status =
        x3pio_create_file(path, &info, NULL, &writer, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return EXIT_FAILURE;
    }
    status = x3pio_vendor_add(writer, id, settings, strlen(settings));
    if (status == X3PIO_OK)
    {
        status = x3pio_write(writer, X3PIO_VIEW, &from, 12);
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

    x3pio_reader *reader = NULL;
    status = x3pio_open_file(path, NULL, &reader, &message);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", message);
        return EXIT_FAILURE;
    }
    for (size_t i = 0; i < x3pio_vendor_count(reader); ++i)
    {
        printf("%s\n", x3pio_vendor_id(reader, i));
    }
    {
        /* The size first, then the bytes. */
        size_t size = 0;
        (void)x3pio_vendor_read(reader, id, NULL, 0, &size);
        char *content = malloc(size + 1);
        status = content != NULL
                     ? x3pio_vendor_read(reader, id, content, size, &size)
                     : X3PIO_ERR_MEMORY;
        if (status == X3PIO_OK)
        {
            content[size] = '\0';
            printf("%s", content);
        }
        free(content);
    }
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", x3pio_reader_message(reader));
    }
    x3pio_reader_close(reader);
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
