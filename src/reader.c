/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Life of a reader: opening, checking and closing.
 */

#include "reader.h"
#include "allocate.h"
#include "text.h"

/* A reader that has no file. Null if there is no memory. */
static x3pio_reader *reader_new(void)
{
    x3pio_reader *reader = x3pio_allocate(sizeof *reader);
    if (reader != NULL)
    {
        *reader = (x3pio_reader){.message = "", .chunk = X3PIO_BLOCK};
        x3pio_description_init(&reader->description);
    }
    return reader;
}

void x3pio_reader_close(x3pio_reader *reader)
{
    if (reader == NULL)
    {
        return;
    }
    x3pio_reader_rewind(reader);
    for (size_t i = 0; i < reader->vendor_count; ++i)
    {
        free(reader->vendors[i].id);
        free(reader->vendors[i].member);
    }
    free(reader->vendors);
    x3pio_member_index_free(&reader->index);
    x3pio_description_free(&reader->description);
    free(reader->path);
    free(reader->point_name);
    free(reader->valid_bits);
    free(reader->bytes);
    free(reader->mask);
    free(reader->flags);
    for (size_t k = 0; k < 3; ++k)
    {
        free(reader->values[k]);
    }
    free(reader);
}

const x3pio_info *x3pio_reader_info(const x3pio_reader *reader)
{
    return reader != NULL ? &reader->description.info : NULL;
}

const char *x3pio_reader_message(const x3pio_reader *reader)
{
    return reader != NULL ? reader->message : "";
}

/* Opens the zip file that the source names. */
static x3pio_status open_source(x3pio_reader *reader)
{
    char **names = NULL;
    size_t name_count = 0;
    x3pio_status status =
        x3pio_zip_names(&reader->source, &names, &name_count, &reader->message);
    if (status != X3PIO_OK)
    {
        return status;
    }
    status = x3pio_member_index_build(&reader->index, names, name_count,
                                      &reader->message);
    x3pio_zip_names_free(names, name_count);
    if (status == X3PIO_ERR_MEMORY)
    {
        return x3pio_fail(&reader->message, status, "Out of memory");
    }
    if (status != X3PIO_OK)
    {
        return status;
    }
    status = x3pio_reader_load_document(reader);
    if (status != X3PIO_OK)
    {
        return status;
    }
    if (reader->description.binary)
    {
        status = x3pio_reader_open_binary_files(reader);
        if (status != X3PIO_OK)
        {
            return status;
        }
    }
    return x3pio_reader_find_vendor_files(reader);
}

/* Allocates the room for the points, so that reading allocates little. */
static x3pio_status allocate_room(x3pio_reader *reader)
{
    const size_t n = reader->chunk;
    const size_t record = x3pio_info_record_size(&reader->description.info);
    reader->bytes = x3pio_allocate_array(n, record);
    reader->mask = x3pio_allocate_array(n, sizeof(double));
    reader->flags = x3pio_allocate(n);
    bool ok =
        reader->bytes != NULL && reader->mask != NULL && reader->flags != NULL;
    for (size_t k = 0; k < 3; ++k)
    {
        reader->values[k] = x3pio_allocate_array(n, sizeof(double));
        ok = ok && reader->values[k] != NULL;
    }
    return ok ? X3PIO_OK
              : x3pio_fail(&reader->message, X3PIO_ERR_MEMORY, "Out of memory");
}

/* Starts a call that gives out a reader: no reader and no text yet. */
static x3pio_status begin(x3pio_reader **reader, const char **message)
{
    if (message != NULL)
    {
        *message = "";
    }
    if (reader == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_ARGUMENT, "A pointer is null");
    }
    *reader = NULL;
    return X3PIO_OK;
}

/*
 * Opens what the source of a new reader names. The reader is given out if that
 * succeeds and closed otherwise.
 */
static x3pio_status open_reader(x3pio_reader *opening,
                                const x3pio_read_options *options,
                                x3pio_reader **reader, const char **message)
{
    opening->ignore_checksum = options != NULL && options->ignore_checksum;
    x3pio_status status = open_source(opening);
    if (status == X3PIO_OK)
    {
        status = allocate_room(opening);
    }
    if (status == X3PIO_OK && opening->open_checksum != NULL
        && !opening->ignore_checksum)
    {
        status = x3pio_fail(&opening->message, X3PIO_ERR_CHECKSUM,
                            opening->open_checksum);
    }
    if (status != X3PIO_OK)
    {
        (void)x3pio_fail(message, status, opening->message);
        x3pio_reader_close(opening);
        return status;
    }
    opening->message = "";
    *reader = opening;
    return X3PIO_OK;
}

x3pio_status x3pio_open_memory(const void *data, size_t size,
                               const x3pio_read_options *options,
                               x3pio_reader **reader, const char **message)
{
    x3pio_status status = begin(reader, message);
    if (status != X3PIO_OK)
    {
        return status;
    }
    if (data == NULL && size != 0)
    {
        return x3pio_fail(message, X3PIO_ERR_ARGUMENT, "A pointer is null");
    }
    x3pio_reader *opening = reader_new();
    if (opening == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    opening->source = (x3pio_zip_source){NULL, data, size};
    return open_reader(opening, options, reader, message);
}

x3pio_status x3pio_open_file(const char *path,
                             const x3pio_read_options *options,
                             x3pio_reader **reader, const char **message)
{
    x3pio_status status = begin(reader, message);
    if (status != X3PIO_OK)
    {
        return status;
    }
    if (path == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_ARGUMENT, "A pointer is null");
    }
    x3pio_reader *opening = reader_new();
    if (opening == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    opening->path = x3pio_strdup(path);
    if (opening->path == NULL)
    {
        x3pio_reader_close(opening);
        return x3pio_fail(message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    opening->source = (x3pio_zip_source){opening->path, NULL, 0};
    return open_reader(opening, options, reader, message);
}

x3pio_status x3pio_reader_drain(x3pio_reader *reader, const char *stored,
                                x3pio_md5 *hash)
{
    x3pio_zip_entry *entry = NULL;
    x3pio_status status =
        x3pio_zip_entry_open(&reader->source, stored, &entry, &reader->message);
    unsigned char buffer[4096];
    size_t got = 1;
    while (status == X3PIO_OK && got != 0)
    {
        status = x3pio_zip_entry_read(entry, buffer, sizeof buffer, &got,
                                      &reader->message);
        if (status == X3PIO_OK && hash != NULL)
        {
            x3pio_md5_update(hash, buffer, got);
        }
    }
    if (status == X3PIO_OK)
    {
        return x3pio_zip_entry_finish(entry, &reader->message);
    }
    x3pio_zip_entry_close(entry);
    return status;
}

x3pio_status x3pio_verify(x3pio_reader *reader)
{
    if (reader == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    x3pio_md5 hash;
    x3pio_md5_init(&hash);
    x3pio_status status =
        x3pio_reader_drain(reader, reader->index.main_stored, &hash);
    if (status == X3PIO_OK)
    {
        char computed[X3PIO_MD5_HEX_SIZE];
        x3pio_md5_hex(&hash, computed);
        status = x3pio_reader_check_main(reader, computed);
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_reader_check_valid(reader);
    }
    /* The points of main.xml are covered by its checksum. */
    if (status == X3PIO_OK && reader->description.binary)
    {
        status = x3pio_reader_check_points(reader);
    }
    for (size_t i = 0; status == X3PIO_OK && i < reader->vendor_count; ++i)
    {
        if (reader->vendors[i].member != NULL)
        {
            const char *stored = x3pio_member_index_find(
                &reader->index, reader->vendors[i].member);
            status = x3pio_reader_drain(reader, stored, NULL);
        }
    }
    return status;
}
