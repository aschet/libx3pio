/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Opening and creating of files by wide-character path on Windows.
 *
 * The path of a file is UTF-8 in the library, and minizip-ng converts it to the
 * wide characters of the functions of Windows. The functions here convert the
 * other way, from UTF-16, and call those that take a path in UTF-8. A path with
 * a surrogate that has no partner is no text in UTF-8, so it is refused.
 */

#include "allocate.h"
#include "common.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <limits.h>

/* The UTF-8 of a path of wide characters. */
static x3pio_status utf8_of(const wchar_t *path, const char **message,
                            char **utf8)
{
    *utf8 = NULL;
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path,
                                         -1, NULL, 0, NULL, NULL);
    if (size <= 0)
    {
        return x3pio_fail(message, X3PIO_ERR_ARGUMENT,
                          "The path is not valid UTF-16");
    }
    char *out = x3pio_allocate((size_t)size);
    if (out == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, path, -1, out, size,
                            NULL, NULL)
        != size)
    {
        free(out);
        return x3pio_fail(message, X3PIO_ERR_ARGUMENT,
                          "The path is not valid UTF-16");
    }
    *utf8 = out;
    return X3PIO_OK;
}

x3pio_status x3pio_open_wfile(const wchar_t *path,
                              const x3pio_read_options *options,
                              x3pio_reader **reader, const char **message)
{
    char *utf8 = NULL;
    if (message != NULL)
    {
        *message = "";
    }
    if (reader != NULL)
    {
        *reader = NULL;
    }
    if (path == NULL || reader == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_ARGUMENT, "A pointer is null");
    }
    x3pio_status status = utf8_of(path, message, &utf8);
    if (status != X3PIO_OK)
    {
        return status;
    }
    /* The reader keeps a copy of the path. */
    status = x3pio_open_file(utf8, options, reader, message);
    free(utf8);
    return status;
}

x3pio_status x3pio_create_wfile(const wchar_t *path, const x3pio_info *info,
                                const x3pio_write_options *options,
                                x3pio_writer **writer, const char **message)
{
    char *utf8 = NULL;
    if (message != NULL)
    {
        *message = "";
    }
    if (writer != NULL)
    {
        *writer = NULL;
    }
    if (path == NULL || writer == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_ARGUMENT, "A pointer is null");
    }
    x3pio_status status = utf8_of(path, message, &utf8);
    if (status != X3PIO_OK)
    {
        return status;
    }
    /* The file is open when the call returns. */
    status = x3pio_create_file(utf8, info, options, writer, message);
    free(utf8);
    return status;
}
