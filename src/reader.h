/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief State of a reader, shared by its source files.
 */

#ifndef X3PIO_SRC_READER_H
#define X3PIO_SRC_READER_H

#include "common.h"
#include "info.h"
#include "md5.h"
#include "members.h"
#include "xml.h"
#include "zip.h"

/** The largest member that is read whole: the validity bits and a checksum. */
#define X3PIO_MAX_SMALL_MEMBER ((size_t)1 << 30U)

/** A file of a vendor in the container. */
typedef struct x3pio_vendor_file
{
    /** The VendorSpecificID. */
    char *id;
    /** The name in the container, or null if the identifier has no file. */
    char *member;
} x3pio_vendor_file;

/** State of a reader. */
struct x3pio_reader
{
    /** The text of the last failure. */
    const char *message;
    /** Whether x3pio_read() passes over a checksum that does not match. */
    bool ignore_checksum;
    /** The checksum that did not match while the file was opened, or null. */
    const char *open_checksum;
    /** The number of points converted at a time. */
    size_t chunk;

    /** The path of the file that was opened by path, or null. */
    char *path;
    /** Where the zip file is. */
    x3pio_zip_source source;
    /** The members of the container. */
    x3pio_member_index index;
    /** The description of the file. */
    x3pio_description description;
    /** The files of vendors. */
    x3pio_vendor_file *vendors;
    /** The number of files of vendors. */
    size_t vendor_count;

    /** The stored name of the member with the binary points. */
    char *point_name;
    /** The validity bits, or null. */
    unsigned char *valid_bits;
    /** The number of bytes of `valid_bits`. */
    size_t valid_size;

    /** The member with the points, binary or main.xml, open while the points
     * are read. */
    x3pio_zip_entry *entry;
    /** The Datum elements of the member, for points in main.xml. */
    x3pio_datums *datums;
    /** The index of the point that the member gives next. */
    size_t position;
    /** The checksum of the binary points read so far. */
    x3pio_md5 hash;

    /** The room for a chunk. */
    unsigned char *bytes;
    double *values[3];
    double *mask;
    unsigned char *flags;
};

/**
 * Reads main.xml of the opened container into the description of the reader
 * and checks its checksum.
 *
 * @param[in,out] reader The reader, whose members are listed.
 * @retval X3PIO_ERR_FORMAT main.xml is damaged or not what the standard
 * allows.
 */
x3pio_status x3pio_reader_load_document(x3pio_reader *reader);

/**
 * Checks the checksum of main.xml against the checksum file.
 *
 * @param[in,out] reader The reader.
 * @param[in] computed The digest of main.xml.
 * @retval X3PIO_ERR_CHECKSUM The checksum does not match.
 */
x3pio_status x3pio_reader_check_main(x3pio_reader *reader,
                                     const char *computed);

/**
 * Checks the checksum of the validity bits, if the file states one.
 *
 * @retval X3PIO_ERR_CHECKSUM The checksum does not match.
 */
x3pio_status x3pio_reader_check_valid(x3pio_reader *reader);

/**
 * Finds the binary files of the points and of their validity.
 *
 * @param[in,out] reader The reader, whose description is read.
 */
x3pio_status x3pio_reader_open_binary_files(x3pio_reader *reader);

/**
 * Lists the files of vendors that the file registers and the container holds.
 *
 * @param[in,out] reader The reader, whose description is read.
 */
x3pio_status x3pio_reader_find_vendor_files(x3pio_reader *reader);

/** Reads a member from its start to its end and checks its CRC. */
x3pio_status x3pio_reader_drain(x3pio_reader *reader, const char *stored,
                                x3pio_md5 *hash);

/** Closes the member of the points, so that the next read starts anew. */
void x3pio_reader_rewind(x3pio_reader *reader);

/**
 * Reads all points that are left from the point `position` on, which checks
 * their checksum.
 */
x3pio_status x3pio_reader_check_points(x3pio_reader *reader);

#endif /* X3PIO_SRC_READER_H */
