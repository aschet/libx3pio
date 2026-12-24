/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Reading of the points into the buffers of the program.
 */

#include "channel.h"
#include "points.h"
#include "reader.h"
#include "samples.h"
#include "text.h"
#include "transform.h"
#include <math.h>

/* The source of the points: the binary file, or the Datum elements of
 * main.xml. It gives the points one after the other. */

static x3pio_status pull_entry(void *user, void *buffer, size_t capacity,
                               size_t *got, const char **message)
{
    return x3pio_zip_entry_read(user, buffer, capacity, got, message);
}

void x3pio_reader_rewind(x3pio_reader *reader)
{
    x3pio_datums_close(reader->datums);
    reader->datums = NULL;
    x3pio_zip_entry_close(reader->entry);
    reader->entry = NULL;
    reader->position = 0;
}

static x3pio_status start(x3pio_reader *reader)
{
    const bool binary = reader->description.binary;
    x3pio_status status = x3pio_zip_entry_open(
        &reader->source,
        binary ? reader->point_name : reader->index.main_stored, &reader->entry,
        &reader->message);
    if (status == X3PIO_OK && !binary)
    {
        status = x3pio_datums_open(pull_entry, reader->entry, &reader->datums,
                                   &reader->message);
    }
    x3pio_md5_init(&reader->hash);
    return status;
}

static x3pio_status read_exactly(x3pio_reader *reader, unsigned char *dst,
                                 size_t size)
{
    size_t done = 0;
    while (done < size)
    {
        size_t got = 0;
        const x3pio_status status = x3pio_zip_entry_read(
            reader->entry, dst + done, size - done, &got, &reader->message);
        if (status != X3PIO_OK)
        {
            return status;
        }
        if (got == 0)
        {
            return x3pio_fail(&reader->message, X3PIO_ERR_FORMAT,
                              "The point data ends before all points are "
                              "stored");
        }
        done += got;
    }
    return X3PIO_OK;
}

static x3pio_status next_binary(x3pio_reader *reader, size_t n)
{
    const x3pio_info *info = &reader->description.info;
    const size_t record = x3pio_info_record_size(info);
    const x3pio_status status = read_exactly(reader, reader->bytes, n * record);
    if (status != X3PIO_OK)
    {
        return status;
    }
    x3pio_md5_update(&reader->hash, reader->bytes, n * record);
    for (size_t k = 0; k < 3; ++k)
    {
        if (!info->axes[k].incremental)
        {
            x3pio_decode_samples(info->axes[k].type,
                                 reader->bytes
                                     + x3pio_info_record_offset(info, k),
                                 record, reader->values[k], n);
        }
    }
    memset(reader->flags, 1, n);
    for (size_t i = 0; reader->valid_bits != NULL && i < n; ++i)
    {
        const size_t j = reader->position + i;
        reader->flags[i] =
            (unsigned char)((reader->valid_bits[j / 8] >> (j % 8U)) & 1U);
    }
    return X3PIO_OK;
}

static x3pio_status next_text(x3pio_reader *reader, size_t n)
{
    const x3pio_info *info = &reader->description.info;
    for (size_t i = 0; i < n; ++i)
    {
        double numbers[3] = {0.0, 0.0, 0.0};
        size_t fields = 0;
        const x3pio_status status = x3pio_datums_next(
            reader->datums, numbers, &fields, &reader->message);
        if (status != X3PIO_OK)
        {
            return status;
        }
        reader->flags[i] = (unsigned char)(fields != 0 ? 1 : 0);
        size_t column = 0;
        for (size_t k = 0; k < 3; ++k)
        {
            if (!info->axes[k].incremental)
            {
                reader->values[k][i] =
                    fields != 0 ? numbers[column] : (double)NAN;
                ++column;
            }
        }
    }
    return X3PIO_OK;
}

/* The next n points, at most a chunk: the stored numbers of the stored axes,
 * and the flags. */
static x3pio_status next(x3pio_reader *reader, size_t n)
{
    const x3pio_info *info = &reader->description.info;
    const x3pio_status status = reader->description.binary
                                    ? next_binary(reader, n)
                                    : next_text(reader, n);
    if (status != X3PIO_OK)
    {
        return status;
    }
    /* A point with a coordinate that is not a number is missing. */
    for (size_t k = 0; k < 3; ++k)
    {
        for (size_t i = 0; !info->axes[k].incremental && i < n; ++i)
        {
            if (!isfinite(reader->values[k][i]))
            {
                reader->flags[i] = 0;
            }
        }
    }
    reader->position += n;
    return X3PIO_OK;
}

/* Checks the data after the last point of the file: the CRC of the zip file
 * and, for binary points, their checksum. */
static x3pio_status finish(x3pio_reader *reader)
{
    size_t got = 1;
    x3pio_status status = X3PIO_OK;
    /* What follows the last Datum in main.xml is still to be read. */
    while (status == X3PIO_OK && got != 0 && reader->datums != NULL)
    {
        status = x3pio_zip_entry_read(reader->entry, reader->bytes,
                                      reader->chunk, &got, &reader->message);
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_zip_entry_finish(reader->entry, &reader->message);
        reader->entry = NULL;
    }
    const char *stated = reader->description.point_md5;
    if (status == X3PIO_OK && reader->description.binary && stated != NULL
        && stated[0] != '\0')
    {
        char computed[X3PIO_MD5_HEX_SIZE];
        x3pio_md5_hex(&reader->hash, computed);
        if (!x3pio_md5_hex_equal(stated, computed))
        {
            status = x3pio_fail(&reader->message, X3PIO_ERR_CHECKSUM,
                                "The checksum of the point data does not "
                                "match");
        }
    }
    x3pio_reader_rewind(reader);
    return status;
}

/* Brings the source to the point `target`. */
static x3pio_status seek(x3pio_reader *reader, size_t target)
{
    if (reader->entry == NULL || target < reader->position)
    {
        x3pio_reader_rewind(reader);
        const x3pio_status status = start(reader);
        if (status != X3PIO_OK)
        {
            return status;
        }
    }
    while (reader->position < target)
    {
        const size_t left = target - reader->position;
        const x3pio_status status =
            next(reader, left < reader->chunk ? left : reader->chunk);
        if (status != X3PIO_OK)
        {
            return status;
        }
    }
    return X3PIO_OK;
}

x3pio_status x3pio_reader_check_points(x3pio_reader *reader)
{
    const size_t total = x3pio_info_points(&reader->description.info);
    x3pio_reader_rewind(reader);
    x3pio_status status = seek(reader, total);
    if (status != X3PIO_OK)
    {
        x3pio_reader_rewind(reader);
        return status;
    }
    return finish(reader);
}

/* The channels of a call, in the order x, y, z, valid. */
typedef struct bound
{
    x3pio_span span[4];
    bool is_bound[4];
} bound;

static x3pio_status bind(x3pio_reader *reader, x3pio_values values,
                         const x3pio_buffers *into, const size_t shape[3],
                         bound *b)
{
    const x3pio_info *info = &reader->description.info;
    const x3pio_channel *const channels[4] = {&into->x, &into->y, &into->z,
                                              &into->valid};
    bool any = false;
    for (size_t k = 0; k < 4; ++k)
    {
        b->is_bound[k] = channels[k]->data != NULL;
        if (!b->is_bound[k])
        {
            continue;
        }
        any = true;
        const x3pio_type type = channels[k]->type;
        if (k == 3)
        {
            if (type != X3PIO_UINT8)
            {
                return x3pio_fail(&reader->message, X3PIO_ERR_ARGUMENT,
                                  "The validity is read as X3PIO_UINT8");
            }
        }
        else if (values != X3PIO_STORED)
        {
            if (type != X3PIO_FLOAT && type != X3PIO_DOUBLE)
            {
                return x3pio_fail(&reader->message, X3PIO_ERR_ARGUMENT,
                                  "Metres are read as float or double");
            }
        }
        else if (info->axes[k].incremental)
        {
            return x3pio_fail(&reader->message, X3PIO_ERR_ARGUMENT,
                              "An axis that the file does not store has no "
                              "stored numbers");
        }
        else if (type != info->axes[k].type)
        {
            return x3pio_fail(&reader->message, X3PIO_ERR_ARGUMENT,
                              "Stored numbers are read in the type of the "
                              "axis");
        }
        if (!x3pio_span_init(&b->span[k], channels[k]->data, type,
                             channels[k]->stride, shape, true))
        {
            return x3pio_fail(&reader->message, X3PIO_ERR_ARGUMENT,
                              "The type or the strides of a channel are "
                              "invalid");
        }
    }
    return any ? X3PIO_OK
               : x3pio_fail(&reader->message, X3PIO_ERR_ARGUMENT,
                            "No channel is bound to read into");
}

/* Converts a chunk of the source and stores it at a place of the box. */
static x3pio_status deliver(x3pio_reader *reader, x3pio_values values,
                            const x3pio_transformation *t, const bound *b,
                            const size_t at[3], size_t first, size_t n)
{
    const x3pio_info *info = &reader->description.info;
    const x3pio_points points = {
        {reader->values[0], reader->values[1], reader->values[2]},
        reader->flags};
    if (values != X3PIO_STORED)
    {
        const bool stored[3] = {!info->axes[0].incremental,
                                !info->axes[1].incremental,
                                !info->axes[2].incremental};
        x3pio_points_to_view(info, t, X3PIO_STORED, stored, &points, n);
        for (size_t j = 0; j < 3; ++j)
        {
            if (info->axes[j].incremental)
            {
                x3pio_points_grid(info, j, first, reader->values[j], n);
            }
        }
        x3pio_points_from_view(info, t, values, b->is_bound, &points, n);
    }
    x3pio_status status = X3PIO_OK;
    for (size_t k = 0; k < 3 && status == X3PIO_OK; ++k)
    {
        if (b->is_bound[k])
        {
            status = x3pio_span_store(&b->span[k], at[0], at[1], at[2],
                                      reader->values[k], n);
        }
    }
    if (status == X3PIO_OK && b->is_bound[3])
    {
        for (size_t i = 0; i < n; ++i)
        {
            reader->mask[i] = reader->flags[i];
        }
        status =
            x3pio_span_store(&b->span[3], at[0], at[1], at[2], reader->mask, n);
    }
    if (status != X3PIO_OK)
    {
        return x3pio_fail(&reader->message, status,
                          "A value does not fit the type of its channel");
    }
    return X3PIO_OK;
}

x3pio_status x3pio_read(x3pio_reader *reader, x3pio_values values,
                        const x3pio_region *region, const x3pio_buffers *into)
{
    if (reader == NULL || into == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    if (values != X3PIO_STORED && values != X3PIO_VIEW
        && values != X3PIO_GLOBAL)
    {
        return x3pio_fail(&reader->message, X3PIO_ERR_ARGUMENT,
                          "The values are not one of the enumerators");
    }
    const x3pio_info *info = &reader->description.info;
    x3pio_region box = {{0, 0, 0},
                        {info->size[0], info->size[1], info->size[2]}};
    if (region != NULL)
    {
        box = *region;
        for (size_t d = 0; d < 3; ++d)
        {
            if (box.count[d] == 0 || box.first[d] > info->size[d]
                || box.count[d] > info->size[d] - box.first[d])
            {
                return x3pio_fail(&reader->message, X3PIO_ERR_ARGUMENT,
                                  "The region is empty or does not lie in the "
                                  "matrix");
            }
        }
    }
    bound b;
    x3pio_status status = bind(reader, values, into, box.count, &b);
    if (status != X3PIO_OK)
    {
        return status;
    }
    const x3pio_transformation t = x3pio_snapped(&info->transformation);
    const size_t total = x3pio_info_points(info);
    for (size_t k = 0; k < box.count[2] && status == X3PIO_OK; ++k)
    {
        for (size_t j = 0; j < box.count[1] && status == X3PIO_OK; ++j)
        {
            const size_t row =
                ((box.first[2] + k) * info->size[1] + box.first[1] + j)
                    * info->size[0]
                + box.first[0];
            for (size_t i = 0; i < box.count[0] && status == X3PIO_OK;)
            {
                const size_t left = box.count[0] - i;
                const size_t n = left < reader->chunk ? left : reader->chunk;
                const size_t at[3] = {i, j, k};
                status = seek(reader, row + i);
                if (status == X3PIO_OK)
                {
                    status = next(reader, n);
                }
                if (status == X3PIO_OK)
                {
                    status = deliver(reader, values, &t, &b, at, row + i, n);
                }
                i += n;
            }
        }
    }
    if (status != X3PIO_OK)
    {
        x3pio_reader_rewind(reader);
        return status;
    }
    if (reader->position != total)
    {
        return X3PIO_OK;
    }
    status = finish(reader);
    return status == X3PIO_ERR_CHECKSUM && reader->ignore_checksum ? X3PIO_OK
                                                                   : status;
}
