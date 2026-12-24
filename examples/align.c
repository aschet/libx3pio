#include <x3pio/file.h>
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
    x3pio_transformation_from_axis_angle(z_axis, numbers[0],
                                         X3PIO_ANGLE_DEGREES, &correction);
    for (size_t k = 0; k < 3; ++k)
    {
        correction.offset[k] = 1e-3 * numbers[1 + k];
    }

    x3pio_reader *reader = NULL;
    x3pio_reader_create(&reader);
    x3pio_status status = x3pio_open_file(reader, argv[1]);
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s\n", x3pio_reader_error_message(reader));
        x3pio_reader_free(reader);
        return EXIT_FAILURE;
    }
    const x3pio_document *document = x3pio_reader_document(reader);

    /* The new document is a copy with the moved transformation. */
    x3pio_document *moved = NULL;
    x3pio_document_create(&moved);
    x3pio_document_copy(moved, document);
    status = x3pio_document_transform(moved, &correction);

    /* A file stores the values of its absolute axes: x, y and z for a cloud or
     * absolute x and y axes, z for incremental ones. A buffer has the type of
     * the axis and a place for every point of a part. */
    unsigned char *values[3] = {NULL, NULL, NULL};
    x3pio_layout layouts[3];
    for (size_t k = 0; k < 3; ++k)
    {
        const x3pio_axis axis =
            x3pio_document_axis(document, (x3pio_coordinate)k);
        if (axis.type == X3PIO_AXIS_ABSOLUTE)
        {
            layouts[k] = *x3pio_layout_packed(axis.data_type);
            values[k] = malloc(CHUNK * x3pio_type_size(axis.data_type));
        }
    }
    unsigned char *mask = malloc(CHUNK);

    x3pio_writer *writer = NULL;
    x3pio_writer_create(&writer);
    if (status == X3PIO_OK)
    {
        status = x3pio_create_file(writer, argv[2], moved);
    }
    const size_t total = x3pio_document_point_count(document);
    for (size_t done = 0; status == X3PIO_OK && done < total; done += CHUNK)
    {
        const size_t n = total - done < CHUNK ? total - done : CHUNK;
        x3pio_fields into;
        x3pio_fields_init(&into);
        x3pio_field *to[3] = {&into.x, &into.y, &into.z};
        x3pio_const_fields from;
        x3pio_const_fields_init(&from);
        x3pio_const_field *source[3] = {&from.x, &from.y, &from.z};
        for (size_t k = 0; k < 3; ++k)
        {
            if (values[k] != NULL)
            {
                *to[k] = (x3pio_field){values[k], layouts[k]};
                *source[k] = (x3pio_const_field){values[k], layouts[k]};
            }
        }
        /* The mask of the points that were measured travels with the numbers.
         */
        into.valid =
            (x3pio_field){mask, *x3pio_layout_packed(X3PIO_TYPE_UINT8)};
        from.valid =
            (x3pio_const_field){mask, *x3pio_layout_packed(X3PIO_TYPE_UINT8)};
        status = x3pio_read_data(reader, &into, n);
        if (status == X3PIO_OK)
        {
            status = x3pio_write_data(writer, &from, n);
        }
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_end_file(writer);
    }
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s %s\n", x3pio_reader_error_message(reader),
                x3pio_writer_error_message(writer));
    }
    for (size_t k = 0; k < 3; ++k)
    {
        free(values[k]);
    }
    free(mask);
    x3pio_writer_free(writer);
    x3pio_document_free(moved);
    x3pio_reader_free(reader);
    return status == X3PIO_OK ? EXIT_SUCCESS : EXIT_FAILURE;
}
