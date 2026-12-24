/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* Files on disk and in memory, the files of vendors, the compression of the
 * container, and the states of the handles. */

#include "byte_order.h"
#include "helpers.h"

#include <stdint.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* Removes a file by a path in UTF-8. On Windows the path of remove() is in the
 * code page of the system, so the path is converted first. */
static void remove_file(const char *path)
{
#ifdef _WIN32
    wchar_t wide[MAX_PATH];
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, MAX_PATH) > 0)
    {
        (void)_wremove(wide);
    }
#else
    (void)remove(path);
#endif
}

static x3pio_info base_info(x3pio_revision revision)
{
    x3pio_info info = x3pio_surface(4, 3, 1e-6, 1e-6, X3PIO_FLOAT);
    info.revision = revision;
    return info;
}

static const double heights[12] = {1e-7, 2e-7, 3e-7, 4e-7, 5e-7,   6e-7,
                                   7e-7, 8e-7, 9e-7, 1e-6, 1.1e-6, 1.2e-6};

static x3pio_status write_heights(x3pio_writer *writer, size_t first,
                                  size_t count)
{
    const x3pio_const_buffers from = {
        .z = CHANNEL(heights + first, X3PIO_DOUBLE)};
    return x3pio_write(writer, X3PIO_VIEW, &from, count);
}

static void finish_with_heights(x3pio_writer *writer)
{
    CHECK_OK(write_heights(writer, 0, 12));
    CHECK_OK(x3pio_finish(writer));
    x3pio_writer_close(writer);
}

static void check_heights(x3pio_reader *reader)
{
    double *back = read_heights_of(reader);
    for (size_t i = 0; i < 12; ++i)
    {
        CHECK_NEAR(back[i], heights[i], 1e-12);
    }
    free(back);
}

static void check_no_file(const char *path)
{
    FILE *probe = fopen(path, "rb");
    CHECK(probe == NULL);
    if (probe != NULL)
    {
        fclose(probe);
    }
}

static void expect_open(const char *path, x3pio_status status)
{
    x3pio_reader *reader = NULL;
    const char *message = NULL;
    CHECK_STATUS(status, x3pio_open_file(path, NULL, &reader, &message));
    CHECK(reader == NULL);
    CHECK(message != NULL && message[0] != '\0');
}

/* ---- disk and memory
 * ---------------------------------------------------------- */

static void test_disk(void)
{
    const char *path = "test_files_h\xC3\xA4llo.x3p"; /* a path in UTF-8 */
    remove_file(path);
    const x3pio_info info = base_info(X3PIO_AMD1);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_file(path, &info, NULL, &writer, NULL));
    finish_with_heights(writer);

    x3pio_reader *reader = NULL;
    CHECK_OK(x3pio_open_file(path, NULL, &reader, NULL));
    check_heights(reader);
    x3pio_reader_close(reader);

    /* The same file written to memory is the same bytes. */
    x3pio_buffer on_disk;
    x3pio_buffer in_memory;
    x3pio_buffer_init(&on_disk);
    x3pio_buffer_init(&in_memory);
    CHECK(read_whole_file(path, &on_disk));
    CHECK_OK(x3pio_create_memory_into(&info, NULL, &in_memory, &writer));
    finish_with_heights(writer);
    CHECK(on_disk.size == in_memory.size
          && memcmp(on_disk.data, in_memory.data, on_disk.size) == 0);

    /* A file that cannot be created creates nothing. */
    const char *message = NULL;
    CHECK_STATUS(X3PIO_ERR_IO,
                 x3pio_create_file("no/such/folder/file.x3p", &info, NULL,
                                   &writer, &message));
    CHECK_STRING(message, "The folder of the file does not exist");
    CHECK(writer == NULL);

    /* A description that cannot be written creates no file. */
    const char *copy = "test_files_copy.x3p";
    x3pio_info empty = info;
    empty.size[0] = 0;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_create_file(copy, &empty, NULL, &writer, NULL));
    CHECK(writer == NULL);
    check_no_file(copy);

    /* What cannot be opened. */
    expect_open("does/not/exist.x3p", X3PIO_ERR_IO);
    expect_open(".", X3PIO_ERR_IO);
    FILE *text = fopen(copy, "wb");
    if (text != NULL)
    {
        fputs("this is no zip file at all\n", text);
        fclose(text);
    }
    expect_open(copy, X3PIO_ERR_FORMAT);
    text = fopen(copy, "wb");
    if (text != NULL)
    {
        fclose(text);
    }
    expect_open(copy, X3PIO_ERR_FORMAT);
    remove_file(copy);

    x3pio_buffer_free(&on_disk);
    x3pio_buffer_free(&in_memory);
    remove_file(path);
}

#ifdef _WIN32
/* The same files by a path of wide characters, with letters outside the code
 * page and a character that needs a surrogate pair. */
static void test_wide_paths(void)
{
    static const wchar_t path[] = L"test_files_w\u00e4\u00f6 \U0001F600.x3p";
    static const char utf8[] =
        "test_files_w\xC3\xA4\xC3\xB6 \xF0\x9F\x98\x80.x3p";
    (void)_wremove(path);
    const x3pio_info info = base_info(X3PIO_AMD1);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_wfile(path, &info, NULL, &writer, NULL));
    finish_with_heights(writer);

    x3pio_reader *reader = NULL;
    CHECK_OK(x3pio_open_wfile(path, NULL, &reader, NULL));
    check_heights(reader);
    x3pio_reader_close(reader);

    /* The path in UTF-8 reaches the same file. */
    CHECK_OK(x3pio_open_file(utf8, NULL, &reader, NULL));
    check_heights(reader);
    x3pio_reader_close(reader);

    /* A surrogate without a partner is no text. */
    static const wchar_t lone[] = {L't', 0xD800, L'.', L'x', 0};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_open_wfile(lone, NULL, &reader, NULL));
    x3pio_reader_close(reader);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_open_wfile(path, NULL, NULL, NULL));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_open_wfile(NULL, NULL, &reader, NULL));
    CHECK_STATUS(X3PIO_ERR_IO,
                 x3pio_open_wfile(L"no such file.x3p", NULL, &reader, NULL));
    x3pio_reader_close(reader);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_create_wfile(lone, &info, NULL, &writer, NULL));
    x3pio_writer_close(writer);
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_create_wfile(path, &info, NULL, NULL, NULL));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_create_wfile(NULL, &info, NULL, &writer, NULL));
    (void)_wremove(path);
}
#endif

/* A file in memory: the writer holds the bytes until it is closed, they are the
 * bytes of the file on disk, and they open as they are. */
static void test_memory_writer(void)
{
    const x3pio_info info = base_info(X3PIO_AMD1);
    x3pio_writer *writer = NULL;
    const void *data = NULL;
    size_t size = 0;
    CHECK_OK(x3pio_create_memory(&info, NULL, &writer, NULL));
    /* Not finished. */
    CHECK_STATUS(X3PIO_ERR_STATE, x3pio_memory(writer, &data, &size));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_memory(NULL, &data, &size));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_memory(writer, NULL, &size));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_memory(writer, &data, NULL));
    CHECK_OK(write_heights(writer, 0, 12));
    CHECK_OK(x3pio_finish(writer));
    CHECK_OK(x3pio_memory(writer, &data, &size));
    CHECK(data != NULL && size > 0);

    /* The bytes are those of a file written to disk. */
    const char *path = "test_files_memory.x3p";
    x3pio_writer *to_disk = NULL;
    CHECK_OK(x3pio_create_file(path, &info, NULL, &to_disk, NULL));
    CHECK_OK(write_heights(to_disk, 0, 12));
    CHECK_OK(x3pio_finish(to_disk));
    const void *none = NULL;
    size_t nothing = 0;
    CHECK_STATUS(X3PIO_ERR_STATE, x3pio_memory(to_disk, &none, &nothing));
    x3pio_writer_close(to_disk);
    x3pio_buffer on_disk;
    x3pio_buffer_init(&on_disk);
    CHECK(read_whole_file(path, &on_disk));
    remove_file(path);
    CHECK(data != NULL && size == on_disk.size
          && memcmp(data, on_disk.data, size) == 0);

    /* And they open as they are, in memory, while the writer lives. */
    x3pio_reader *reader = NULL;
    CHECK_OK(x3pio_open_memory(data, size, NULL, &reader, NULL));
    check_heights(reader);
    x3pio_reader_close(reader);

    /* A file that is cut short is no file. */
    CHECK_STATUS(X3PIO_ERR_FORMAT,
                 x3pio_open_memory(data, size / 2, NULL, &reader, NULL));
    x3pio_reader_close(reader);
    x3pio_writer_close(writer);
    x3pio_buffer_free(&on_disk);
}

/* A member that is far below 4 GiB has the plain header of a zip file, so that
 * a reader that does not know Zip64 or the data descriptor reads it: the
 * version is 2.0, the sizes and the checksum are in the header, and no field of
 * extra data holds Zip64 sizes. */
static void test_plain_headers(void)
{
    const x3pio_info info = base_info(X3PIO_AMD1);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory(&info, NULL, &writer, NULL));
    CHECK_OK(write_heights(writer, 0, 12));
    CHECK_OK(x3pio_finish(writer));
    const void *data = NULL;
    size_t size = 0;
    CHECK_OK(x3pio_memory(writer, &data, &size));
    const unsigned char *bytes = data;
    size_t headers = 0;
    for (size_t at = 0; at + 30 <= size; ++at)
    {
        if (memcmp(bytes + at, "PK\3\4", 4) != 0)
        {
            continue;
        }
        ++headers;
        const unsigned version = bytes[at + 4] | (unsigned)bytes[at + 5] << 8U;
        const unsigned flags = bytes[at + 6] | (unsigned)bytes[at + 7] << 8U;
        const size_t name = bytes[at + 26] | (size_t)bytes[at + 27] << 8U;
        const size_t extra = bytes[at + 28] | (size_t)bytes[at + 29] << 8U;
        CHECK(version == 20);
        CHECK((flags & 8U) == 0);
        size_t field = at + 30 + name;
        while (field + 4 <= at + 30 + name + extra)
        {
            const unsigned id = bytes[field] | (unsigned)bytes[field + 1] << 8U;
            CHECK(id != 1);
            field += 4 + (bytes[field + 2] | (size_t)bytes[field + 3] << 8U);
        }
        /* The compressed size is in the header, not behind the bytes. */
        CHECK(bytes[at + 18] != 0 || bytes[at + 19] != 0);
    }
    CHECK(headers >= 3);
    x3pio_writer_close(writer);
}

/* ---- the files of vendors
 * --------------------------------------------------------- */

static const unsigned char vendor_bytes[] =
    "settings of the instrument\nlevel=3\n";

static x3pio_status add(x3pio_writer *writer, const char *id, const char *text)
{
    return x3pio_vendor_add(writer, id, text, strlen(text));
}

/* The file of an identifier holds the text. */
static void check_vendor(x3pio_reader *reader, const char *id,
                         const void *expected, size_t expected_size)
{
    unsigned char content[64];
    size_t size = 0;
    CHECK_OK(x3pio_vendor_read(reader, id, content, sizeof content, &size));
    CHECK(size == expected_size
          && memcmp(content, expected, expected_size) == 0);
}

static void check_listed(x3pio_reader *reader, const char *const *ids,
                         size_t count)
{
    CHECK(x3pio_vendor_count(reader) == count);
    for (size_t i = 0; i < count; ++i)
    {
        CHECK_STRING(x3pio_vendor_id(reader, i), ids[i]);
    }
    CHECK(x3pio_vendor_id(reader, count) == NULL);
}

/* The additions that no revision allows. */
static void check_refusals(x3pio_writer *writer)
{
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, add(NULL, "http://a.b/c", "x"));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, add(writer, NULL, "x"));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_vendor_add(writer, "http://a.b/c", NULL, 1));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_vendor_add(writer, "  ", NULL, 0));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, add(writer, "  ", "x"));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, add(writer, "http://a.b/../escape", "x"));
}

static void test_vendor_files_amd1(void)
{
    const x3pio_info info = base_info(X3PIO_AMD1);
    x3pio_writer *writer = NULL;
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    CHECK_OK(x3pio_create_memory_into(&info, NULL, &bytes, &writer));
    CHECK_OK(x3pio_vendor_add(writer, "http://www.vendor.com/my/a.xml",
                              vendor_bytes, sizeof vendor_bytes));
    CHECK_OK(add(writer, "http://other.org/thumb.png", "PNG"));
    CHECK_OK(x3pio_vendor_add(writer, "http://empty.net/nothing", "", 0));
    /* An identifier without a file, such as a bare domain name. */
    CHECK_OK(x3pio_vendor_add(writer, "http://nofile.org", NULL, 0));
    /* An identifier that has no file yet takes it later. */
    CHECK_OK(x3pio_vendor_add(writer, "http://late.net/f.txt", NULL, 0));
    CHECK_OK(add(writer, "http://late.net/f.txt", "L"));
    check_refusals(writer);
    /* What only Amd 1 refuses. */
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 add(writer, "http://www.vendor.com/my/a.xml", "x"));
    CHECK_STRING(x3pio_writer_message(writer),
                 "The vendor id is registered already");
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_vendor_add(writer, "http://nofile.org", NULL, 0));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, add(writer, "http://a..b/c", "x"));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, add(writer, "http://host.net", "x"));
    /* A domain name has no user name and no port. */
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, add(writer, "http://host:8080/c", "x"));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, add(writer, "http://user@host/c", "x"));
    /* A name is a file or a folder, not both. */
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 add(writer, "http://www.vendor.com/my", "x"));
    CHECK_STRING(x3pio_writer_message(writer),
                 "The name would be both a file and a folder of the container");
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 add(writer, "http://www.vendor.com/my/a.xml/b", "x"));
    CHECK_OK(write_heights(writer, 0, 12));
    CHECK_OK(x3pio_finish(writer));
    CHECK_STATUS(X3PIO_ERR_STATE, add(writer, "http://a.b/late", "x"));
    x3pio_writer_close(writer);

    archive a = {0};
    CHECK(archive_unzip(&a, bytes.data, bytes.size));
    member *first = archive_find(&a, "www/vendor/com/my/a.xml");
    CHECK(first != NULL && first->data.size == sizeof vendor_bytes
          && memcmp(first->data.data, vendor_bytes, sizeof vendor_bytes) == 0);
    CHECK(first != NULL && first->method == 8);
    CHECK(archive_find(&a, "other/org/thumb.png") != NULL);
    CHECK(archive_find(&a, "empty/net/nothing") != NULL);
    CHECK(archive_find(&a, "late/net/f.txt") != NULL);
    char error[100];
    member *main = archive_find(&a, "main.xml");
    CHECK(main != NULL
          && xsd_validate("iso25178-72-fdam1.xsd", main->data.data,
                          main->data.size, error, sizeof error));
    archive_free(&a);

    x3pio_reader *reader = open_bytes(&bytes);
    static const char *const ids[5] = {
        "http://www.vendor.com/my/a.xml", "http://other.org/thumb.png",
        "http://empty.net/nothing", "http://nofile.org",
        "http://late.net/f.txt"};
    check_listed(reader, ids, 5);
    CHECK(x3pio_vendor_count(NULL) == 0);
    CHECK(x3pio_vendor_id(NULL, 0) == NULL);

    /* A file by its identifier: the size first, then the bytes. */
    size_t size = 0;
    CHECK_STATUS(X3PIO_ERR_RANGE,
                 x3pio_vendor_read(reader, ids[0], NULL, 0, &size));
    CHECK(size == sizeof vendor_bytes);
    check_vendor(reader, ids[0], vendor_bytes, sizeof vendor_bytes);
    check_vendor(reader, ids[1], "PNG", 3);
    check_vendor(reader, ids[2], "", 0);
    check_vendor(reader, ids[4], "L", 1);
    unsigned char content[64];
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_vendor_read(reader, ids[3], content,
                                                       sizeof content, &size));
    CHECK_STRING(x3pio_reader_message(reader),
                 "The vendor id names no file of the container");
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_vendor_read(reader, "http://not.registered/x", content,
                                   sizeof content, &size));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_vendor_read(reader, NULL, content,
                                                       sizeof content, &size));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_vendor_read(reader, ids[1], NULL, 5, &size));
    CHECK_STATUS(X3PIO_ERR_RANGE,
                 x3pio_vendor_read(reader, ids[0], content, 4, &size));
    check_heights(reader);
    CHECK_OK(x3pio_verify(reader));
    x3pio_reader_close(reader);
    x3pio_buffer_free(&bytes);
}

/* Identifiers that name the same file share it if the content is the same. */
static void test_vendor_rules(void)
{
    const x3pio_info info = base_info(X3PIO_AMD1);
    x3pio_writer *writer = NULL;
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    CHECK_OK(x3pio_create_memory_into(&info, NULL, &bytes, &writer));
    CHECK_OK(add(writer, "http://a.b/c", "same"));
    /* The scheme is not part of the name. */
    CHECK_OK(add(writer, "https://a.b/c", "same"));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, add(writer, "ftp://a.b/c", "other"));
    CHECK_STRING(x3pio_writer_message(writer),
                 "The container has a file of that name already");
    finish_with_heights(writer);

    archive a = {0};
    CHECK(archive_unzip(&a, bytes.data, bytes.size));
    CHECK(a.count == 4);
    CHECK(archive_find(&a, "a/b/c") != NULL);
    archive_free(&a);
    x3pio_reader *reader = open_bytes(&bytes);
    check_vendor(reader, "http://a.b/c", "same", 4);
    check_vendor(reader, "https://a.b/c", "same", 4);
    x3pio_reader_close(reader);

    /* A file of the first revision whose points are text: a member with the
     * name of the binary file belongs to the format, not to the vendor. */
    const x3pio_info old = base_info(X3PIO_2017);
    const x3pio_write_options options = {true, 0};
    x3pio_buffer text;
    x3pio_buffer_init(&text);
    CHECK_OK(x3pio_create_memory_into(&old, &options, &text, &writer));
    CHECK_OK(x3pio_vendor_add(writer, "http://www.vendor.com/x", NULL, 0));
    CHECK_OK(write_heights(writer, 0, 5));
    /* While main.xml is being written. */
    CHECK_OK(add(writer, "http://www.vendor.com/x/settings.ini", "a=1\n"));
    CHECK_OK(write_heights(writer, 5, 7));
    CHECK_OK(x3pio_finish(writer));
    x3pio_writer_close(writer);
    CHECK(archive_unzip(&a, text.data, text.size));
    archive_put(&a, "bindata/data.bin", "stale", 5);
    archive_put(&a, "bindata/valid.bin", "stale", 5);
    x3pio_buffer changed;
    x3pio_buffer_init(&changed);
    CHECK(archive_zip(&a, &changed));
    archive_free(&a);
    reader = open_bytes(&changed);
    static const char *const ids[2] = {"http://www.vendor.com/x",
                                       "http://www.vendor.com/x/settings.ini"};
    check_listed(reader, ids, 2);
    x3pio_reader_close(reader);
    x3pio_buffer_free(&changed);
    x3pio_buffer_free(&text);
    x3pio_buffer_free(&bytes);
}

static void test_vendor_files_2017(void)
{
    const x3pio_info info = base_info(X3PIO_2017);
    x3pio_writer *writer = NULL;
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    CHECK_OK(x3pio_create_memory_into(&info, NULL, &bytes, &writer));
    /* The vendor, with a path of its own. */
    CHECK_OK(x3pio_vendor_add(writer, "http://www.vendor.com/x", NULL, 0));
    CHECK_OK(add(writer, "http://www.vendor.com/x/settings.ini", "a=1\n"));
    CHECK_OK(add(writer, "http://www.vendor.com/x/extra/data.bin", "01234"));
    /* The vendor itself, again. */
    CHECK_OK(x3pio_vendor_add(writer, "http://www.vendor.com/x", NULL, 0));
    check_refusals(writer);
    /* What only the first revision refuses: a second vendor. */
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 add(writer, "http://other.org/y/third.txt", "x"));
    CHECK_STRING(x3pio_writer_message(writer),
                 "ISO 25178-72:2017 allows one vendor id for all files");
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_vendor_add(writer, "http://other.org/y", NULL, 0));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 add(writer, "http://www.vendor.com/x/settings.ini", "x"));
    /* A name is a file or a folder, not both. */
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 add(writer, "http://www.vendor.com/x/extra", "x"));
    /* The path is the name in the container here, so the files of the format
     * are taken. */
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 add(writer, "http://www.vendor.com/x/main.xml", "x"));
    CHECK_STRING(x3pio_writer_message(writer),
                 "The name is one that the format uses");
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 add(writer, "http://www.vendor.com/x/bindata\\data.bin", "x"));
    finish_with_heights(writer);

    archive a = {0};
    CHECK(archive_unzip(&a, bytes.data, bytes.size));
    char error[100];
    member *main = archive_find(&a, "main.xml");
    CHECK(main != NULL
          && xsd_validate("iso25178-72-2017.xsd", main->data.data,
                          main->data.size, error, sizeof error));
    CHECK(archive_find(&a, "settings.ini") != NULL);
    archive_free(&a);

    /* Every file that is not part of the format belongs to the vendor. */
    x3pio_reader *reader = open_bytes(&bytes);
    static const char *const ids[3] = {
        "http://www.vendor.com/x", "http://www.vendor.com/x/settings.ini",
        "http://www.vendor.com/x/extra/data.bin"};
    check_listed(reader, ids, 3);
    check_vendor(reader, ids[1], "a=1\n", 4);
    check_vendor(reader, ids[2], "01234", 5);
    unsigned char content[8];
    size_t size = 0;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_vendor_read(reader, ids[0], content,
                                                       sizeof content, &size));
    x3pio_reader_close(reader);
    x3pio_buffer_free(&bytes);

    /* Without the vendor being named first it ends at the host name. */
    x3pio_buffer_init(&bytes);
    CHECK_OK(x3pio_create_memory_into(&info, NULL, &bytes, &writer));
    CHECK_OK(add(writer, "http://www.vendor.com/x/settings.ini", "a=1\n"));
    finish_with_heights(writer);
    CHECK(archive_unzip(&a, bytes.data, bytes.size));
    CHECK(archive_find(&a, "x/settings.ini") != NULL);
    archive_free(&a);
    reader = open_bytes(&bytes);
    static const char *const split[2] = {
        "http://www.vendor.com", "http://www.vendor.com/x/settings.ini"};
    check_listed(reader, split, 2);
    x3pio_reader_close(reader);
    x3pio_buffer_free(&bytes);
}

/* ---- compression
 * --------------------------------------------------------------------- */

static size_t file_size_with(int level, archive *a)
{
    const x3pio_info info = x3pio_surface(200, 200, 1e-6, 1e-6, X3PIO_DOUBLE);
    double *z = malloc(200 * 200 * sizeof *z);
    for (size_t i = 0; i < 200 * 200; ++i)
    {
        z[i] = 1e-7 * (double)((i / 200) % 7);
    }
    const x3pio_write_options options = {false, level};
    const x3pio_const_buffers from = {.z = CHANNEL(z, X3PIO_DOUBLE)};
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory_into(&info, &options, &bytes, &writer));
    CHECK_OK(x3pio_write(writer, X3PIO_VIEW, &from, 200 * 200));
    CHECK_OK(x3pio_finish(writer));
    x3pio_writer_close(writer);
    const size_t size = bytes.size;
    if (a != NULL)
    {
        CHECK(archive_unzip(a, bytes.data, bytes.size));
    }
    x3pio_buffer_free(&bytes);
    free(z);
    return size;
}

static void test_compression(void)
{
    archive stored = {0};
    archive deflated = {0};
    const size_t stored_size = file_size_with(X3PIO_UNCOMPRESSED, &stored);
    const size_t default_size = file_size_with(0, &deflated);
    const size_t fast_size = file_size_with(1, NULL);
    const size_t best_size = file_size_with(9, NULL);
    for (size_t i = 0; i < stored.count; ++i)
    {
        CHECK(stored.items[i].method == 0);
    }
    for (size_t i = 0; i < deflated.count; ++i)
    {
        CHECK(deflated.items[i].method == 8);
    }
    CHECK(stored_size > 200 * 200 * 8);
    CHECK(default_size < stored_size / 4);
    CHECK(best_size <= fast_size);
    CHECK(best_size <= default_size + 16);
    archive_free(&stored);
    archive_free(&deflated);
}

/* ---- the states of the handles
 * ------------------------------------------------------- */

static void test_reader_states(void)
{
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    file_spec spec = default_spec();
    create_base_file(&spec, &bytes);
    x3pio_reader *reader = NULL;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_open_memory(bytes.data, bytes.size, NULL, NULL, NULL));
    const char *message = NULL;
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_open_memory(NULL, 5, NULL, &reader, &message));
    CHECK(reader == NULL);
    CHECK_STRING(message, "A pointer is null");
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_open_file(NULL, NULL, &reader, NULL));
    CHECK_STRING(x3pio_reader_message(NULL), "");
    CHECK(x3pio_reader_info(NULL) == NULL);

    /* An opening that failed leaves nothing to close. */
    double z[12];
    const x3pio_buffers into = {.z = CHANNEL(z, X3PIO_DOUBLE)};
    CHECK_STATUS(X3PIO_ERR_FORMAT,
                 x3pio_open_memory("not a zip", 9, NULL, &reader, &message));
    CHECK(reader == NULL && message[0] != '\0');
    x3pio_reader_close(NULL);

    /* A mistake of the arguments changes nothing. */
    reader = open_bytes(&bytes);
    CHECK_STRING(x3pio_reader_message(reader), "");
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_read(NULL, X3PIO_VIEW, NULL, &into));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_read(reader, X3PIO_VIEW, NULL, NULL));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_read(reader, (x3pio_values)7, NULL, &into));
    const x3pio_buffers none = {0};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_read(reader, X3PIO_VIEW, NULL, &none));
    static const x3pio_region outside[3] = {
        {{0, 0, 0}, {5, 1, 1}}, {{0, 3, 0}, {4, 1, 1}}, {{0, 0, 0}, {0, 1, 1}}};
    for (size_t i = 0; i < 3; ++i)
    {
        CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                     x3pio_read(reader, X3PIO_VIEW, &outside[i], &into));
    }
    int16_t counts[12];
    const x3pio_buffers wrong_type = {.z = CHANNEL(counts, X3PIO_INT16)};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_read(reader, X3PIO_VIEW, NULL, &wrong_type));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_read(reader, X3PIO_STORED, NULL, &wrong_type));
    const x3pio_buffers stored_x = {.x = CHANNEL(z, X3PIO_DOUBLE)};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_read(reader, X3PIO_STORED, NULL, &stored_x));
    const x3pio_buffers overlapping = {.z = {z, X3PIO_DOUBLE, {4, 0, 0}}};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_read(reader, X3PIO_VIEW, NULL, &overlapping));
    /* The file is read again and again. */
    check_heights(reader);
    check_heights(reader);
    x3pio_reader_close(reader);
    x3pio_buffer_free(&bytes);
}

static void test_writer_states(void)
{
    x3pio_info info = base_info(X3PIO_AMD1);
    x3pio_writer *writer = NULL;
    CHECK_STRING(x3pio_writer_message(NULL), "");
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_finish(NULL));
    const double *const zeros = heights;
    const x3pio_const_buffers from = {.z = CHANNEL(zeros, X3PIO_DOUBLE)};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_write(NULL, X3PIO_VIEW, &from, 12));

    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    CHECK_OK(x3pio_create_memory_into(&info, NULL, &bytes, &writer));
    writer->chunk = 3;
    CHECK_STRING(x3pio_writer_message(writer), "");
    /* The description was copied: a change of it has no effect. */
    info.size[0] = 9;

    /* Points are missing. */
    CHECK_STATUS(X3PIO_ERR_STATE, x3pio_finish(writer));
    CHECK_STRING(x3pio_writer_message(writer),
                 "Not all points of the file were written");
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_write(writer, X3PIO_VIEW, &from, 16));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT, x3pio_write(writer, X3PIO_VIEW, NULL, 4));
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_write(writer, (x3pio_values)7, &from, 4));
    CHECK_OK(x3pio_write(writer, X3PIO_VIEW, &from, 0));
    CHECK_OK(write_heights(writer, 0, 4));
    /* Buffers that do not fit the file. */
    const x3pio_const_buffers nothing = {0};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_write(writer, X3PIO_VIEW, &nothing, 4));
    const x3pio_const_buffers stored_x = {.x = from.z, .z = from.z};
    CHECK_STATUS(X3PIO_ERR_ARGUMENT,
                 x3pio_write(writer, X3PIO_STORED, &stored_x, 4));
    CHECK_OK(write_heights(writer, 4, 8));
    CHECK_OK(x3pio_finish(writer));
    CHECK_STATUS(X3PIO_ERR_STATE, x3pio_finish(writer));
    CHECK_STATUS(X3PIO_ERR_STATE, write_heights(writer, 0, 4));
    x3pio_writer_close(writer);
    x3pio_writer_close(NULL);

    /* A file that was written is read. */
    x3pio_reader *reader = open_bytes(&bytes);
    CHECK(x3pio_reader_info(reader)->size[0] == 4);
    check_heights(reader);
    x3pio_reader_close(reader);
    x3pio_buffer_free(&bytes);
}

/* The first occurrence of bytes, or null. */
static unsigned char *find_bytes(x3pio_buffer *in, const void *bytes,
                                 size_t size)
{
    for (size_t i = 0; i + size <= in->size; ++i)
    {
        if (memcmp(in->data + i, bytes, size) == 0)
        {
            return in->data + i;
        }
    }
    return NULL;
}

/* A file that is damaged: only what is damaged is lost. */
static void test_damage(void)
{
    const x3pio_info info = base_info(X3PIO_AMD1);
    const x3pio_write_options options = {false, X3PIO_UNCOMPRESSED};
    static const char pattern[] = "VENDOR-PATTERN-0123456789";
    static const char id[] = "http://www.vendor.com/pattern.txt";
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    x3pio_writer *writer = NULL;
    CHECK_OK(x3pio_create_memory_into(&info, &options, &bytes, &writer));
    CHECK_OK(add(writer, id, pattern));
    finish_with_heights(writer);

    /* A byte of the file of the vendor is changed. */
    x3pio_buffer damaged;
    x3pio_buffer_init(&damaged);
    x3pio_buffer_append(&damaged, bytes.data, bytes.size);
    unsigned char *hit = find_bytes(&damaged, pattern, strlen(pattern));
    CHECK(hit != NULL);
    if (hit != NULL)
    {
        hit[5] ^= 0x55;
        x3pio_reader *reader = open_bytes(&damaged);
        check_heights(reader);
        unsigned char content[64];
        size_t size = 0;
        CHECK_STATUS(
            X3PIO_ERR_FORMAT,
            x3pio_vendor_read(reader, id, content, sizeof content, &size));
        CHECK_STATUS(X3PIO_ERR_FORMAT, x3pio_verify(reader));
        x3pio_reader_close(reader);
    }

    /* A byte of the points is changed: the vendor file is still read. */
    damaged.size = 0;
    x3pio_buffer_append(&damaged, bytes.data, bytes.size);
    /* The points are little-endian floats in the file. */
    unsigned char needle[4];
    x3pio_store_float(needle, (float)heights[0]);
    unsigned char *where = find_bytes(&damaged, needle, sizeof needle);
    CHECK(where != NULL);
    if (where != NULL)
    {
        where[0] ^= 0x01;
        x3pio_reader *reader = open_bytes(&damaged);
        check_vendor(reader, id, pattern, strlen(pattern));
        double back[12];
        const x3pio_buffers into = {.z = CHANNEL(back, X3PIO_DOUBLE)};
        const x3pio_status status = x3pio_read(reader, X3PIO_VIEW, NULL, &into);
        CHECK(status == X3PIO_ERR_FORMAT || status == X3PIO_ERR_CHECKSUM);
        /* The reader reads on, and finds the damage again. */
        CHECK_STATUS(status, x3pio_read(reader, X3PIO_VIEW, NULL, &into));
        x3pio_reader_close(reader);
    }
    x3pio_buffer_free(&damaged);
    x3pio_buffer_free(&bytes);
}

int main(void)
{
    test_disk();
#ifdef _WIN32
    test_wide_paths();
#endif
    test_memory_writer();
    test_plain_headers();
    test_vendor_files_amd1();
    test_vendor_files_2017();
    test_vendor_rules();
    test_compression();
    test_reader_states();
    test_writer_states();
    test_damage();
    return finish_tests();
}
