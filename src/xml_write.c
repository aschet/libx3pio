/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Writing of main.xml.
 *
 * The text is written directly: the form of main.xml is fixed, and the schema
 * of the standard decides what a valid file is, so the writer needs no library.
 * What it writes is valid against the schema of the revision of the document.
 */

#include "allocate.h"
#include "buffer.h"
#include "text.h"
#include "timestamp.h"
#include "transform.h"
#include "vendor.h"
#include "xml.h"
#include <math.h>

#define TARGET_NAMESPACE "http://www.opengps.eu/2008/ISO5436_2"
/* The text is passed on in pieces of about this size. */
#define EMIT_SIZE 32768

typedef struct out
{
    x3pio_buffer buffer;
    x3pio_xml_emit emit;
    void *user;
    const char **message;
    x3pio_status status;
    int depth;
    x3pio_decimal_point point;
} out;

static void out_fail(out *o, x3pio_status status, const char *text)
{
    if (o->status == X3PIO_OK)
    {
        o->status = x3pio_fail(o->message, status, text);
    }
}

static void out_flush(out *o)
{
    if (o->status == X3PIO_OK && o->buffer.size > 0)
    {
        o->status =
            o->emit(o->user, o->buffer.data, o->buffer.size, o->message);
    }
    o->buffer.size = 0;
}

static void put(out *o, const char *text, size_t size)
{
    if (o->status != X3PIO_OK)
    {
        return;
    }
    if (!x3pio_buffer_append(&o->buffer, text, size))
    {
        out_fail(o, X3PIO_ERR_MEMORY, "Out of memory");
        return;
    }
    if (o->buffer.size >= EMIT_SIZE)
    {
        out_flush(o);
    }
}

static void put_text(out *o, const char *text)
{
    put(o, text, strlen(text));
}

static void line(out *o)
{
    if (o->buffer.size > 0 || o->depth >= 0)
    {
        put(o, "\n", 1);
    }
    for (int i = 0; i < o->depth; ++i)
    {
        put(o, "  ", 2);
    }
}

static void open_element(out *o, const char *name)
{
    line(o);
    put(o, "<", 1);
    put_text(o, name);
    put(o, ">", 1);
    ++o->depth;
}

static void close_element(out *o, const char *name)
{
    --o->depth;
    line(o);
    put(o, "</", 2);
    put_text(o, name);
    put(o, ">", 1);
}

/* Writes a text, checked for what XML cannot hold and escaped. */
static void put_escaped(out *o, const char *text, size_t size)
{
    if (!x3pio_utf8_valid(text, size))
    {
        out_fail(o, X3PIO_ERR_ARGUMENT,
                 "A text of the metadata is not valid UTF-8");
        return;
    }
    size_t from = 0;
    for (size_t i = 0; i < size; ++i)
    {
        const unsigned char c = (unsigned char)text[i];
        const char *replacement = NULL;
        if (c < 0x20 && c != '\t' && c != '\n' && c != '\r')
        {
            out_fail(o, X3PIO_ERR_ARGUMENT,
                     "A text of the metadata holds a control character that "
                     "XML cannot hold");
            return;
        }
        switch (c)
        {
        case '&':
            replacement = "&amp;";
            break;
        case '<':
            replacement = "&lt;";
            break;
        case '>':
            replacement = "&gt;";
            break;
        case '\r':
            replacement = "&#13;";
            break;
        default:
            break;
        }
        if (replacement != NULL)
        {
            put(o, text + from, i - from);
            put_text(o, replacement);
            from = i + 1;
        }
    }
    put(o, text + from, size - from);
}

static void leaf(out *o, const char *name, const char *value, size_t size)
{
    line(o);
    put(o, "<", 1);
    put_text(o, name);
    put(o, ">", 1);
    put_escaped(o, value, size);
    put(o, "</", 2);
    put_text(o, name);
    put(o, ">", 1);
}

static void leaf_text(out *o, const char *name, const char *value)
{
    leaf(o, name, value, strlen(value));
}

/* A number of the document: the shortest text that reads back exactly. */
static void leaf_number(out *o, const char *name, double value)
{
    char text[X3PIO_NUMBER_CAPACITY];
    const size_t size =
        x3pio_format_number(&o->point, value, text, sizeof text);
    leaf(o, name, text, size);
}

/* xsd:token: white space is collapsed and trimmed. The result is in a buffer of
 * the caller, which it releases. */
static char *token(out *o, const char *text, size_t *size)
{
    const size_t length = text != NULL ? strlen(text) : 0;
    char *result = x3pio_allocate(length + 1);
    if (result == NULL)
    {
        out_fail(o, X3PIO_ERR_MEMORY, "Out of memory");
        *size = 0;
        return NULL;
    }
    size_t used = 0;
    bool pending_space = false;
    for (size_t i = 0; i < length; ++i)
    {
        if (x3pio_is_space(text[i]))
        {
            pending_space = used > 0;
            continue;
        }
        if (pending_space)
        {
            result[used++] = ' ';
            pending_space = false;
        }
        result[used++] = text[i];
    }
    result[used] = '\0';
    *size = used;
    return result;
}

static void token_leaf(out *o, const char *name, const char *text,
                       bool skip_empty)
{
    size_t size = 0;
    char *value = token(o, text, &size);
    if (value != NULL && (size > 0 || !skip_empty))
    {
        leaf(o, name, value, size);
    }
    free(value);
}

static void time_leaf(out *o, const char *name, const x3pio_time *t)
{
    char text[64];
    const size_t size = x3pio_time_format(t, text, sizeof text);
    leaf(o, name, text, size < sizeof text ? size : 0);
}

static char type_code(x3pio_type type)
{
    switch (type)
    {
    case X3PIO_INT16:
        return 'I';
    case X3PIO_INT32:
        return 'L';
    case X3PIO_FLOAT:
        return 'F';
    default:
        break;
    }
    return 'D';
}

static const char *probing_text(x3pio_probing probing)
{
    switch (probing)
    {
    case X3PIO_CONTACTING:
        return "Contacting";
    case X3PIO_NON_CONTACTING:
        return "NonContacting";
    case X3PIO_SOFTWARE:
    case X3PIO_PROBING_UNKNOWN:
        break;
    }
    return "Software";
}

static const char *feature_text(x3pio_feature feature)
{
    switch (feature)
    {
    case X3PIO_PROFILE:
        return "PRF";
    case X3PIO_SURFACE:
        return "SUR";
    case X3PIO_POINT_CLOUD:
        break;
    }
    return "PCL";
}

static void write_metadata(out *o, const x3pio_metadata *d)
{
    open_element(o, "Record2");
    time_leaf(o, "Date", &d->date);
    token_leaf(o, "Creator", d->creator, true);
    open_element(o, "Instrument");
    token_leaf(o, "Manufacturer", d->manufacturer, false);
    token_leaf(o, "Model", d->model, false);
    token_leaf(o, "Serial", d->serial, false);
    token_leaf(o, "Version", d->version, false);
    close_element(o, "Instrument");
    /* The schema of 2017 requires the date, which x3pio_metadata_check() has
     * made sure of. */
    if (d->calibration_date.year != 0)
    {
        time_leaf(o, "CalibrationDate", &d->calibration_date);
    }
    open_element(o, "ProbingSystem");
    leaf_text(o, "Type", probing_text(d->probing));
    token_leaf(o, "Identification", d->probing_identification, false);
    close_element(o, "ProbingSystem");
    if (d->comment != NULL && d->comment[0] != '\0')
    {
        leaf_text(o, "Comment", d->comment);
    }
    close_element(o, "Record2");
}

struct x3pio_xml_writer
{
    out o;
    const x3pio_description *description;
    bool text;
};

uint64_t x3pio_xml_size_limit(const x3pio_info *info, bool text)
{
    /* The metadata is some kilobytes; the room is for the texts of a program
     * that are far larger. A datum has the tags, the indentation, the
     * separators and the numbers. */
    const uint64_t metadata = (uint64_t)64 * 1024 * 1024;
    if (!text)
    {
        return metadata;
    }
    const uint64_t datum =
        64
        + (uint64_t)x3pio_info_stored_axes(info) * (X3PIO_NUMBER_CAPACITY + 1);
    return metadata + (uint64_t)x3pio_info_points(info) * datum;
}

bool x3pio_xml_text_valid(const char *text)
{
    const size_t size = strlen(text);
    if (!x3pio_utf8_valid(text, size))
    {
        return false;
    }
    for (size_t i = 0; i < size; ++i)
    {
        const unsigned char c = (unsigned char)text[i];
        if (c < 0x20 && c != '\t' && c != '\n' && c != '\r')
        {
            return false;
        }
    }
    return true;
}

static void write_head(x3pio_xml_writer *w)
{
    static const char *const axis_names[3] = {"CX", "CY", "CZ"};
    static const char *const rotation_names[9] = {
        "r11", "r12", "r13", "r21", "r22", "r23", "r31", "r32", "r33"};
    out *o = &w->o;
    const x3pio_info *info = &w->description->info;

    put_text(o, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>");
    o->depth = 0;
    line(o);
    put_text(o, "<p:ISO5436_2 xmlns:p=\"" TARGET_NAMESPACE "\" "
                "xmlns:xsi=\"http://www.w3.org/2001/XMLSchema-instance\" "
                "xsi:schemaLocation=\"" TARGET_NAMESPACE " " TARGET_NAMESPACE
                "/ISO5436_2.xsd\">");
    ++o->depth;
    open_element(o, "Record1");
    leaf_text(o, "Revision",
              info->revision == X3PIO_AMD1 ? "ISO25178-72:2017/DAM1"
                                           : "ISO5436 - 2000");
    leaf_text(o, "FeatureType", feature_text(info->feature));
    open_element(o, "Axes");
    for (size_t k = 0; k < 3; ++k)
    {
        const x3pio_axis *axis = &info->axes[k];
        const char *code = axis->incremental ? "I" : "A";
        const char data[2] = {
            (char)(axis->incremental ? 'D' : type_code(axis->type)), '\0'};
        open_element(o, axis_names[k]);
        leaf_text(o, "AxisType", code);
        leaf_text(o, "DataType", data);
        leaf_number(o, "Increment", axis->increment);
        leaf_number(o, "Offset", info->transformation.offset[k]);
        close_element(o, axis_names[k]);
    }
    const x3pio_transformation snapped = x3pio_snapped(&info->transformation);
    if (x3pio_rotates(&snapped))
    {
        open_element(o, "Rotation");
        for (size_t i = 0; i < 9; ++i)
        {
            const double v = info->transformation.rotation[i];
            leaf_number(o, rotation_names[i], x3pio_clamp_unit(v));
        }
        close_element(o, "Rotation");
    }
    close_element(o, "Axes");
    close_element(o, "Record1");

    if (info->metadata != NULL)
    {
        write_metadata(o, info->metadata);
    }

    open_element(o, "Record3");
    char number[X3PIO_NUMBER_CAPACITY];
    if (info->feature == X3PIO_POINT_CLOUD)
    {
        (void)snprintf(number, sizeof number, "%zu", info->size[0]);
        leaf_text(o, "ListDimension", number);
    }
    else
    {
        static const char *const size_names[3] = {"SizeX", "SizeY", "SizeZ"};
        open_element(o, "MatrixDimension");
        for (size_t d = 0; d < 3; ++d)
        {
            (void)snprintf(number, sizeof number, "%zu", info->size[d]);
            leaf_text(o, size_names[d], number);
        }
        close_element(o, "MatrixDimension");
    }
}

static void write_tail(x3pio_xml_writer *w)
{
    out *o = &w->o;
    const x3pio_description *d = w->description;
    if (w->text)
    {
        close_element(o, "DataList");
    }
    else
    {
        open_element(o, "DataLink");
        leaf_text(o, "PointDataLink", d->point_path);
        leaf_text(o, "MD5ChecksumPointData", d->point_md5);
        if (d->valid_path != NULL)
        {
            leaf_text(o, "ValidPointsLink", d->valid_path);
            leaf_text(o, "MD5ChecksumValidPoints", d->valid_md5);
        }
        close_element(o, "DataLink");
    }
    close_element(o, "Record3");

    open_element(o, "Record4");
    leaf_text(o, "ChecksumFile", X3PIO_CHECKSUM_FILE);
    close_element(o, "Record4");
    for (size_t i = 0; i < d->vendor_count; ++i)
    {
        leaf_text(o, "VendorSpecificID", d->vendor_ids[i]);
    }
    --o->depth;
    put_text(o, "\n</p:ISO5436_2>\n");
    out_flush(o);
}

x3pio_status x3pio_xml_begin(const x3pio_description *description, bool text,
                             x3pio_xml_emit emit, void *user,
                             x3pio_xml_writer **writer, const char **message)
{
    *writer = NULL;
    x3pio_xml_writer *w = x3pio_allocate(sizeof *w);
    if (w == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    *w = (x3pio_xml_writer){.description = description, .text = text};
    w->o.emit = emit;
    w->o.user = user;
    w->o.message = message;
    w->o.depth = -1;
    w->o.point = x3pio_decimal_point_now();
    x3pio_buffer_init(&w->o.buffer);
    write_head(w);
    if (text)
    {
        open_element(&w->o, "DataList");
    }
    if (w->o.status != X3PIO_OK)
    {
        const x3pio_status status = w->o.status;
        x3pio_xml_free(w);
        return status;
    }
    *writer = w;
    return X3PIO_OK;
}

x3pio_status x3pio_xml_datum(x3pio_xml_writer *writer, const double *values,
                             size_t fields, const char **message)
{
    out *o = &writer->o;
    o->message = message;
    line(o);
    if (fields == 0)
    {
        put_text(o, "<Datum/>");
        return o->status;
    }
    put_text(o, "<Datum>");
    for (size_t k = 0; k < fields; ++k)
    {
        if (k != 0)
        {
            put(o, ";", 1);
        }
        char text[X3PIO_NUMBER_CAPACITY];
        const size_t size =
            x3pio_format_number(&o->point, values[k], text, sizeof text);
        put(o, text, size);
    }
    put_text(o, "</Datum>");
    return o->status;
}

x3pio_status x3pio_xml_end(x3pio_xml_writer *writer, const char **message)
{
    writer->o.message = message;
    write_tail(writer);
    return writer->o.status;
}

void x3pio_xml_free(x3pio_xml_writer *writer)
{
    if (writer != NULL)
    {
        x3pio_buffer_free(&writer->o.buffer);
        free(writer);
    }
}
