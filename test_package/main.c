/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* Writes a file with the installed library and reads it back. */

#include <x3pio/x3pio.h>

#include <stdio.h>

enum
{
    COLUMNS = 4,
    ROWS = 3
};

static int check(x3pio_status status, const char *what)
{
    if (status != X3PIO_OK)
    {
        fprintf(stderr, "%s: %s\n", what, x3pio_status_string(status));
        return 1;
    }
    return 0;
}

int main(void)
{
    static const char path[] = "test_package.x3p";
    float heights[ROWS * COLUMNS];
    float read[ROWS * COLUMNS] = {0};
    for (size_t i = 0; i < (size_t)ROWS * COLUMNS; ++i)
    {
        heights[i] = (float)i * 1.0e-6F;
    }

    const x3pio_info info =
        x3pio_surface(COLUMNS, ROWS, 1.0e-6, 1.0e-6, X3PIO_FLOAT);
    const x3pio_const_buffers from = {.z = {heights, X3PIO_FLOAT, {0}}};
    x3pio_writer *writer = NULL;
    int failed =
        check(x3pio_create_file(path, &info, NULL, &writer, NULL), "create");
    if (!failed)
    {
        failed |= check(
            x3pio_write(writer, X3PIO_VIEW, &from, (size_t)ROWS * COLUMNS),
            "write");
        failed |= check(x3pio_finish(writer), "finish");
    }
    x3pio_writer_close(writer);

    const x3pio_buffers into = {.z = {read, X3PIO_FLOAT, {0}}};
    x3pio_reader *reader = NULL;
    const int unopened =
        check(x3pio_open_file(path, NULL, &reader, NULL), "open");
    failed |= unopened;
    if (!unopened)
    {
        failed |= check(x3pio_read(reader, X3PIO_VIEW, NULL, &into), "read");
    }
    x3pio_reader_close(reader);
    remove(path);

    for (size_t i = 0; i < (size_t)ROWS * COLUMNS; ++i)
    {
        failed |= heights[i] != read[i];
    }
    printf("libx3pio %s: %s\n", x3pio_version(), failed ? "failed" : "ok");
    return failed;
}
