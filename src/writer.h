/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief State of a writer, shared by its source files.
 */

#ifndef X3PIO_SRC_WRITER_H
#define X3PIO_SRC_WRITER_H

#include "buffer.h"
#include "common.h"
#include "info.h"
#include "md5.h"
#include "xml.h"
#include "zip.h"

/** A file of a vendor waiting to be written with the rest. */
typedef struct x3pio_vendor_entry
{
    /** The name of the member. */
    char *name;
    /** The bytes. */
    unsigned char *content;
    /** The number of bytes. */
    size_t size;
} x3pio_vendor_entry;

/** State of a writer. */
struct x3pio_writer
{
    /** The text of the last failure. */
    const char *message;
    /** Whether the file was finished. */
    bool finished;
    /** Whether an error left the file incomplete. */
    bool failed;
    /** Whether the points are stored as text. */
    bool text;
    /** The compression of the members. */
    x3pio_compression compression;
    /** The number of points converted at a time. */
    size_t chunk;

    /** The description of the file, copied, with the vendors added. */
    x3pio_description description;
    /** The number of points of the file. */
    size_t count;
    /** The number of points written. */
    size_t written;

    /** The zip file being written. */
    x3pio_zip_writer *zip;
    /** Whether the file is in memory. */
    bool in_memory;
    /** The zip file in memory, for a file in memory. */
    x3pio_buffer memory;
    /** Where the zip file in memory goes: `memory`, or a buffer of the tests.
     */
    x3pio_buffer *sink;

    /** Whether the member of the points was started. */
    bool data_started;
    /** The checksum of the binary points. */
    x3pio_md5 hash;
    /** The validity bits, or null where NaN marks a point. */
    unsigned char *bits;
    /** Whether a point was not measured. */
    bool missing_seen;

    /** main.xml while it is written. */
    x3pio_xml_writer *xml;
    /** The checksum of main.xml. */
    x3pio_md5 main_hash;

    /** The files of vendors. */
    x3pio_vendor_entry *vendor_files;
    /** The number of files of vendors. */
    size_t vendor_file_count;

    /** The room for a chunk. */
    unsigned char *bytes;
    double *values[3];
    double *mask;
    unsigned char *flags;
};

/**
 * Creates a file in memory like x3pio_create_memory(), but the container goes
 * into a buffer of the caller, which the tests use to hold the file while the
 * writer is alive. The buffer is not released with the writer.
 *
 * @param[in] info The description of the file.
 * @param[in] options The options, or null.
 * @param[in,out] sink The buffer, which is emptied first.
 * @param[out] writer Receives the writer.
 * @return The result of x3pio_create_memory().
 */
x3pio_status x3pio_create_memory_into(const x3pio_info *info,
                                      const x3pio_write_options *options,
                                      x3pio_buffer *sink,
                                      x3pio_writer **writer);

/**
 * Starts main.xml in the container, for which the increments have to be set.
 *
 * @param writer The writer.
 */
x3pio_status x3pio_writer_begin_main(x3pio_writer *writer);

#endif /* X3PIO_SRC_WRITER_H */
