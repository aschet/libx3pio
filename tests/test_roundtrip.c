/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* Files of many shapes are written and read back: every kind of numbers, both
 * revisions, binary data and text, in parts and in regions, with chunks of the
 * library smaller than a row, and main.xml valid against the schemas. */

#include "helpers.h"
#include "reader.h"

#include <stdint.h>

/* The members are in the order in which the table below reads best. */
typedef struct scenario // NOLINT(clang-analyzer-optin.performance.Padding)
{
    const char *name;
    x3pio_feature feature;
    size_t size[3];
    /* x and y are incremental: the points lie on a grid. */
    bool incremental;
    /* The type of the stored axes. */
    x3pio_type type;
    /* The increment of the stored axes. */
    double increment;
    /* The view lies in the global system by a rotation and an offset. */
    bool placed;
    /* Some points are not measured. */
    bool missing;
} scenario;

static const scenario scenarios[] = {
    {"surface double",
     X3PIO_SURFACE,
     {20, 15, 1},
     true,
     X3PIO_DOUBLE,
     1.0,
     false,
     false},
    {"surface float, missing points",
     X3PIO_SURFACE,
     {20, 15, 1},
     true,
     X3PIO_FLOAT,
     1.0,
     false,
     true},
    {"surface int16, missing points",
     X3PIO_SURFACE,
     {20, 15, 1},
     true,
     X3PIO_INT16,
     2e-10,
     false,
     true},
    {"surface int32, missing points",
     X3PIO_SURFACE,
     {20, 15, 1},
     true,
     X3PIO_INT32,
     1e-12,
     false,
     true},
    {"profile double",
     X3PIO_PROFILE,
     {64, 1, 1},
     true,
     X3PIO_DOUBLE,
     1.0,
     false,
     false},
    {"profile in layers",
     X3PIO_PROFILE,
     {32, 1, 3},
     true,
     X3PIO_FLOAT,
     1.0,
     false,
     true},
    {"surface in layers int16",
     X3PIO_SURFACE,
     {8, 6, 3},
     true,
     X3PIO_INT16,
     2e-10,
     false,
     true},
    {"surface, absolute axes",
     X3PIO_SURFACE,
     {10, 8, 1},
     false,
     X3PIO_DOUBLE,
     1.0,
     false,
     false},
    {"layers, absolute axes int32",
     X3PIO_SURFACE,
     {6, 5, 2},
     false,
     X3PIO_INT32,
     1e-9,
     false,
     true},
    {"placed surface",
     X3PIO_SURFACE,
     {12, 9, 1},
     true,
     X3PIO_DOUBLE,
     1.0,
     true,
     false},
    {"placed surface, absolute axes float",
     X3PIO_SURFACE,
     {7, 6, 1},
     false,
     X3PIO_FLOAT,
     1.0,
     true,
     true},
    {"profile, absolute axis int32",
     X3PIO_PROFILE,
     {40, 1, 1},
     false,
     X3PIO_INT32,
     1e-12,
     false,
     true},
    {"point cloud float",
     X3PIO_POINT_CLOUD,
     {100, 1, 1},
     false,
     X3PIO_FLOAT,
     1.0,
     false,
     false},
    {"point cloud int16",
     X3PIO_POINT_CLOUD,
     {100, 1, 1},
     false,
     X3PIO_INT16,
     2e-6,
     false,
     false},
    {"placed point cloud int32",
     X3PIO_POINT_CLOUD,
     {100, 1, 1},
     false,
     X3PIO_INT32,
     1e-9,
     true,
     false},
};
#define SCENARIO_COUNT (sizeof scenarios / sizeof scenarios[0])

#define MOST 400

/* The points of a scenario in metres of the view, on the grid of the file. */
typedef struct cloud
{
    x3pio_info info;
    size_t count;
    double view[3][MOST];
    unsigned char valid[MOST];
} cloud;

static void make(const scenario *s, x3pio_revision revision, cloud *c)
{
    x3pio_info info =
        x3pio_surface(s->size[0], s->size[1], 2e-6, 3e-6, s->type);
    info.revision = revision;
    info.feature = s->feature;
    info.size[2] = s->size[2];
    info.axes[2].increment = s->increment;
    if (!s->incremental)
    {
        info.axes[0] = (x3pio_axis){false, s->type, s->increment};
        info.axes[1] = (x3pio_axis){false, s->type, s->increment};
    }
    if (s->placed)
    {
        const double axis[3] = {1, -1, 2};
        CHECK_OK(x3pio_from_axis_angle(axis, 0.4, &info.transformation));
        info.transformation.offset[0] = 1e-2;
        info.transformation.offset[2] = -3e-3;
    }
    c->info = info;
    c->count = points_of(&info);
    for (size_t i = 0; i < c->count; ++i)
    {
        const size_t u = i % s->size[0];
        const size_t v = i / s->size[0] % s->size[1];
        c->view[0][i] = s->incremental ? (double)u * info.axes[0].increment
                                       : 1e-6 * (double)(u * 3 + v % 2);
        c->view[1][i] = s->incremental ? (double)v * info.axes[1].increment
                                       : 1e-6 * (double)(v * 5);
        c->view[2][i] = 1e-6 * sin(0.3 * (double)i);
        c->valid[i] = s->missing && i % 7 == 3 ? 0 : 1;
    }
}

/* How far a number that was read may lie from the one that was written. */
static double tolerance_of(const scenario *s, double value)
{
    if (s->type == X3PIO_INT16 || s->type == X3PIO_INT32)
    {
        return 2.0 * s->increment + 1e-17;
    }
    const double relative = s->type == X3PIO_FLOAT ? 2e-7 : 1e-13;
    return relative * fmax(fabs(value), 1e-2) + 1e-17;
}

static void check_values(const scenario *s, const cloud *c, x3pio_values values,
                         const x3pio_region *region, double got[3][MOST],
                         const unsigned char *valid)
{
    size_t at = 0;
    for (size_t w = 0; w < region->count[2]; ++w)
    {
        for (size_t v = 0; v < region->count[1]; ++v)
        {
            for (size_t u = 0; u < region->count[0]; ++u, ++at)
            {
                const size_t i = ((region->first[2] + w) * c->info.size[1]
                                  + region->first[1] + v)
                                     * c->info.size[0]
                                 + region->first[0] + u;
                CHECK(valid[at] == c->valid[i]);
                if (c->valid[i] == 0)
                {
                    CHECK(isnan(got[2][at]));
                    continue;
                }
                double expected[3];
                for (size_t k = 0; k < 3; ++k)
                {
                    const x3pio_transformation *t = &c->info.transformation;
                    expected[k] =
                        values == X3PIO_VIEW
                            ? c->view[k][i]
                            : t->rotation[3 * k] * c->view[0][i]
                                  + t->rotation[3 * k + 1] * c->view[1][i]
                                  + t->rotation[3 * k + 2] * c->view[2][i]
                                  + t->offset[k];
                    CHECK_NEAR(got[k][at], expected[k],
                               3.0 * tolerance_of(s, expected[k]));
                }
            }
        }
    }
}

static void read_and_check(const scenario *s, const cloud *c,
                           x3pio_reader *reader, x3pio_values values,
                           const x3pio_region *region)
{
    static double got[3][MOST];
    static unsigned char valid[MOST];
    const x3pio_buffers into = {.x = CHANNEL(got[0], X3PIO_DOUBLE),
                                .y = CHANNEL(got[1], X3PIO_DOUBLE),
                                .z = CHANNEL(got[2], X3PIO_DOUBLE),
                                .valid = CHANNEL(valid, X3PIO_UINT8)};
    CHECK_OK(x3pio_read(reader, values, region, &into));
    const x3pio_region all = {
        {0, 0, 0}, {c->info.size[0], c->info.size[1], c->info.size[2]}};
    check_values(s, c, values, region != NULL ? region : &all, got, valid);
}

/* Writes the points of a cloud, in one call or in parts. */
static void write_cloud(const cloud *c, bool text, size_t part,
                        x3pio_buffer *out)
{
    const x3pio_write_options options = {text, 0};
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory_into(&c->info, &options, out, &writer));
    for (size_t done = 0; done < c->count;)
    {
        const size_t n = c->count - done < part ? c->count - done : part;
        const x3pio_const_buffers from = {
            .x = CHANNEL(c->view[0] + done, X3PIO_DOUBLE),
            .y = CHANNEL(c->view[1] + done, X3PIO_DOUBLE),
            .z = CHANNEL(c->view[2] + done, X3PIO_DOUBLE),
            .valid = CHANNEL(c->valid + done, X3PIO_UINT8)};
        CHECK_OK(x3pio_write(writer, X3PIO_VIEW, &from, n));
        done += n;
    }
    CHECK_OK(x3pio_finish(writer));
    x3pio_writer_close(writer);
}

static void check_schema(const x3pio_buffer *bytes, x3pio_revision revision)
{
    archive a = {0};
    CHECK(archive_unzip(&a, bytes->data, bytes->size));
    member *main = archive_find(&a, "main.xml");
    char error[200] = "";
    CHECK(main != NULL
          && xsd_validate(revision == X3PIO_AMD1 ? "iso25178-72-fdam1.xsd"
                                                 : "iso25178-72-2017.xsd",
                          main->data.data, main->data.size, error,
                          sizeof error));
    if (error[0] != '\0')
    {
        fprintf(stderr, "  ^ %s\n", error);
    }
    archive_free(&a);
}

/* The stored numbers of a file, written again, are the same file. */
static void check_stored(const cloud *c, const x3pio_buffer *bytes, bool text)
{
    x3pio_reader *reader = open_bytes(bytes);
    static double room[3][MOST];
    static unsigned char valid[MOST];
    x3pio_buffers into = {.valid = CHANNEL(valid, X3PIO_UINT8)};
    x3pio_const_buffers from = {.valid = CHANNEL(valid, X3PIO_UINT8)};
    x3pio_channel *targets[3] = {&into.x, &into.y, &into.z};
    x3pio_const_channel *sources[3] = {&from.x, &from.y, &from.z};
    for (size_t k = 0; k < 3; ++k)
    {
        if (!c->info.axes[k].incremental)
        {
            const x3pio_type type = c->info.axes[k].type;
            *targets[k] = (x3pio_channel)CHANNEL(room[k], type);
            *sources[k] = (x3pio_const_channel)CHANNEL(room[k], type);
        }
    }
    CHECK_OK(x3pio_read(reader, X3PIO_STORED, NULL, &into));
    const x3pio_write_options options = {text, 0};
    x3pio_buffer again;
    x3pio_buffer_init(&again);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory_into(x3pio_reader_info(reader), &options,
                                      &again, &writer));
    CHECK_OK(x3pio_write(writer, X3PIO_STORED, &from, c->count));
    CHECK_OK(x3pio_finish(writer));
    x3pio_writer_close(writer);
    x3pio_reader_close(reader);
    /* Integers that are missing in text come back as 0 and not as they were,
     * which text does not show either. */
    CHECK(again.size == bytes->size
          && memcmp(again.data, bytes->data, again.size) == 0);
    x3pio_buffer_free(&again);
}

static void run(const scenario *s, x3pio_revision revision, bool text)
{
    static cloud c;
    make(s, revision, &c);
    static x3pio_metadata metadata;
    metadata = base_metadata(revision);
    c.info.metadata = &metadata;
    const int before = failures;
    x3pio_buffer whole;
    x3pio_buffer parts;
    x3pio_buffer_init(&whole);
    x3pio_buffer_init(&parts);
    write_cloud(&c, text, c.count, &whole);
    write_cloud(&c, text, 17, &parts);
    CHECK(whole.size == parts.size
          && memcmp(whole.data, parts.data, whole.size) == 0);
    check_schema(&whole, revision);

    x3pio_reader *reader = open_bytes(&whole);
    const x3pio_info *info = x3pio_reader_info(reader);
    CHECK(info->revision == revision && info->feature == s->feature);
    for (size_t k = 0; k < 3; ++k)
    {
        CHECK(info->size[k] == s->size[k]);
        CHECK(info->axes[k].incremental == c.info.axes[k].incremental);
    }
    CHECK_OK(x3pio_verify(reader));
    /* Also with chunks of the library that are smaller than a row. */
    static const size_t chunks[2] = {3, X3PIO_BLOCK};
    for (size_t i = 0; i < 2; ++i)
    {
        reader->chunk = chunks[i] < reader->chunk ? chunks[i] : reader->chunk;
        read_and_check(s, &c, reader, X3PIO_VIEW, NULL);
        read_and_check(s, &c, reader, X3PIO_GLOBAL, NULL);
        /* A box inside, then one before it, which the reader goes back to. */
        const x3pio_region later = {
            {1, s->size[1] / 2, s->size[2] - 1},
            {s->size[0] - 2, s->size[1] - s->size[1] / 2, 1}};
        const x3pio_region earlier = {{0, 0, 0}, {2, s->size[1], s->size[2]}};
        read_and_check(s, &c, reader, X3PIO_VIEW, &later);
        read_and_check(s, &c, reader, X3PIO_GLOBAL, &earlier);
    }
    x3pio_reader_close(reader);
    check_stored(&c, &whole, text);
    x3pio_buffer_free(&whole);
    x3pio_buffer_free(&parts);
    if (failures != before)
    {
        fprintf(stderr, "  ^ in: %s, revision %d, %s\n", s->name, (int)revision,
                text ? "text" : "binary");
    }
}

/* A surface in an image of the program: rows with a gap, the first row at the
 * bottom, and points that are interleaved. */
static void test_strided_image(void)
{
    enum
    {
        COLUMNS = 7,
        ROWS = 5,
        PADDED = 9
    };
    float image[ROWS][PADDED];
    for (size_t j = 0; j < ROWS; ++j)
    {
        for (size_t i = 0; i < PADDED; ++i)
        {
            image[j][i] = (float)(100 * j + i);
        }
    }
    const x3pio_info info = x3pio_surface(COLUMNS, ROWS, 1.0, 1.0, X3PIO_FLOAT);
    const x3pio_const_buffers from = {
        .z = {
            image[ROWS - 1], X3PIO_FLOAT, {0, -(ptrdiff_t)sizeof image[0], 0}}};
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory_into(&info, NULL, &bytes, &writer));
    /* A buffer with rows takes whole rows. */
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_write(writer, X3PIO_VIEW, &from, COLUMNS + 1));
    CHECK_OK(x3pio_write(writer, X3PIO_VIEW, &from, COLUMNS * ROWS));
    CHECK_OK(x3pio_finish(writer));
    x3pio_writer_close(writer);

    x3pio_reader *reader = open_bytes(&bytes);
    struct
    {
        double x;
        double y;
        double z;
    } points[COLUMNS * ROWS];
    const ptrdiff_t step = sizeof points[0];
    const x3pio_buffers into = {
        .x = {&points[0].x, X3PIO_DOUBLE, {step, 0, 0}},
        .y = {&points[0].y, X3PIO_DOUBLE, {step, 0, 0}},
        .z = {&points[0].z, X3PIO_DOUBLE, {step, 0, 0}}};
    /* Packed along v means behind the last number of a row, which for numbers
     * with a stride along u is the row. */
    CHECK_OK(x3pio_read(reader, X3PIO_VIEW, NULL, &into));
    for (size_t j = 0; j < ROWS; ++j)
    {
        for (size_t i = 0; i < COLUMNS; ++i)
        {
            const size_t at = j * COLUMNS + i;
            CHECK(equals(points[at].x, (double)i));
            CHECK(equals(points[at].y, (double)j));
            CHECK(equals(points[at].z, (double)image[ROWS - 1 - j][i]));
        }
    }
    x3pio_reader_close(reader);
    x3pio_buffer_free(&bytes);
}

int main(void)
{
    for (size_t i = 0; i < SCENARIO_COUNT; ++i)
    {
        for (int revision = 0; revision < 2; ++revision)
        {
            for (int text = 0; text < 2; ++text)
            {
                run(&scenarios[i], revision == 0 ? X3PIO_AMD1 : X3PIO_2017,
                    text != 0);
            }
        }
    }
    test_strided_image();
    return finish_tests();
}
