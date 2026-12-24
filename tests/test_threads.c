/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/* Threads read and write different files, or read the same one, at the same
 * time, each with handles of its own. The library keeps no state of its own. */

#include "helpers.h"

#include "timestamp.h"

#include <locale.h>
#include <pthread.h>
#include <stdint.h>
#include <string.h>

#define THREADS 8
#define ROUNDS 12

/* The heights that thread n writes. */
static void heights_of(int n, double *z)
{
    for (size_t i = 0; i < 40 * 30; ++i)
    {
        z[i] = 1e-6 * sin(0.01 * (double)i * (double)(n + 1));
    }
    z[17 + (size_t)n] = NAN;
}

/* Builds the file of thread n. It checks nothing with the harness, which counts
 * in variables that the threads share. */
static bool build(int n, bool text, x3pio_buffer *out)
{
    static const x3pio_type types[4] = {X3PIO_FLOAT, X3PIO_DOUBLE, X3PIO_INT16,
                                        X3PIO_INT32};
    double *z = malloc(40 * 30 * sizeof *z);
    if (z == NULL)
    {
        return false;
    }
    x3pio_info info = x3pio_surface(40, 30, 1e-6, 1e-6, types[n % 4]);
    x3pio_metadata metadata = {0};
    metadata.date = (x3pio_time){2026, 3, 4, 12, 30, n, 0, true, 60};
    metadata.probing = X3PIO_SOFTWARE;
    metadata.comment = "decimal 1.5 and more";
    info.metadata = &metadata;
    heights_of(n, z);
    const x3pio_write_options options = {text, 0};
    const x3pio_const_buffers from = {.z = CHANNEL(z, X3PIO_DOUBLE)};
    x3pio_writer *writer = NULL;
    const bool ok =
        x3pio_create_memory_into(&info, &options, out, &writer) == X3PIO_OK
        && x3pio_write(writer, X3PIO_VIEW, &from, 40 * 30) == X3PIO_OK
        && x3pio_finish(writer) == X3PIO_OK;
    x3pio_writer_close(writer);
    free(z);
    return ok;
}

/* Reads the heights of an open file and compares them with those of thread n.
 */
static bool heights_match(x3pio_reader *reader, int n)
{
    double *z = malloc(40 * 30 * sizeof *z);
    double *want = malloc(40 * 30 * sizeof *want);
    const x3pio_buffers into = {.z = CHANNEL(z, X3PIO_DOUBLE)};
    bool ok = z != NULL && want != NULL
              && x3pio_read(reader, X3PIO_VIEW, NULL, &into) == X3PIO_OK;
    if (ok)
    {
        heights_of(n, want);
        for (size_t i = 0; i < 40 * 30; ++i)
        {
            /* Integers round to within half a step of the range. */
            ok = ok && isnan(want[i]) == isnan(z[i])
                 && (isnan(want[i]) || fabs(want[i] - z[i]) <= 2e-10);
        }
    }
    free(z);
    free(want);
    return ok;
}

static bool same(const x3pio_buffer *a, const x3pio_buffer *b)
{
    return a->size == b->size && memcmp(a->data, b->data, a->size) == 0;
}

typedef struct job
{
    const x3pio_buffer *expected; /* the file that the thread must produce */
    const char *path;
    int n;
    bool ok;
} job;

static void *write_and_read(void *argument)
{
    job *j = argument;
    j->ok = true;
    for (int round = 0; round < ROUNDS; ++round)
    {
        const bool text = round % 2 != 0;
        x3pio_buffer out;
        x3pio_buffer_init(&out);
        if (!build(j->n, text, &out))
        {
            j->ok = false;
        }
        if (!text && !same(&out, j->expected))
        {
            j->ok = false;
        }
        x3pio_reader *reader = NULL;
        if (x3pio_open_memory(out.data, out.size, NULL, &reader, NULL)
                != X3PIO_OK
            || !heights_match(reader, j->n))
        {
            j->ok = false;
        }
        x3pio_reader_close(reader);
        /* A file of its own on disk. */
        const x3pio_info info = x3pio_surface(4, 3, 1e-6, 1e-6, X3PIO_FLOAT);
        float z[12] = {0};
        const x3pio_const_buffers from = {.z = CHANNEL(z, X3PIO_FLOAT)};
        x3pio_writer *writer = NULL;
        if (x3pio_create_file(j->path, &info, NULL, &writer, NULL) != X3PIO_OK
            || x3pio_write(writer, X3PIO_VIEW, &from, 12) != X3PIO_OK
            || x3pio_finish(writer) != X3PIO_OK)
        {
            j->ok = false;
        }
        x3pio_writer_close(writer);
        x3pio_reader *again = NULL;
        if (x3pio_open_file(j->path, NULL, &again, NULL) != X3PIO_OK)
        {
            j->ok = false;
        }
        x3pio_reader_close(again);
        remove(j->path);
        x3pio_buffer_free(&out);
    }
    return NULL;
}

static void test_different_files(void)
{
    x3pio_buffer expected[THREADS];
    job jobs[THREADS];
    char paths[THREADS][64];
    for (int n = 0; n < THREADS; ++n)
    {
        x3pio_buffer_init(&expected[n]);
        CHECK(build(n, false, &expected[n]));
        snprintf(paths[n], sizeof paths[n], "test_threads_%d.x3p", n);
        jobs[n] = (job){&expected[n], paths[n], n, false};
    }
    pthread_t threads[THREADS];
    for (int n = 0; n < THREADS; ++n)
    {
        CHECK(pthread_create(&threads[n], NULL, write_and_read, &jobs[n]) == 0);
    }
    for (int n = 0; n < THREADS; ++n)
    {
        pthread_join(threads[n], NULL);
        CHECK(jobs[n].ok);
        x3pio_buffer_free(&expected[n]);
    }
}

typedef struct shared
{
    const x3pio_buffer *bytes;
    const char *path;
    bool from_file;
    bool ok;
} shared;

static void *read_shared(void *argument)
{
    shared *s = argument;
    s->ok = true;
    for (int round = 0; round < ROUNDS * 4; ++round)
    {
        x3pio_reader *reader = NULL;
        const x3pio_status opened =
            s->from_file ? x3pio_open_file(s->path, NULL, &reader, NULL)
                         : x3pio_open_memory(s->bytes->data, s->bytes->size,
                                             NULL, &reader, NULL);
        if (opened != X3PIO_OK || !heights_match(reader, 1))
        {
            s->ok = false;
        }
        x3pio_reader_close(reader);
    }
    return NULL;
}

static void test_same_file(void)
{
    x3pio_buffer bytes;
    x3pio_buffer_init(&bytes);
    CHECK(build(1, false, &bytes));
    const char *path = "test_threads_shared.x3p";
    FILE *file = fopen(path, "wb");
    CHECK(file != NULL);
    if (file != NULL)
    {
        fwrite(bytes.data, 1, bytes.size, file);
        fclose(file);
    }
    shared jobs[THREADS];
    pthread_t threads[THREADS];
    for (int n = 0; n < THREADS; ++n)
    {
        jobs[n] = (shared){&bytes, path, n % 2 == 0, false};
        CHECK(pthread_create(&threads[n], NULL, read_shared, &jobs[n]) == 0);
    }
    for (int n = 0; n < THREADS; ++n)
    {
        pthread_join(threads[n], NULL);
        CHECK(jobs[n].ok);
    }
    remove(path);
    x3pio_buffer_free(&bytes);
}

static void *clock_and_text(void *argument)
{
    bool *ok = argument;
    *ok = true;
    for (int i = 0; i < 200; ++i)
    {
        x3pio_time now;
        if (x3pio_time_now(&now) != X3PIO_OK || now.year < 2026)
        {
            *ok = false;
        }
        char text[64];
        if (x3pio_time_format(&now, text, sizeof text) == 0)
        {
            *ok = false;
        }
    }
    return NULL;
}

/* Text is read and written the same whatever the locale says. */
static void test_locale(void)
{
    x3pio_buffer in_c;
    x3pio_buffer_init(&in_c);
    CHECK(build(2, true, &in_c));

    const char *old = setlocale(LC_ALL, NULL);
    char saved[64];
    snprintf(saved, sizeof saved, "%s", old != NULL ? old : "C");
    const char *locales[] = {"de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8",
                             "de_DE", "de_AT.UTF-8"};
    bool set = false;
    for (size_t i = 0; i < 5 && !set; ++i)
    {
        set = setlocale(LC_ALL, locales[i]) != NULL;
    }
    if (set)
    {
        x3pio_buffer in_comma;
        x3pio_buffer_init(&in_comma);
        CHECK(build(2, true, &in_comma));
        CHECK(same(&in_c, &in_comma));
        x3pio_reader *reader = open_bytes(&in_c);
        CHECK(heights_match(reader, 2));
        x3pio_reader_close(reader);
        x3pio_buffer_free(&in_comma);
        setlocale(LC_ALL, saved);
    }
    else
    {
        printf("no locale with a decimal comma: skipped\n");
    }
    x3pio_buffer_free(&in_c);

    bool ok[THREADS];
    pthread_t threads[THREADS];
    for (int n = 0; n < THREADS; ++n)
    {
        CHECK(pthread_create(&threads[n], NULL, clock_and_text, &ok[n]) == 0);
    }
    for (int n = 0; n < THREADS; ++n)
    {
        pthread_join(threads[n], NULL);
        CHECK(ok[n]);
    }
}

int main(void)
{
    test_different_files();
    test_same_file();
    test_locale();
    return finish_tests();
}
