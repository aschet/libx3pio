/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* Points in any pieces, whatever the shape of the file: a surface, a profile
 * with layers or a point cloud is written and read in parts that cut the runs,
 * points are skipped, and stored values are turned into points without a
 * reader. Every result is compared with that of a single call. The writer
 * stores the quiet NaN. */

#include "helpers.h"
#include "scenarios.h"

#include <x3pio/convert.h>

#include <stdint.h>
#include <string.h>

/* The sizes of the parts: they cut the runs of the matrices anywhere. */
static const size_t pieces[] = {1, 7, 13, 5, 31, 2};
#define PIECES (sizeof pieces / sizeof pieces[0])

static size_t piece_size(bool whole, size_t k, size_t left)
{
    const size_t n = whole ? left : pieces[k % PIECES];
    return n < left ? n : left;
}

static bool same(double a, double b)
{
    return (isnan(a) && isnan(b)) || a == b;
}

static const x3pio_layout *packed(void)
{
    return x3pio_layout_packed(X3PIO_TYPE_DOUBLE);
}

/* Writes the points of a scenario in metres, in parts or in one call. */
static void write_scenario(const scenario *s, x3pio_storage storage, bool whole,
                           x3pio_buffer *out)
{
    const size_t count = scenario_points(s);
    double *x = malloc(count * sizeof *x);
    double *y = malloc(count * sizeof *y);
    double *z = malloc(count * sizeof *z);
    scenario_points_view(s, x, y, z);
    x3pio_document *doc = scenario_document(s, X3PIO_REVISION_AMD1);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_writer_create(&writer));
    CHECK_OK(x3pio_writer_set_storage(writer, storage));
    CHECK_OK(create_in_buffer(writer, doc, out));
    size_t at = 0;
    for (size_t k = 0; at < count; ++k)
    {
        const size_t n = piece_size(whole, k, count - at);
        x3pio_const_fields from;
        x3pio_const_fields_init(&from);
        from.z = (x3pio_const_field){z + at, *packed()};
        if (scenario_stores_x(s))
        {
            from.x = (x3pio_const_field){x + at, *packed()};
        }
        if (scenario_stores_y(s))
        {
            from.y = (x3pio_const_field){y + at, *packed()};
        }
        CHECK_OK(x3pio_write_points(writer, &from, n));
        at += n;
    }
    CHECK_OK(x3pio_end_file(writer));
    x3pio_writer_free(writer);
    x3pio_document_free(doc);
    free(x);
    free(y);
    free(z);
}

static x3pio_reader *open_bytes(const x3pio_buffer *bytes)
{
    x3pio_reader *reader = NULL;
    CHECK_OK(x3pio_reader_create(&reader));
    CHECK_OK(x3pio_open_memory(reader, bytes->data, bytes->size));
    return reader;
}

/* Reads the points from the point `skip` on in metres, in parts or in one
 * call. */
// NOLINTBEGIN(readability-non-const-parameter)
static void read_metres(x3pio_reader *reader, bool whole, size_t skip,
                        double *x, double *y, double *z)
{
    const size_t count =
        x3pio_document_point_count(x3pio_reader_document(reader));
    size_t at = skip;
    for (size_t k = 0; at < count; ++k)
    {
        const size_t n = piece_size(whole, k, count - at);
        x3pio_fields into;
        x3pio_fields_init(&into);
        into.x = (x3pio_field){x + (at - skip), *packed()};
        into.y = (x3pio_field){y + (at - skip), *packed()};
        into.z = (x3pio_field){z + (at - skip), *packed()};
        CHECK_OK(x3pio_read_points(reader, &into, n));
        at += n;
    }
}
// NOLINTEND(readability-non-const-parameter)

typedef struct raw_points
{
    unsigned char *data[3];
    unsigned char *mask;
    size_t size[3];
} raw_points;

/* Reads the stored values and the mask of all points, in parts or in one call.
 */
static void read_raw(x3pio_reader *reader, bool whole, raw_points *raw)
{
    const x3pio_document *doc = x3pio_reader_document(reader);
    const size_t count = x3pio_document_point_count(doc);
    for (size_t k = 0; k < 3; ++k)
    {
        const x3pio_axis axis = x3pio_document_axis(doc, (x3pio_coordinate)k);
        raw->size[k] = axis.type == X3PIO_AXIS_ABSOLUTE
                           ? x3pio_type_size(axis.data_type)
                           : 0;
        raw->data[k] = raw->size[k] != 0 ? malloc(count * raw->size[k]) : NULL;
    }
    raw->mask = malloc(count);
    size_t at = 0;
    for (size_t k = 0; at < count; ++k)
    {
        const size_t n = piece_size(whole, k, count - at);
        x3pio_fields into;
        x3pio_fields_init(&into);
        x3pio_field *fields[3] = {&into.x, &into.y, &into.z};
        for (size_t c = 0; c < 3; ++c)
        {
            if (raw->data[c] != NULL)
            {
                const x3pio_axis axis =
                    x3pio_document_axis(doc, (x3pio_coordinate)c);
                *fields[c] =
                    (x3pio_field){raw->data[c] + at * raw->size[c],
                                  *x3pio_layout_packed(axis.data_type)};
            }
        }
        into.valid = (x3pio_field){raw->mask + at,
                                   *x3pio_layout_packed(X3PIO_TYPE_UINT8)};
        CHECK_OK(x3pio_read_data(reader, &into, n));
        at += n;
    }
}

static void free_raw(raw_points *raw)
{
    for (size_t k = 0; k < 3; ++k)
    {
        free(raw->data[k]);
    }
    free(raw->mask);
}

static bool all_same(const double *a, const double *b, size_t n)
{
    for (size_t i = 0; i < n; ++i)
    {
        if (!same(a[i], b[i]))
        {
            return false;
        }
    }
    return true;
}

static void check_scenario(const scenario *s, x3pio_storage storage)
{
    char label[200];
    snprintf(label, sizeof label, "%s, %s", s->name,
             storage == X3PIO_STORAGE_BINARY ? "binary" : "text");
    const int before = failures;
    const size_t count = scenario_points(s);
    double *buffers = calloc(12 * count, sizeof *buffers);
    double *whole[3] = {buffers, buffers + count, buffers + 2 * count};
    double *parts[3] = {buffers + 3 * count, buffers + 4 * count,
                        buffers + 5 * count};
    double *tail[3] = {buffers + 6 * count, buffers + 7 * count,
                       buffers + 8 * count};
    double *decoded[3] = {buffers + 9 * count, buffers + 10 * count,
                          buffers + 11 * count};

    /* Written in parts, the same file is written as in one call. */
    x3pio_buffer one;
    x3pio_buffer many;
    x3pio_buffer_init(&one);
    x3pio_buffer_init(&many);
    write_scenario(s, storage, true, &one);
    write_scenario(s, storage, false, &many);
    x3pio_reader *a = open_bytes(&one);
    x3pio_reader *b = open_bytes(&many);
    read_metres(a, true, 0, whole[0], whole[1], whole[2]);
    read_metres(b, true, 0, parts[0], parts[1], parts[2]);
    for (size_t k = 0; k < 3; ++k)
    {
        CHECK(all_same(whole[k], parts[k], count));
    }
    x3pio_reader_free(a);
    x3pio_reader_free(b);

    /* Three turns, so that the parts fall differently each time. */
    for (size_t sys = 0; sys < 3; ++sys)
    {
        /* Read in parts, the points are those of one call. */
        a = open_bytes(&one);
        b = open_bytes(&one);
        read_metres(a, true, 0, whole[0], whole[1], whole[2]);
        read_metres(b, false, 0, parts[0], parts[1], parts[2]);
        for (size_t k = 0; k < 3; ++k)
        {
            CHECK(all_same(whole[k], parts[k], count));
        }
        x3pio_reader_free(a);
        x3pio_reader_free(b);

        /* Skipping gives the points behind. Layers are what one skips. */
        const size_t skipped = count / 3 + 1;
        a = open_bytes(&one);
        CHECK_OK(x3pio_skip_points(a, 0));
        CHECK_OK(x3pio_skip_points(a, skipped));
        CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_skip_points(a, count));
        read_metres(a, false, skipped, tail[0], tail[1], tail[2]);
        for (size_t k = 0; k < 3; ++k)
        {
            CHECK(all_same(whole[k] + skipped, tail[k], count - skipped));
        }
        x3pio_reader_free(a);

        /* Stored values turn into the points without the reader, whole or in
         * parts that cut the runs. */
        a = open_bytes(&one);
        raw_points raw = {{NULL}, NULL, {0}};
        read_raw(a, sys % 2 == 0, &raw);
        const x3pio_document *doc = x3pio_reader_document(a);
        size_t at = 0;
        for (size_t p = 0; at < count; ++p)
        {
            const size_t n = piece_size(sys == 1, p + sys, count - at);
            x3pio_const_fields from;
            x3pio_const_fields_init(&from);
            x3pio_const_field *fields[3] = {&from.x, &from.y, &from.z};
            for (size_t c = 0; c < 3; ++c)
            {
                if (raw.data[c] != NULL)
                {
                    const x3pio_axis axis =
                        x3pio_document_axis(doc, (x3pio_coordinate)c);
                    *fields[c] = (x3pio_const_field){
                        raw.data[c] + at * raw.size[c],
                        *x3pio_layout_packed(axis.data_type)};
                }
            }
            from.valid = (x3pio_const_field){
                raw.mask + at, *x3pio_layout_packed(X3PIO_TYPE_UINT8)};
            x3pio_fields out;
            x3pio_fields_init(&out);
            out.x = (x3pio_field){decoded[0] + at, *packed()};
            out.y = (x3pio_field){decoded[1] + at, *packed()};
            out.z = (x3pio_field){decoded[2] + at, *packed()};
            CHECK_OK(x3pio_decode_points(doc, &from, at, n, &out));
            at += n;
        }
        for (size_t k = 0; k < 3; ++k)
        {
            CHECK(all_same(whole[k], decoded[k], count));
        }
        free_raw(&raw);
        x3pio_reader_free(a);
    }

    /* The raw values read in parts are those of one call. */
    a = open_bytes(&one);
    b = open_bytes(&one);
    raw_points raw_one = {{NULL}, NULL, {0}};
    raw_points raw_many = {{NULL}, NULL, {0}};
    read_raw(a, true, &raw_one);
    read_raw(b, false, &raw_many);
    for (size_t k = 0; k < 3; ++k)
    {
        CHECK(raw_one.size[k] == raw_many.size[k]);
        CHECK(raw_one.data[k] == NULL
              || memcmp(raw_one.data[k], raw_many.data[k],
                        count * raw_one.size[k])
                     == 0);
    }
    CHECK(memcmp(raw_one.mask, raw_many.mask, count) == 0);
    free_raw(&raw_one);
    free_raw(&raw_many);
    x3pio_reader_free(a);
    x3pio_reader_free(b);

    if (failures != before)
    {
        fprintf(stderr, "in the scenario %s\n", label);
    }
    x3pio_buffer_free(&one);
    x3pio_buffer_free(&many);
    free(buffers);
}

static void test_rules(void)
{
    /* A buffer with a row stride takes whole runs; the end of a part inside a
     * run is for buffers without one. */
    const scenario *s = &scenarios[0];
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    write_scenario(s, X3PIO_STORAGE_BINARY, true, &bytes);
    x3pio_reader *reader = open_bytes(&bytes);
    double z[64];
    x3pio_fields into;
    x3pio_fields_init(&into);
    x3pio_layout strided = *packed();
    strided.row_stride = (ptrdiff_t)(s->columns * sizeof(double));
    into.z = (x3pio_field){z, strided};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_read_points(reader, &into, 3));
    CHECK_OK(x3pio_read_points(reader, &into, s->columns));
    /* A part that leaves a run open is followed by one without a row stride. */
    x3pio_fields flat;
    x3pio_fields_init(&flat);
    flat.z = (x3pio_field){z, *packed()};
    CHECK_OK(x3pio_read_points(reader, &flat, 3));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_read_points(reader, &into, s->columns));
    CHECK_OK(x3pio_read_points(reader, &flat, s->columns - 3));
    CHECK_OK(x3pio_read_points(reader, &into, s->columns));
    /* Not beyond the end. */
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_read_points(reader, &flat, scenario_points(s)));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_skip_points(NULL, 1));
    x3pio_reader_free(reader);

    /* Skipping everything checks the data, and reading is over. */
    reader = open_bytes(&bytes);
    CHECK_OK(x3pio_skip_points(reader, scenario_points(s)));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_read_points(reader, &flat, 1));
    CHECK_OK(x3pio_read_points(reader, &flat, 0));
    x3pio_reader_free(reader);

    /* The checksum of skipped data is checked too. */
    archive a = {0};
    CHECK(archive_unzip(&a, bytes.data, bytes.size));
    member *data = archive_find(&a, "bindata/data.bin");
    CHECK(data != NULL);
    if (data != NULL)
    {
        data->data.data[7] ^= 0x10;
        x3pio_buffer damaged;
        x3pio_buffer_init(&damaged);
        CHECK(archive_zip(&a, &damaged));
        reader = open_bytes(&damaged);
        CHECK_STATUS(X3PIO_ERR_CHECKSUM,
                     x3pio_skip_points(reader, scenario_points(s)));
        x3pio_reader_free(reader);
        x3pio_buffer_free(&damaged);
    }
    archive_free(&a);
    x3pio_buffer_free(&bytes);

    /* A part of a writer that cuts a run needs buffers without a row stride. */
    x3pio_document *doc = scenario_document(s, X3PIO_REVISION_AMD1);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_writer_create(&writer));
    x3pio_buffer out;
    x3pio_buffer_init(&out);
    CHECK_OK(create_in_buffer(writer, doc, &out));
    double values[64] = {0};
    x3pio_const_fields from;
    x3pio_const_fields_init(&from);
    from.z = (x3pio_const_field){values, strided};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_write_points(writer, &from, 3));
    from.z = (x3pio_const_field){values, *packed()};
    CHECK_OK(x3pio_write_points(writer, &from, 3));
    from.z = (x3pio_const_field){values, strided};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_write_points(writer, &from, s->columns));
    x3pio_writer_free(writer);
    x3pio_document_free(doc);
    x3pio_buffer_free(&out);
}

static const scenario *scenario_named(const char *name)
{
    for (size_t i = 0; i < SCENARIO_COUNT; ++i)
    {
        if (strcmp(scenarios[i].name, name) == 0)
        {
            return &scenarios[i];
        }
    }
    CHECK(false);
    return &scenarios[0];
}

/* A z matrix is read as one; a file that stores x or y is read as points,
 * also into an array of x, y, z. */
static void test_z_matrix(void)
{
    const char *absolute[] = {"point cloud float", "surface with absolute axes",
                              "profile with absolute axis double"};
    for (size_t i = 0; i < sizeof absolute / sizeof absolute[0]; ++i)
    {
        const scenario *s = scenario_named(absolute[i]);
        x3pio_buffer bytes;
        x3pio_buffer_init(&bytes);
        write_scenario(s, X3PIO_STORAGE_BINARY, true, &bytes);
        x3pio_reader *reader = open_bytes(&bytes);
        double *z = malloc(scenario_points(s) * sizeof *z);
        CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                     x3pio_read_z_matrix(reader, packed(), z));
        CHECK_STRING(x3pio_reader_error_message(reader),
                     "The file stores x or y, so z is no matrix over "
                     "them: x3pio_read_points reads it");
        /* The mistake leaves the reader as it was. */
        double *xyz = malloc(3 * scenario_points(s) * sizeof *xyz);
        x3pio_fields into;
        x3pio_fields_init(&into);
        x3pio_fields_interleaved(&into, X3PIO_TYPE_DOUBLE, xyz);
        CHECK_OK(x3pio_read_points(reader, &into, scenario_points(s)));
        x3pio_reader_free(reader);

        /* The same points as separate arrays. */
        double *x = malloc(scenario_points(s) * sizeof *x);
        double *y = malloc(scenario_points(s) * sizeof *y);
        reader = open_bytes(&bytes);
        read_metres(reader, true, 0, x, y, z);
        x3pio_reader_free(reader);
        bool equal = true;
        for (size_t k = 0; k < scenario_points(s); ++k)
        {
            equal = equal && same(xyz[3 * k], x[k])
                    && same(xyz[3 * k + 1], y[k]) && same(xyz[3 * k + 2], z[k]);
        }
        CHECK(equal);

        /* The array of points is written as it is read. */
        x3pio_document *doc = scenario_document(s, X3PIO_REVISION_AMD1);
        x3pio_writer *writer = NULL;
        CHECK_OK(x3pio_writer_create(&writer));
        x3pio_buffer second;
        x3pio_buffer_init(&second);
        CHECK_OK(create_in_buffer(writer, doc, &second));
        x3pio_const_fields from;
        x3pio_const_fields_init(&from);
        x3pio_const_fields_interleaved(&from, X3PIO_TYPE_DOUBLE, xyz);
        if (s->feature == X3PIO_PROFILE)
        {
            /* A profile stores no y. */
            from.y = (x3pio_const_field){NULL, *packed()};
        }
        CHECK_OK(x3pio_write_points(writer, &from, scenario_points(s)));
        CHECK_OK(x3pio_end_file(writer));
        x3pio_writer_free(writer);
        x3pio_document_free(doc);
        reader = open_bytes(&second);
        double *again = malloc(3 * scenario_points(s) * sizeof *again);
        x3pio_fields_interleaved(&into, X3PIO_TYPE_DOUBLE, again);
        CHECK_OK(x3pio_read_points(reader, &into, scenario_points(s)));
        x3pio_reader_free(reader);
        equal = true;
        for (size_t k = 0; k < 3 * scenario_points(s); ++k)
        {
            equal = equal && same(xyz[k], again[k]);
        }
        CHECK(equal);
        free(again);
        free(x);
        free(y);
        free(z);
        free(xyz);
        x3pio_buffer_free(&second);
        x3pio_buffer_free(&bytes);
    }

    /* A file with incremental axes has a z matrix. */
    const scenario *grid = scenario_named("surface double");
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    write_scenario(grid, X3PIO_STORAGE_BINARY, true, &bytes);
    x3pio_reader *reader = open_bytes(&bytes);
    double *z = malloc(scenario_points(grid) * sizeof *z);
    CHECK_OK(x3pio_read_z_matrix(reader, packed(), z));
    x3pio_reader_free(reader);
    free(z);
    x3pio_buffer_free(&bytes);
}

/* The bytes of the point data of a file that was just written. */
static void point_bytes(const x3pio_buffer *file, archive *a)
{
    CHECK(archive_unzip(a, file->data, file->size));
}

static void test_quiet_nan(void)
{
    /* The standard prefers the quiet NaN. A program may hold another one: a
     * signaling NaN, or a negative one with a payload. */
    const uint32_t float_patterns[] = {0x7FA00000U, 0xFFC00001U, 0x7FC00000U,
                                       0x7F800001U};
    const uint64_t double_patterns[] = {
        0x7FF4000000000000ULL, 0xFFF8000000000001ULL, 0x7FF8000000000000ULL,
        0x7FF0000000000001ULL};
    for (int wide = 0; wide < 2; ++wide)
    {
        const x3pio_type type =
            wide != 0 ? X3PIO_TYPE_DOUBLE : X3PIO_TYPE_FLOAT;
        x3pio_document *doc = NULL;
        CHECK_OK(x3pio_document_create(&doc));
        CHECK_OK(x3pio_document_set_feature_surface(doc, 4, 1, 1e-6, 1e-6, type,
                                                    1.0, 1));
        x3pio_writer *writer = NULL;
        CHECK_OK(x3pio_writer_create(&writer));
        x3pio_buffer file;
        x3pio_buffer_init(&file);
        CHECK_OK(create_in_buffer(writer, doc, &file));
        unsigned char stored[4 * 8];
        for (size_t i = 0; i < 4; ++i)
        {
            if (wide != 0)
            {
                memcpy(stored + 8 * i, &double_patterns[i], 8);
            }
            else
            {
                memcpy(stored + 4 * i, &float_patterns[i], 4);
            }
        }
        x3pio_const_fields from;
        x3pio_const_fields_init(&from);
        from.z = (x3pio_const_field){stored, *x3pio_layout_packed(type)};
        CHECK_OK(x3pio_write_data(writer, &from, 4));
        CHECK_OK(x3pio_end_file(writer));
        x3pio_writer_free(writer);
        x3pio_document_free(doc);

        archive a = {0};
        point_bytes(&file, &a);
        member *data = archive_find(&a, "bindata/data.bin");
        CHECK(data != NULL);
        if (data != NULL)
        {
            CHECK(data->data.size == (wide != 0 ? 32U : 16U));
            for (size_t i = 0; i < 4; ++i)
            {
                if (wide != 0)
                {
                    uint64_t bits = 0;
                    for (size_t k = 0; k < 8; ++k)
                    {
                        bits |= (uint64_t)data->data.data[8 * i + k] << (8 * k);
                    }
                    CHECK(bits == 0x7FF8000000000000ULL);
                }
                else
                {
                    uint32_t bits = 0;
                    for (size_t k = 0; k < 4; ++k)
                    {
                        bits |= (uint32_t)data->data.data[4 * i + k] << (8 * k);
                    }
                    CHECK(bits == 0x7FC00000U);
                }
            }
        }
        archive_free(&a);
        x3pio_buffer_free(&file);
    }
}

int main(void)
{
    for (size_t i = 0; i < SCENARIO_COUNT; ++i)
    {
        check_scenario(&scenarios[i], X3PIO_STORAGE_BINARY);
        check_scenario(&scenarios[i], X3PIO_STORAGE_TEXT);
    }
    test_rules();
    test_z_matrix();
    test_quiet_nan();
    return finish_tests();
}
