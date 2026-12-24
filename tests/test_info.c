/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* The description of a file: its constructors and what a writer refuses before
 * it creates anything. */

#include "helpers.h"

#include <float.h>

static void test_constructors(void)
{
    const x3pio_info s = x3pio_surface(4, 3, 1e-6, 2e-6, X3PIO_FLOAT);
    CHECK(s.revision == X3PIO_AMD1 && s.feature == X3PIO_SURFACE);
    CHECK(s.size[0] == 4 && s.size[1] == 3 && s.size[2] == 1);
    CHECK(s.axes[0].incremental && s.axes[1].incremental);
    CHECK(!s.axes[2].incremental && s.axes[2].type == X3PIO_FLOAT);
    CHECK(equals(s.axes[0].increment, 1e-6));
    CHECK(equals(s.axes[1].increment, 2e-6));
    CHECK(equals(s.axes[2].increment, 1.0));
    CHECK(equals(s.transformation.rotation[0], 1.0));
    CHECK(s.metadata == NULL);
    const x3pio_info i = x3pio_profile(7, 1e-6, X3PIO_INT32);
    CHECK(i.feature == X3PIO_PROFILE && i.size[0] == 7 && i.size[1] == 1);
    CHECK(equals(i.axes[2].increment, X3PIO_AUTO_INCREMENT));
    const x3pio_info c = x3pio_point_cloud(5, X3PIO_DOUBLE);
    CHECK(c.feature == X3PIO_POINT_CLOUD && c.size[0] == 5);
    for (size_t k = 0; k < 3; ++k)
    {
        CHECK(!c.axes[k].incremental && equals(c.axes[k].increment, 1.0));
    }
    CHECK(x3pio_type_size(X3PIO_INT16) == 2);
    CHECK(x3pio_type_size(X3PIO_DOUBLE) == 8);
    CHECK(x3pio_type_size(X3PIO_UINT8) == 1);
    CHECK(x3pio_type_size((x3pio_type)9) == 0);
}

static void expect(const x3pio_info *info, x3pio_status status)
{
    x3pio_writer *writer = NULL;
    const char *message = NULL;
    CHECK_STATUS(status, x3pio_create_memory(info, NULL, &writer, &message));
    CHECK((status == X3PIO_OK) == (writer != NULL));
    CHECK((status == X3PIO_OK) == (message[0] == '\0'));
    x3pio_writer_close(writer);
}

#define REFUSED(change)                                                        \
    do                                                                         \
    {                                                                          \
        x3pio_info info = x3pio_surface(4, 3, 1e-6, 1e-6, X3PIO_FLOAT);        \
        change;                                                                \
        expect(&info, X3PIO_ERR_ARGUMENT);                                     \
    } while (0)

static void test_refused(void)
{
    const x3pio_info good = x3pio_surface(4, 3, 1e-6, 1e-6, X3PIO_FLOAT);
    expect(&good, X3PIO_OK);
    REFUSED(info.size[0] = 0);
    REFUSED(info.size[2] = 0);
    REFUSED(info.size[1] = SIZE_MAX / 2);
    REFUSED(info.feature = X3PIO_PROFILE);
    REFUSED(info.feature = X3PIO_POINT_CLOUD);
    REFUSED(info.feature = (x3pio_feature)9);
    REFUSED(info.revision = (x3pio_revision)9);
    REFUSED(info.axes[0].increment = 0.0);
    REFUSED(info.axes[0].increment = -1e-6);
    REFUSED(info.axes[1].increment = (double)NAN);
    REFUSED(info.axes[2].increment = (double)INFINITY);
    REFUSED(info.axes[2].increment = X3PIO_AUTO_INCREMENT);
    REFUSED(info.axes[2].type = X3PIO_UINT8);
    REFUSED(info.axes[2].incremental = true);
    /* A rotation that is none: zero, scaled, mirrored. */
    REFUSED(info.transformation.rotation[0] = 0.0);
    REFUSED(info.transformation.rotation[4] = 1.01);
    REFUSED(info.transformation.rotation[8] = -1.0);
    REFUSED(info.transformation.offset[1] = (double)NAN);
}

static void refused_metadata(x3pio_revision revision,
                             const x3pio_metadata *metadata,
                             x3pio_status status)
{
    x3pio_info info = x3pio_surface(4, 3, 1e-6, 1e-6, X3PIO_FLOAT);
    info.revision = revision;
    info.metadata = metadata;
    expect(&info, status);
}

static void test_metadata(void)
{
    x3pio_metadata m = base_metadata(X3PIO_AMD1);
    refused_metadata(X3PIO_AMD1, &m, X3PIO_OK);
    /* The revision of 2017 requires a calibration date; none is invented. */
    refused_metadata(X3PIO_2017, &m, X3PIO_ERR_ARGUMENT);
    m = base_metadata(X3PIO_2017);
    refused_metadata(X3PIO_2017, &m, X3PIO_OK);
    m.probing = X3PIO_PROBING_UNKNOWN;
    refused_metadata(X3PIO_AMD1, &m, X3PIO_ERR_ARGUMENT);
    m = base_metadata(X3PIO_AMD1);
    m.date.month = 13;
    refused_metadata(X3PIO_AMD1, &m, X3PIO_ERR_ARGUMENT);
    m = base_metadata(X3PIO_AMD1);
    m.comment = "not \xFF UTF-8";
    refused_metadata(X3PIO_AMD1, &m, X3PIO_ERR_ARGUMENT);
    /* Without a date the writer takes the time, and null texts are empty. */
    m = (x3pio_metadata){0};
    m.probing = X3PIO_SOFTWARE;
    x3pio_info info = x3pio_surface(1, 1, 1e-6, 1e-6, X3PIO_DOUBLE);
    info.metadata = &m;
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory_into(&info, NULL, &bytes, &writer));
    const double z = 1.0;
    const x3pio_const_buffers from = {.z = CHANNEL(&z, X3PIO_DOUBLE)};
    CHECK_OK(x3pio_write(writer, X3PIO_VIEW, &from, 1));
    CHECK_OK(x3pio_finish(writer));
    x3pio_writer_close(writer);
    x3pio_reader *reader = open_bytes(&bytes);
    const x3pio_metadata *read = x3pio_reader_info(reader)->metadata;
    CHECK(read != NULL && read->date.year >= 2026);
    CHECK_STRING(read->creator, "");
    CHECK(read->calibration_date.year == 0);
    x3pio_reader_close(reader);
    x3pio_buffer_free(&bytes);
}

static void test_options(void)
{
    const x3pio_info info = x3pio_surface(4, 3, 1e-6, 1e-6, X3PIO_FLOAT);
    static const int levels[2] = {-2, 10};
    for (size_t i = 0; i < 2; ++i)
    {
        const x3pio_write_options options = {false, levels[i]};
        x3pio_writer *writer = NULL;
        CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                     x3pio_create_memory(&info, &options, &writer, NULL));
        x3pio_writer_close(writer);
    }
    x3pio_writer *writer = NULL;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_create_memory(NULL, NULL, &writer, NULL));
    x3pio_writer_close(writer);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_create_memory(&info, NULL, NULL, NULL));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_create_file(NULL, &info, NULL, &writer, NULL));
    CHECK(writer == NULL);
}

int main(void)
{
    test_constructors();
    test_refused();
    test_metadata();
    test_options();
    return finish_tests();
}
