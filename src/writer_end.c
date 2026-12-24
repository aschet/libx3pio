/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Finishing a file: main.xml, the checksum and the rest of the
 * container.
 */

#include "text.h"
#include "vendor.h"
#include "writer.h"

/* Writes a member that is in memory. */
static x3pio_status put_member(x3pio_writer *writer, const char *name,
                               const void *data, size_t size)
{
    x3pio_status status = x3pio_zip_writer_begin(
        writer->zip, name, size, &writer->compression, &writer->message);
    if (status == X3PIO_OK)
    {
        status =
            x3pio_zip_writer_write(writer->zip, data, size, &writer->message);
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_zip_writer_end(writer->zip, &writer->message);
    }
    return status;
}

/* The bytes of main.xml go to the zip file and to the checksum. */
static x3pio_status emit_main(void *user, const void *data, size_t size,
                              const char **message)
{
    x3pio_writer *writer = user;
    x3pio_md5_update(&writer->main_hash, data, size);
    return x3pio_zip_writer_write(writer->zip, data, size, message);
}

x3pio_status x3pio_writer_begin_main(x3pio_writer *writer)
{
    x3pio_status status = x3pio_zip_writer_begin(
        writer->zip, X3PIO_MAIN_XML,
        x3pio_xml_size_limit(&writer->description.info, writer->text),
        &writer->compression, &writer->message);
    if (status == X3PIO_OK)
    {
        status = x3pio_xml_begin(&writer->description, writer->text, emit_main,
                                 writer, &writer->xml, &writer->message);
    }
    return status;
}

/* Ends the binary file of the points and writes the one of their validity. */
static x3pio_status finish_binary(x3pio_writer *writer)
{
    x3pio_description *d = &writer->description;
    x3pio_status status = x3pio_zip_writer_end(writer->zip, &writer->message);
    if (status != X3PIO_OK)
    {
        return status;
    }
    char digest[X3PIO_MD5_HEX_SIZE];
    x3pio_md5_hex(&writer->hash, digest);
    bool ok =
        x3pio_assign(&d->point_path, X3PIO_DATA_FILE, strlen(X3PIO_DATA_FILE))
        && x3pio_assign(&d->point_md5, digest, 32);
    /* The file of validity is needed for integers, which have no NaN. */
    if (ok && writer->missing_seen && writer->bits != NULL)
    {
        const size_t bytes = writer->count / 8 + (writer->count % 8 != 0);
        /* The bits behind the last point are not part of the data. */
        if (writer->count % 8 != 0)
        {
            writer->bits[bytes - 1] &=
                (unsigned char)((1U << (writer->count % 8)) - 1U);
        }
        x3pio_md5_of(writer->bits, bytes, digest);
        ok = x3pio_assign(&d->valid_path, X3PIO_VALID_FILE,
                          strlen(X3PIO_VALID_FILE))
             && x3pio_assign(&d->valid_md5, digest, 32);
        if (ok)
        {
            status = put_member(writer, X3PIO_VALID_FILE, writer->bits, bytes);
        }
    }
    if (status == X3PIO_OK && !ok)
    {
        status =
            x3pio_fail(&writer->message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    return status;
}

static x3pio_status finish(x3pio_writer *writer)
{
    x3pio_status status = X3PIO_OK;
    if (!writer->text)
    {
        status = finish_binary(writer);
        if (status == X3PIO_OK)
        {
            status = x3pio_writer_begin_main(writer);
        }
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_xml_end(writer->xml, &writer->message);
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_zip_writer_end(writer->zip, &writer->message);
    }
    if (status != X3PIO_OK)
    {
        return status;
    }
    char digest[X3PIO_MD5_HEX_SIZE];
    x3pio_md5_hex(&writer->main_hash, digest);
    char checksum[X3PIO_MD5_HEX_SIZE + 16];
    const int length =
        snprintf(checksum, sizeof checksum, "%s *%s\n", digest, X3PIO_MAIN_XML);
    status = put_member(writer, X3PIO_CHECKSUM_FILE, checksum,
                        length > 0 ? (size_t)length : 0);
    for (size_t i = 0; status == X3PIO_OK && i < writer->vendor_file_count; ++i)
    {
        const x3pio_vendor_entry *entry = &writer->vendor_files[i];
        status = put_member(writer, entry->name, entry->content, entry->size);
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_zip_writer_close(writer->zip, &writer->message);
    }
    return status;
}

x3pio_status x3pio_finish(x3pio_writer *writer)
{
    if (writer == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    if (writer->finished || writer->failed)
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_STATE,
                          "The file is finished already, "
                          "or an earlier error left it incomplete");
    }
    if (writer->written != writer->count)
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_STATE,
                          "Not all points of the file were written");
    }
    const x3pio_status status = finish(writer);
    writer->failed = status != X3PIO_OK;
    writer->finished = status == X3PIO_OK;
    return status;
}
