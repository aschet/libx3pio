/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* The sample files read as the reference implementation, the Python library
 * x3pio, reads them: expected.txt holds what it reads. Every file is also
 * written again in both revisions and both storages, valid against the schemas,
 * with the same points. */

#include "helpers.h"
#include "timestamp.h"

#include <stdint.h>
#include <string.h>

#ifndef _WIN32
#include <dirent.h>
#endif

typedef struct expectation
{
    char path[1024];
    char feature[1024];
    size_t layers;
    char shape[1024];
    size_t valid;
    double sum_x;
    double sum_y;
    double sum_z;
    double z_first;
    double z_last;
} expectation;

/* Splits a line at the tabs. */
static size_t split_tabs(char *line, char **fields, size_t capacity)
{
    size_t count = 0;
    char *at = line;
    while (count < capacity)
    {
        fields[count++] = at;
        char *tab = strchr(at, '\t');
        if (tab == NULL)
        {
            break;
        }
        *tab = '\0';
        at = tab + 1;
    }
    return count;
}

static size_t load_expectations(const char *file, expectation **out)
{
    FILE *in = fopen(file, "rb");
    if (in == NULL)
    {
        return 0;
    }
    size_t count = 0;
    size_t capacity = 0;
    expectation *list = NULL;
    char line[1024];
    while (fgets(line, sizeof line, in) != NULL)
    {
        line[strcspn(line, "\r\n")] = '\0';
        char *fields[10];
        if (split_tabs(line, fields, 10) != 10)
        {
            continue;
        }
        if (count == capacity)
        {
            capacity = capacity != 0 ? capacity * 2 : 64;
            expectation *grown = realloc(list, capacity * sizeof *list);
            if (grown == NULL)
            {
                free(list);
                fclose(in);
                return 0;
            }
            list = grown;
        }
        expectation *e = &list[count++];
        snprintf(e->path, sizeof e->path, "%s", fields[0]);
        snprintf(e->feature, sizeof e->feature, "%s", fields[1]);
        e->layers = (size_t)strtoull(fields[2], NULL, 10);
        snprintf(e->shape, sizeof e->shape, "%s", fields[3]);
        e->valid = (size_t)strtoull(fields[4], NULL, 10);
        e->sum_x = strtod(fields[5], NULL);
        e->sum_y = strtod(fields[6], NULL);
        e->sum_z = strtod(fields[7], NULL);
        e->z_first = strtod(fields[8], NULL);
        e->z_last = strtod(fields[9], NULL);
    }
    fclose(in);
    *out = list;
    return count;
}

static const char *feature_name(x3pio_feature feature)
{
    switch (feature)
    {
    case X3PIO_PROFILE:
        return "profile";
    case X3PIO_SURFACE:
        return "surface";
    case X3PIO_POINT_CLOUD:
        break;
    }
    return "pointcloud";
}

/* The shape of the points with the dimensions of size one dropped: "4x4". The
 * reference states the first layer. */
static void shape_of(const x3pio_info *info, char *text, size_t capacity)
{
    char out[64] = "";
    size_t used = 0;
    for (size_t i = 2; i-- > 0;)
    {
        if (info->size[i] != 1)
        {
            used += (size_t)snprintf(out + used, sizeof out - used, "%s%zu",
                                     used > 0 ? "x" : "", info->size[i]);
        }
    }
    if (used == 0)
    {
        snprintf(out, sizeof out, "1");
    }
    snprintf(text, capacity, "%s", out);
}

typedef struct points
{
    size_t count;
    double *x;
    double *y;
    double *z;
} points;

static void points_free(points *p)
{
    free(p->x);
    free(p->y);
    free(p->z);
    *p = (points){0};
}

/* The coordinates of all points in the global system. */
static void read_global(x3pio_reader *reader, points *p)
{
    p->count = points_of(x3pio_reader_info(reader));
    p->x = malloc(p->count * sizeof *p->x);
    p->y = malloc(p->count * sizeof *p->y);
    p->z = malloc(p->count * sizeof *p->z);
    const x3pio_buffers into = {.x = CHANNEL(p->x, X3PIO_DOUBLE),
                                .y = CHANNEL(p->y, X3PIO_DOUBLE),
                                .z = CHANNEL(p->z, X3PIO_DOUBLE)};
    CHECK_OK(x3pio_read(reader, X3PIO_GLOBAL, NULL, &into));
}

static bool point_valid(const points *p, size_t i)
{
    return isfinite(p->x[i]) && isfinite(p->y[i]) && isfinite(p->z[i]);
}

static const char *schema_of(x3pio_revision revision)
{
    return revision == X3PIO_AMD1 ? "iso25178-72-fdam1.xsd"
                                  : "iso25178-72-2017.xsd";
}

static bool near_relative(double a, double b, double relative)
{
    return fabs(a - b) <= relative * fmax(1e-12, fmax(fabs(a), fabs(b)))
           || fabs(a - b) <= 1e-18;
}

/* Copies the identifiers of the vendors and their files. */
static void copy_vendors(x3pio_reader *reader, x3pio_writer *writer)
{
    for (size_t i = 0; i < x3pio_vendor_count(reader); ++i)
    {
        const char *id = x3pio_vendor_id(reader, i);
        size_t size = 0;
        const x3pio_status asked =
            x3pio_vendor_read(reader, id, NULL, 0, &size);
        if (asked == X3PIO_ERR_ARGUMENT)
        {
            CHECK_OK(x3pio_vendor_add(writer, id, NULL, 0));
            continue;
        }
        unsigned char *content = malloc(size != 0 ? size : 1);
        CHECK_OK(x3pio_vendor_read(reader, id, content, size, &size));
        CHECK_OK(x3pio_vendor_add(writer, id, content, size));
        free(content);
    }
}

/* Writes the file again with the stored values and the mask. */
static void rewrite(x3pio_reader *reader, x3pio_revision revision, bool text,
                    x3pio_buffer *out)
{
    x3pio_info info = *x3pio_reader_info(reader);
    const x3pio_revision original = info.revision;
    info.revision = revision;
    /* What a file needs that the one that was read does not have. */
    x3pio_metadata metadata;
    if (info.metadata != NULL)
    {
        metadata = *info.metadata;
        if (metadata.probing == X3PIO_PROBING_UNKNOWN)
        {
            metadata.probing = X3PIO_SOFTWARE;
        }
        if (revision == X3PIO_2017 && metadata.calibration_date.year == 0)
        {
            metadata.calibration_date =
                (x3pio_time){2026, 1, 2, 8, 0, 0, 0, false, 0};
        }
        info.metadata = &metadata;
    }
    const size_t count = points_of(&info);

    unsigned char *stored[3] = {NULL, NULL, NULL};
    unsigned char *mask = malloc(count);
    x3pio_buffers into = {.valid = CHANNEL(mask, X3PIO_UINT8)};
    x3pio_channel *slots[3] = {&into.x, &into.y, &into.z};
    for (size_t k = 0; k < 3; ++k)
    {
        if (!info.axes[k].incremental)
        {
            stored[k] = malloc(count * 8);
            *slots[k] = (x3pio_channel)CHANNEL(stored[k], info.axes[k].type);
        }
    }
    CHECK_OK(x3pio_read(reader, X3PIO_STORED, NULL, &into));

    const x3pio_write_options options = {text, 0};
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory_into(&info, &options, out, &writer));
    x3pio_const_buffers from = {.valid = CHANNEL(mask, X3PIO_UINT8)};
    x3pio_const_channel *targets[3] = {&from.x, &from.y, &from.z};
    for (size_t k = 0; k < 3; ++k)
    {
        if (stored[k] != NULL)
        {
            *targets[k] =
                (x3pio_const_channel)CHANNEL(stored[k], info.axes[k].type);
        }
    }
    CHECK_OK(x3pio_write(writer, X3PIO_STORED, &from, count));
    /* The files of vendors travel with the file, in the same revision. */
    if (revision == original)
    {
        copy_vendors(reader, writer);
    }
    CHECK_OK(x3pio_finish(writer));
    x3pio_writer_close(writer);
    for (size_t k = 0; k < 3; ++k)
    {
        free(stored[k]);
    }
    free(mask);
}

static void check_sample(const char *base, const expectation *e,
                         bool rewrite_it)
{
    char path[1100];
    snprintf(path, sizeof path, "%s/%s", base, e->path);
    const int before = failures;
    x3pio_reader *reader = NULL;
    const char *message = NULL;
    const x3pio_status opened = x3pio_open_file(path, NULL, &reader, &message);
    CHECK_STATUS(X3PIO_OK, opened);
    if (opened != X3PIO_OK)
    {
        fprintf(stderr, "  ^ %s: %s\n", e->path, message);
        return;
    }
    const x3pio_info *info = x3pio_reader_info(reader);
    CHECK_STRING(feature_name(info->feature), e->feature);
    CHECK(info->size[2] == e->layers);
    char shape[32];
    shape_of(info, shape, sizeof shape);
    CHECK_STRING(shape, e->shape);

    points p = {0};
    read_global(reader, &p);
    size_t valid = 0;
    double sum_x = 0;
    double sum_y = 0;
    double sum_z = 0;
    double z_first = NAN;
    double z_last = NAN;
    for (size_t i = 0; i < p.count; ++i)
    {
        if (!point_valid(&p, i))
        {
            continue;
        }
        ++valid;
        sum_x += p.x[i];
        sum_y += p.y[i];
        sum_z += p.z[i];
        z_first = isnan(z_first) ? p.z[i] : z_first;
        z_last = p.z[i];
    }
    CHECK(valid == e->valid);
    /* The sums add many numbers in an order of their own. */
    const double scale = (double)(p.count != 0 ? p.count : 1);
    CHECK(fabs(sum_x - e->sum_x) <= 1e-9 * (fabs(e->sum_x) + 1e-12 * scale));
    CHECK(fabs(sum_y - e->sum_y) <= 1e-9 * (fabs(e->sum_y) + 1e-12 * scale));
    CHECK(fabs(sum_z - e->sum_z) <= 1e-9 * (fabs(e->sum_z) + 1e-12 * scale));
    CHECK(near_relative(z_first, e->z_first, 1e-9));
    CHECK(near_relative(z_last, e->z_last, 1e-9));
    x3pio_reader_close(reader);

    if (rewrite_it)
    {
        for (int r = 0; r < 2; ++r)
        {
            for (int t = 0; t < 2; ++t)
            {
                const x3pio_revision revision =
                    r == 0 ? X3PIO_AMD1 : X3PIO_2017;
                CHECK_OK(x3pio_open_file(path, NULL, &reader, NULL));
                x3pio_buffer out;
                x3pio_buffer_init(&out);
                rewrite(reader, revision, t != 0, &out);
                x3pio_reader_close(reader);

                archive a = {0};
                CHECK(archive_unzip(&a, out.data, out.size));
                member *main = archive_find(&a, "main.xml");
                char error[200] = "";
                CHECK(main != NULL
                      && xsd_validate(schema_of(revision), main->data.data,
                                      main->data.size, error, sizeof error));
                if (error[0] != '\0')
                {
                    fprintf(stderr, "  ^ %s: %s\n", e->path, error);
                }
                archive_free(&a);

                x3pio_reader *copy = open_bytes(&out);
                points q = {0};
                read_global(copy, &q);
                CHECK(q.count == p.count);
                for (size_t i = 0; i < q.count && i < p.count; ++i)
                {
                    CHECK_SAME(q.z[i], p.z[i]);
                    /* Integers have no NaN: the x and y of a point that is
                     * not measured need not stay as they were. */
                    if (!isnan(p.z[i]))
                    {
                        CHECK_SAME(q.x[i], p.x[i]);
                        CHECK_SAME(q.y[i], p.y[i]);
                    }
                }
                points_free(&q);
                x3pio_reader_close(copy);
                x3pio_buffer_free(&out);
            }
        }
    }
    points_free(&p);
    if (failures != before)
    {
        fprintf(stderr, "  ^ in: %s\n", e->path);
    }
}

static void test_expectations(const char *base, const char *expected,
                              bool rewrite_it, size_t minimum)
{
    expectation *list = NULL;
    const size_t count = load_expectations(expected, &list);
    CHECK(count >= minimum);
    for (size_t i = 0; i < count; ++i)
    {
        check_sample(base, &list[i], rewrite_it);
    }
    free(list);
}

/* Every sample file has an expectation, and every expectation a file. */
static void test_expectations_are_complete(void)
{
#ifdef _WIN32
    return;
#else
    expectation *list = NULL;
    const size_t count = load_expectations(test_path("expected.txt"), &list);
    size_t found = 0;
    const char *folders[] = {"opengps", "samples/iso25178-72-2017",
                             "samples/iso25178-72-fdam1"};
    for (size_t f = 0; f < 3; ++f)
    {
        DIR *dir = opendir(test_path(folders[f]));
        CHECK(dir != NULL);
        if (dir == NULL)
        {
            continue;
        }
        struct dirent *entry = NULL;
        while ((entry = readdir(dir)) != NULL)
        {
            const size_t length = strlen(entry->d_name);
            if (length < 4 || strcmp(entry->d_name + length - 4, ".x3p") != 0)
            {
                continue;
            }
            char relative[300];
            snprintf(relative, sizeof relative, "%s/%s", folders[f],
                     entry->d_name);
            bool has = false;
            for (size_t i = 0; i < count; ++i)
            {
                has = has || strcmp(list[i].path, relative) == 0;
            }
            CHECK(has);
            if (!has)
            {
                fprintf(stderr, "  ^ no expectation for %s\n", relative);
            }
            ++found;
        }
        closedir(dir);
    }
    CHECK(found == count);
    free(list);
#endif
}

/* The main.xml example of Amd 1, wrapped in a container. */
static void test_standard_example(void)
{
    size_t size = 0;
    unsigned char *xml = read_test_file("opengps/iso25178-72-fdam1.xml", &size);
    CHECK(xml != NULL);
    if (xml == NULL)
    {
        return;
    }
    char error[200] = "";
    CHECK(
        xsd_validate("iso25178-72-fdam1.xsd", xml, size, error, sizeof error));
    archive a = {0};
    archive_put(&a, "main.xml", xml, size);
    archive_fix_checksum(&a);
    x3pio_buffer zip;
    x3pio_buffer_init(&zip);
    CHECK(archive_zip(&a, &zip));
    x3pio_reader *reader = open_bytes(&zip);
    const x3pio_info *info = x3pio_reader_info(reader);
    CHECK(info != NULL && info->revision == X3PIO_AMD1);
    CHECK(info->feature == X3PIO_SURFACE);
    CHECK(info->size[0] == 4 && info->size[1] == 4 && info->size[2] == 1);
    CHECK(equals(info->axes[0].increment, 1.6016e-6));
    CHECK(equals(info->transformation.rotation[0], 1.0));
    CHECK(info->metadata != NULL);
    CHECK_STRING(info->metadata->creator, "Name of measuring person");
    CHECK_STRING(info->metadata->serial, "12345abc");
    CHECK(info->metadata->probing == X3PIO_NON_CONTACTING);
    CHECK_STRING(info->metadata->comment,
                 "This is a user comment specific to this data set");
    char text[64];
    x3pio_time_format(&info->metadata->date, text, sizeof text);
    CHECK_STRING(text, "2007-04-30T13:58:02.6+02:00");
    double *z = read_heights_of(reader);
    CHECK(equals(z[0], 4.86219120804151E-0006));
    CHECK(isnan(z[7]));
    free(z);
    x3pio_reader_close(reader);
    archive_free(&a);
    x3pio_buffer_free(&zip);
    free(xml);
}

int main(void)
{
    test_expectations(X3PIO_TEST_DATA_DIR, test_path("expected.txt"), true, 30);
    test_expectations_are_complete();
    test_standard_example();

    /* Larger files of the developer, if the environment names a folder with an
     * expected.txt created by create_expected.py. */
    const char *local = getenv("X3PIO_LOCAL_SAMPLES");
    if (local != NULL && local[0] != '\0')
    {
        char expected[1100];
        snprintf(expected, sizeof expected, "%s/expected.txt", local);
        test_expectations(local, expected, false, 1);
    }
    else
    {
        printf("X3PIO_LOCAL_SAMPLES is not set: larger files skipped\n");
    }
    return finish_tests();
}
