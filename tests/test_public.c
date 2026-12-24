/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* The public interface only, through the library that is installed: no header
 * and no function of the implementation. A program that uses the library like
 * this does not need the headers of the libraries that the implementation uses.
 */

#include <x3pio/x3pio.h>

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;

static void expect(bool condition, const char *what)
{
    if (!condition)
    {
        fprintf(stderr, "failed: %s\n", what);
        ++failures;
    }
}

int main(void)
{
    expect(strcmp(x3pio_version(), X3PIO_VERSION_STRING) == 0,
           "the header and the library agree on the version");
    expect(strcmp(x3pio_status_string(X3PIO_OK), "no error") == 0, "status");

    /* Write a file of integers with a mask, and read it back. */
    static const char path[] = "test_public.x3p";
    x3pio_info info = x3pio_surface(4, 3, 1e-6, 1e-6, X3PIO_INT16);
    x3pio_metadata metadata = {0};
    metadata.probing = X3PIO_SOFTWARE;
    metadata.model = "test_public";
    info.metadata = &metadata;
    double heights[12];
    for (size_t i = 0; i < 12; ++i)
    {
        heights[i] = 1e-7 * (double)i;
    }
    heights[5] = NAN;
    const x3pio_const_buffers from = {.z = {heights, X3PIO_DOUBLE, {0}}};
    x3pio_writer *writer = NULL;
    expect(x3pio_create_file(path, &info, NULL, &writer, NULL) == X3PIO_OK,
           "create");
    expect(x3pio_write(writer, X3PIO_VIEW, &from, 12) == X3PIO_OK, "write");
    expect(x3pio_finish(writer) == X3PIO_OK, "finish");
    x3pio_writer_close(writer);

    x3pio_reader *reader = NULL;
    expect(x3pio_open_file(path, NULL, &reader, NULL) == X3PIO_OK, "open");
    const x3pio_info *read = x3pio_reader_info(reader);
    expect(read != NULL && read->size[0] == 4 && read->size[1] == 3,
           "the size");
    int16_t counts[12];
    unsigned char mask[12];
    const x3pio_buffers stored = {.z = {counts, X3PIO_INT16, {0}},
                                  .valid = {mask, X3PIO_UINT8, {0}}};
    expect(x3pio_read(reader, X3PIO_STORED, NULL, &stored) == X3PIO_OK, "read");
    expect(mask[5] == 0 && mask[4] == 1, "the mask");
    double metres[12];
    const x3pio_const_buffers source = {.z = {counts, X3PIO_INT16, {0}},
                                        .valid = {mask, X3PIO_UINT8, {0}}};
    const x3pio_buffers target = {.z = {metres, X3PIO_DOUBLE, {0}}};
    expect(read != NULL
               && x3pio_convert(read, NULL, X3PIO_STORED, &source, X3PIO_VIEW,
                                &target)
                      == X3PIO_OK,
           "convert");
    expect(fabs(metres[11] - heights[11]) < 1e-9, "the heights");
    expect(isnan(metres[5]), "the point that was not measured");
    x3pio_reader_close(reader);
    remove(path);

    if (failures == 0)
    {
        printf("libx3pio %s: ok\n", x3pio_version());
    }
    return failures == 0 ? 0 : 1;
}
