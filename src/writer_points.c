/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Writing of the points from the buffers of the program.
 */

#include "channel.h"
#include "points.h"
#include "samples.h"
#include "text.h"
#include "transform.h"
#include "vendor.h"
#include "writer.h"
#include <math.h>

/* A point of a bound incremental axis lies on the grid if it is within this
 * part of the increment. */
#define GRID_TOLERANCE 0.01

/* What a call of x3pio_write() works with. */
typedef struct call
{
    x3pio_values values;
    x3pio_transformation transformation;
    /* The channels in the order x, y, z, valid. */
    x3pio_span span[4];
    bool is_bound[4];
    /* Which view coordinates follow from the channels. */
    bool derived[3];
    /* The box that the buffers of the call hold. */
    size_t shape[3];
} call;

static x3pio_status refuse(x3pio_writer *writer, const char *reason)
{
    return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT, reason);
}

/* The box of a call: a list, unless a channel has a stride along v or w, which
 * takes whole rows or whole layers. */
static x3pio_status shape_of(x3pio_writer *writer,
                             const x3pio_const_channel *const channels[4],
                             size_t count, size_t shape[3])
{
    const x3pio_info *info = &writer->description.info;
    bool rows = false;
    bool layers = false;
    for (size_t k = 0; k < 4; ++k)
    {
        if (channels[k]->data != NULL)
        {
            rows = rows || channels[k]->stride[1] != 0;
            layers = layers || channels[k]->stride[2] != 0;
        }
    }
    shape[0] = count;
    shape[1] = 1;
    shape[2] = 1;
    if (!rows && !layers)
    {
        return X3PIO_OK;
    }
    const size_t columns = info->size[0];
    const size_t block = layers ? columns * info->size[1] : columns;
    if (writer->written % block != 0 || count % block != 0)
    {
        return refuse(writer,
                      "A buffer with a stride along v takes whole rows, "
                      "and one with a stride along w whole layers");
    }
    shape[0] = columns;
    shape[1] = layers ? info->size[1] : count / columns;
    shape[2] = layers ? count / block : 1;
    return X3PIO_OK;
}

static x3pio_status bind(x3pio_writer *writer, const x3pio_const_buffers *from,
                         size_t count, call *c)
{
    const x3pio_info *info = &writer->description.info;
    const x3pio_const_channel *const channels[4] = {&from->x, &from->y,
                                                    &from->z, &from->valid};
    x3pio_status status = shape_of(writer, channels, count, c->shape);
    if (status != X3PIO_OK)
    {
        return status;
    }
    for (size_t k = 0; k < 4; ++k)
    {
        c->is_bound[k] = channels[k]->data != NULL;
        if (!c->is_bound[k])
        {
            continue;
        }
        const x3pio_type type = channels[k]->type;
        if (k == 3)
        {
            if (type != X3PIO_UINT8)
            {
                return refuse(writer, "The validity is written as X3PIO_UINT8");
            }
        }
        else if (c->values != X3PIO_STORED)
        {
            if (type != X3PIO_FLOAT && type != X3PIO_DOUBLE)
            {
                return refuse(writer, "Metres are float or double");
            }
        }
        else if (info->axes[k].incremental)
        {
            return refuse(writer, "An axis that the file does not store has no "
                                  "stored numbers");
        }
        else if (type != info->axes[k].type)
        {
            return refuse(writer, "Stored numbers are written in the type of "
                                  "the axis");
        }
        if (count != 0
            && !x3pio_span_init(&c->span[k], channels[k]->data, type,
                                channels[k]->stride, c->shape, false))
        {
            return refuse(writer, "The type or the strides of a channel are "
                                  "invalid");
        }
    }
    x3pio_points_derived(info, &c->transformation, c->values, c->is_bound,
                         c->derived);
    for (size_t k = 0; k < 3; ++k)
    {
        if (info->axes[k].incremental)
        {
            continue;
        }
        if (!c->derived[k])
        {
            return refuse(writer,
                          c->values == X3PIO_GLOBAL
                              ? "A coordinate of the global system that a "
                                "stored axis depends on is not bound"
                              : "A stored axis is not bound");
        }
        if (c->values == X3PIO_STORED
            && info->axes[k].increment == X3PIO_AUTO_INCREMENT)
        {
            return refuse(writer, "Stored numbers need the increment of their "
                                  "axis");
        }
    }
    return X3PIO_OK;
}

/* Loads n points from the place `at` of the buffers into the chunk and turns
 * them into view coordinates, or leaves stored numbers as they are. */
static void load(x3pio_writer *writer, const call *c, const size_t at[3],
                 size_t n)
{
    unsigned char *flags = writer->flags;
    memset(flags, 1, n);
    if (c->is_bound[3])
    {
        x3pio_span_load(&c->span[3], at[0], at[1], at[2], writer->mask, n);
        for (size_t i = 0; i < n; ++i)
        {
            flags[i] = (unsigned char)(writer->mask[i] != 0.0 ? 1 : 0);
        }
    }
    for (size_t k = 0; k < 3; ++k)
    {
        double *values = writer->values[k];
        if (!c->is_bound[k])
        {
            for (size_t i = 0; i < n; ++i)
            {
                values[i] = NAN;
            }
            continue;
        }
        x3pio_span_load(&c->span[k], at[0], at[1], at[2], values, n);
        for (size_t i = 0; i < n; ++i)
        {
            if (!isfinite(values[i]))
            {
                flags[i] = 0;
            }
        }
    }
    if (c->values != X3PIO_STORED)
    {
        const x3pio_points points = {
            {writer->values[0], writer->values[1], writer->values[2]}, flags};
        x3pio_points_to_view(&writer->description.info, &c->transformation,
                             c->values, c->derived, &points, n);
    }
}

/* The place in the buffers of the point `done` of a call, and how many points
 * of a chunk follow it in the same row. */
static size_t place(const call *c, size_t done, size_t chunk, size_t at[3])
{
    at[0] = done % c->shape[0];
    at[1] = done / c->shape[0] % c->shape[1];
    at[2] = done / c->shape[0] / c->shape[1];
    const size_t left = c->shape[0] - at[0];
    return left < chunk ? left : chunk;
}

/* Chooses the increments that are left to the writer from all points. */
static x3pio_status choose_increments(x3pio_writer *writer, const call *c,
                                      size_t count)
{
    x3pio_info *info = &writer->description.info;
    bool automatic[3];
    bool any = false;
    double largest[3] = {0.0, 0.0, 0.0};
    for (size_t k = 0; k < 3; ++k)
    {
        automatic[k] = !info->axes[k].incremental
                       && info->axes[k].increment == X3PIO_AUTO_INCREMENT;
        any = any || automatic[k];
    }
    if (!any)
    {
        return X3PIO_OK;
    }
    if (writer->written != 0 || count != writer->count)
    {
        return refuse(writer, "An increment that the writer chooses needs all "
                              "points in one call");
    }
    for (size_t done = 0; done < count;)
    {
        size_t at[3];
        const size_t n = place(c, done, writer->chunk, at);
        load(writer, c, at, n);
        for (size_t k = 0; k < 3; ++k)
        {
            for (size_t i = 0; automatic[k] && i < n; ++i)
            {
                const double value = fabs(writer->values[k][i]);
                if (isfinite(value) && value > largest[k])
                {
                    largest[k] = value;
                }
            }
        }
        done += n;
    }
    for (size_t k = 0; k < 3; ++k)
    {
        if (automatic[k])
        {
            info->axes[k].increment = x3pio_suggest_increment(
                info->axes[k].type, -largest[k], largest[k]);
        }
    }
    return X3PIO_OK;
}

/* Checks the bound coordinates of incremental axes against the grid. */
static x3pio_status check_grid(x3pio_writer *writer, const call *c, size_t n)
{
    const x3pio_info *info = &writer->description.info;
    for (size_t k = 0; k < 2; ++k)
    {
        if (!info->axes[k].incremental || !c->is_bound[k] || !c->derived[k])
        {
            continue;
        }
        x3pio_points_grid(info, k, writer->written, writer->mask, n);
        const double tolerance = GRID_TOLERANCE * info->axes[k].increment;
        for (size_t i = 0; i < n; ++i)
        {
            const double value = writer->values[k][i];
            if (isfinite(value) && fabs(value - writer->mask[i]) > tolerance)
            {
                return refuse(writer, "A point does not lie on the grid of an "
                                      "incremental axis");
            }
        }
    }
    return X3PIO_OK;
}

/* Appends the stored numbers of a chunk to the binary file. */
static x3pio_status put_binary(x3pio_writer *writer, size_t n)
{
    const x3pio_info *info = &writer->description.info;
    const size_t record = x3pio_info_record_size(info);
    for (size_t k = 0; k < 3; ++k)
    {
        if (!info->axes[k].incremental
            && x3pio_encode_samples(
                   info->axes[k].type, writer->values[k], n,
                   writer->bytes + x3pio_info_record_offset(info, k), record)
                   != X3PIO_OK)
        {
            return x3pio_fail(&writer->message, X3PIO_ERR_RANGE,
                              "A value does not fit the type of its axis");
        }
    }
    x3pio_status status = X3PIO_OK;
    if (!writer->data_started)
    {
        status = x3pio_zip_writer_begin(writer->zip, X3PIO_DATA_FILE,
                                        (uint64_t)writer->count * record,
                                        &writer->compression, &writer->message);
        writer->data_started = status == X3PIO_OK;
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_zip_writer_write(writer->zip, writer->bytes, n * record,
                                        &writer->message);
        x3pio_md5_update(&writer->hash, writer->bytes, n * record);
    }
    return status;
}

/* Appends the points of a chunk as Datum elements to main.xml. */
static x3pio_status put_text(x3pio_writer *writer, size_t n)
{
    const x3pio_info *info = &writer->description.info;
    x3pio_status status = X3PIO_OK;
    if (writer->xml == NULL)
    {
        status = x3pio_writer_begin_main(writer);
    }
    for (size_t i = 0; i < n && status == X3PIO_OK; ++i)
    {
        double numbers[3] = {0.0, 0.0, 0.0};
        size_t fields = 0;
        for (size_t k = 0; k < 3 && writer->flags[i] != 0; ++k)
        {
            if (info->axes[k].incremental)
            {
                continue;
            }
            /* The number as the type of the axis holds it, so that a file of
             * text reads back what a binary file does. */
            unsigned char bytes[8];
            if (x3pio_encode_samples(info->axes[k].type, &writer->values[k][i],
                                     1, bytes, 8)
                != X3PIO_OK)
            {
                return x3pio_fail(&writer->message, X3PIO_ERR_RANGE,
                                  "A value does not fit the type of its axis");
            }
            x3pio_decode_samples(info->axes[k].type, bytes, 8, &numbers[fields],
                                 1);
            ++fields;
        }
        status =
            x3pio_xml_datum(writer->xml, numbers, fields, &writer->message);
    }
    return status;
}

/* Writes a chunk that was loaded. */
static x3pio_status put(x3pio_writer *writer, const call *c, size_t n)
{
    const x3pio_info *info = &writer->description.info;
    const x3pio_points points = {
        {writer->values[0], writer->values[1], writer->values[2]},
        writer->flags};
    if (c->values != X3PIO_STORED)
    {
        const x3pio_status status = check_grid(writer, c, n);
        if (status != X3PIO_OK)
        {
            return status;
        }
        const bool stored[3] = {!info->axes[0].incremental,
                                !info->axes[1].incremental,
                                !info->axes[2].incremental};
        x3pio_points_from_view(info, &c->transformation, X3PIO_STORED, stored,
                               &points, n);
    }
    for (size_t i = 0; i < n; ++i)
    {
        if (writer->flags[i] != 0)
        {
            continue;
        }
        if (info->feature == X3PIO_POINT_CLOUD)
        {
            return refuse(writer, "A point cloud cannot hold missing points");
        }
        writer->missing_seen = true;
        const size_t index = writer->written + i;
        if (writer->bits != NULL)
        {
            writer->bits[index / 8] &= (unsigned char)~(1U << (index % 8));
        }
        /* A float marks the point by NaN in z. An integer has no NaN: the
         * stored number that the program gave stays, and the bit marks the
         * point. */
        if (!x3pio_integer_type(info->axes[2].type))
        {
            writer->values[2][i] = NAN;
        }
    }
    return writer->text ? put_text(writer, n) : put_binary(writer, n);
}

x3pio_status x3pio_write(x3pio_writer *writer, x3pio_values values,
                         const x3pio_const_buffers *from, size_t count)
{
    if (writer == NULL || from == NULL)
    {
        return X3PIO_ERR_ARGUMENT;
    }
    if (writer->finished || writer->failed)
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_STATE,
                          "The file is finished, or an "
                          "earlier error left it incomplete");
    }
    if (values != X3PIO_STORED && values != X3PIO_VIEW
        && values != X3PIO_GLOBAL)
    {
        return refuse(writer, "The values are not one of the enumerators");
    }
    if (count > writer->count - writer->written)
    {
        return refuse(writer, "More points than the file has room for");
    }
    call c = {.values = values,
              .transformation =
                  x3pio_snapped(&writer->description.info.transformation)};
    x3pio_status status = bind(writer, from, count, &c);
    if (status != X3PIO_OK || count == 0)
    {
        return status;
    }
    status = choose_increments(writer, &c, count);
    for (size_t done = 0; done < count && status == X3PIO_OK;)
    {
        size_t at[3];
        const size_t n = place(&c, done, writer->chunk, at);
        load(writer, &c, at, n);
        status = put(writer, &c, n);
        if (status == X3PIO_OK)
        {
            writer->written += n;
            done += n;
        }
        else
        {
            /* What was written of this call cannot be taken back. */
            writer->failed = true;
        }
    }
    return status;
}
