/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Life of a writer: creation and release.
 */

#include "writer.h"
#include "allocate.h"

/* A writer that has no file. Null if there is no memory. */
static x3pio_writer *writer_new(void)
{
    x3pio_writer *writer = x3pio_allocate(sizeof *writer);
    if (writer != NULL)
    {
        *writer = (x3pio_writer){.message = "", .chunk = X3PIO_BLOCK};
        x3pio_description_init(&writer->description);
        x3pio_buffer_init(&writer->memory);
        writer->sink = &writer->memory;
    }
    return writer;
}

const char *x3pio_writer_message(const x3pio_writer *writer)
{
    return writer != NULL ? writer->message : "";
}

void x3pio_writer_close(x3pio_writer *writer)
{
    if (writer == NULL)
    {
        return;
    }
    x3pio_xml_free(writer->xml);
    x3pio_zip_writer_free(writer->zip);
    x3pio_description_free(&writer->description);
    x3pio_buffer_free(&writer->memory);
    free(writer->bits);
    for (size_t i = 0; i < writer->vendor_file_count; ++i)
    {
        free(writer->vendor_files[i].name);
        free(writer->vendor_files[i].content);
    }
    free(writer->vendor_files);
    free(writer->bytes);
    free(writer->mask);
    free(writer->flags);
    for (size_t k = 0; k < 3; ++k)
    {
        free(writer->values[k]);
    }
    free(writer);
}

/* Checks what a writer is created with, before anything is touched. */
static x3pio_status check(x3pio_writer *writer, const x3pio_info *info,
                          const x3pio_write_options *options)
{
    const char *reason = "";
    if (info == NULL)
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                          "No description of the file");
    }
    if (!x3pio_info_check(info, true, &reason)
        || !x3pio_metadata_check(info, &reason))
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT, reason);
    }
    if (options != NULL
        && (options->compression_level < X3PIO_UNCOMPRESSED
            || options->compression_level > 9))
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                          "The compression level is not one of "
                          "X3PIO_UNCOMPRESSED and 0 to 9");
    }
    /* The bytes of the points are counted in 64 bits in a zip file. */
    size_t bytes = 0;
    if (!x3pio_multiply(x3pio_info_points(info), sizeof(double) * 3, &bytes))
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                          "The size of the matrix is too large");
    }
    return X3PIO_OK;
}

/* Takes the description over and allocates the room for the points. */
static x3pio_status prepare(x3pio_writer *writer, const x3pio_info *info,
                            const x3pio_write_options *options)
{
    const int level = options != NULL ? options->compression_level : 0;
    writer->text = options != NULL && options->text;
    writer->compression = (x3pio_compression){level == X3PIO_UNCOMPRESSED,
                                              level > 0 ? level : -1};
    if (!x3pio_description_copy(&writer->description, info))
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    writer->description.binary = !writer->text;
    const x3pio_info *copy = &writer->description.info;
    writer->count = x3pio_info_points(copy);
    x3pio_md5_init(&writer->hash);
    x3pio_md5_init(&writer->main_hash);

    const size_t n = writer->chunk;
    writer->bytes = x3pio_allocate_array(n, x3pio_info_record_size(copy));
    writer->mask = x3pio_allocate_array(n, sizeof(double));
    writer->flags = x3pio_allocate(n);
    bool ok =
        writer->bytes != NULL && writer->mask != NULL && writer->flags != NULL;
    for (size_t k = 0; k < 3; ++k)
    {
        writer->values[k] = x3pio_allocate_array(n, sizeof(double));
        ok = ok && writer->values[k] != NULL;
    }
    /* Integers have no NaN: they mark the points that were not measured in a
     * file of bits, one bit for each point. */
    if (ok && !writer->text && x3pio_info_has_integers(copy))
    {
        const size_t bytes = writer->count / 8 + (writer->count % 8 != 0);
        writer->bits = x3pio_allocate(bytes);
        ok = writer->bits != NULL;
        if (ok)
        {
            memset(writer->bits, 0xFF, bytes);
        }
    }
    return ok ? X3PIO_OK
              : x3pio_fail(&writer->message, X3PIO_ERR_MEMORY, "Out of memory");
}

/* Creates a writer for a path, or for memory if the path is null. */
/* Creates a writer, which is given out if the file can be written. */
static x3pio_status create(const char *path, const x3pio_info *info,
                           const x3pio_write_options *options,
                           x3pio_buffer *sink, x3pio_writer **writer,
                           const char **message)
{
    x3pio_writer *w = writer_new();
    if (w == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    x3pio_status status = check(w, info, options);
    if (status == X3PIO_OK)
    {
        status = prepare(w, info, options);
    }
    if (status == X3PIO_OK && path != NULL)
    {
        status = x3pio_zip_writer_open_file(path, &w->zip, &w->message);
    }
    else if (status == X3PIO_OK)
    {
        if (sink != NULL)
        {
            sink->size = 0;
            w->sink = sink;
        }
        w->in_memory = true;
        status = x3pio_zip_writer_open_memory(w->sink, &w->zip, &w->message);
    }
    if (status != X3PIO_OK)
    {
        (void)x3pio_fail(message, status, w->message);
        x3pio_writer_close(w);
        return status;
    }
    w->message = "";
    *writer = w;
    return X3PIO_OK;
}

/* Starts a call that gives out a writer: no writer and no text yet. */
static x3pio_status begin(x3pio_writer **writer, const char **message)
{
    if (message != NULL)
    {
        *message = "";
    }
    if (writer == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_ARGUMENT, "A pointer is null");
    }
    *writer = NULL;
    return X3PIO_OK;
}

x3pio_status x3pio_create_file(const char *path, const x3pio_info *info,
                               const x3pio_write_options *options,
                               x3pio_writer **writer, const char **message)
{
    const x3pio_status status = begin(writer, message);
    if (status != X3PIO_OK)
    {
        return status;
    }
    if (path == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_ARGUMENT, "A pointer is null");
    }
    return create(path, info, options, NULL, writer, message);
}

x3pio_status x3pio_create_memory_into(const x3pio_info *info,
                                      const x3pio_write_options *options,
                                      x3pio_buffer *sink, x3pio_writer **writer)
{
    const x3pio_status status = begin(writer, NULL);
    return status != X3PIO_OK ? status
                              : create(NULL, info, options, sink, writer, NULL);
}

x3pio_status x3pio_create_memory(const x3pio_info *info,
                                 const x3pio_write_options *options,
                                 x3pio_writer **writer, const char **message)
{
    const x3pio_status status = begin(writer, message);
    return status != X3PIO_OK
               ? status
               : create(NULL, info, options, NULL, writer, message);
}

x3pio_status x3pio_memory(const x3pio_writer *writer, const void **data,
                          size_t *size)
{
    if (writer == NULL || data == NULL || size == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    if (!writer->in_memory || !writer->finished)
    {
        return X3PIO_ERR_STATE;
    }
    *data = writer->sink->data;
    *size = writer->sink->size;
    return X3PIO_OK;
}
