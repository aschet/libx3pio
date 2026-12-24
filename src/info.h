/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief The description of a file as the library holds it: the public
 * structure with the texts it points to, and what main.xml has beyond it.
 */

#ifndef X3PIO_SRC_INFO_H
#define X3PIO_SRC_INFO_H

#include "common.h"

/** The texts of the metadata. */
typedef enum x3pio_text
{
    X3PIO_TEXT_CREATOR,
    X3PIO_TEXT_MANUFACTURER,
    X3PIO_TEXT_MODEL,
    X3PIO_TEXT_SERIAL,
    X3PIO_TEXT_VERSION,
    X3PIO_TEXT_PROBING_ID,
    X3PIO_TEXT_COMMENT,
    X3PIO_TEXT_COUNT
} x3pio_text;

/**
 * A description that owns its memory. It must not be copied as a structure, as
 * `info.metadata` points into it.
 */
typedef struct x3pio_description
{
    /** The description as programs see it. */
    x3pio_info info;
    /** The metadata, which `info.metadata` points to if the file has any. */
    x3pio_metadata metadata;
    /** The texts that the metadata points to. */
    char *texts[X3PIO_TEXT_COUNT];

    /** The identifiers of the vendors. */
    char **vendor_ids;
    /** The number of identifiers. */
    size_t vendor_count;

    /** Whether the points are in a binary file (DataLink). */
    bool binary;
    /** The links of the binary files, and their checksums. */
    char *point_path;
    char *point_md5;
    char *valid_path;
    char *valid_md5;
    /** The name of the checksum file of Record4. */
    char *checksum_file;
} x3pio_description;

/** Sets a description to a surface without points and without anything else. */
void x3pio_description_init(x3pio_description *description);

/** Releases what a description owns and sets it as after init. */
void x3pio_description_free(x3pio_description *description);

/**
 * Sets a text of the metadata to a copy.
 *
 * @return False if there is no memory.
 */
bool x3pio_description_set_text(x3pio_description *description,
                                x3pio_text which, const char *text,
                                size_t size);

/**
 * Replaces a string that a description owns by a copy of a text.
 *
 * @return False if there is no memory. The string is unchanged then.
 */
bool x3pio_assign(char **field, const char *text, size_t size);

/**
 * Adds a vendor identifier.
 *
 * @return False if there is no memory.
 */
bool x3pio_description_add_vendor(x3pio_description *description,
                                  const char *id, size_t size);

/**
 * Copies a description of a program, which has passed x3pio_info_check() and
 * x3pio_metadata_check(). A date of the metadata that is not set becomes now.
 *
 * @param[out] description An initialized description.
 * @param[in] info The description of the program.
 * @return False if there is no memory.
 */
bool x3pio_description_copy(x3pio_description *description,
                            const x3pio_info *info);

/**
 * Checks a description without its metadata: the enumerators, the size, the
 * axes and the transformation.
 *
 * @param[in] info The description.
 * @param may_be_auto Whether an increment may be #X3PIO_AUTO_INCREMENT.
 * @param[out] message Receives the reason of a failure.
 */
bool x3pio_info_check(const x3pio_info *info, bool may_be_auto,
                      const char **message);

/**
 * Checks that the metadata of a description can be written.
 *
 * @param[in] info The description, with or without metadata.
 * @param[out] message Receives the reason of a failure.
 */
bool x3pio_metadata_check(const x3pio_info *info, const char **message);

/** The number of points of a checked description. */
static inline size_t x3pio_info_points(const x3pio_info *info)
{
    return info->size[0] * info->size[1] * info->size[2];
}

/** The number of stored axes. */
size_t x3pio_info_stored_axes(const x3pio_info *info);

/** The number of bytes of a point in the binary file. */
size_t x3pio_info_record_size(const x3pio_info *info);

/** The place of an axis in a point of the binary file. */
size_t x3pio_info_record_offset(const x3pio_info *info, size_t axis);

/** Whether a stored axis has integers, which need the bits of validity. */
bool x3pio_info_has_integers(const x3pio_info *info);

/** Whether a type is an integer type that files store. */
static inline bool x3pio_integer_type(x3pio_type type)
{
    return type == X3PIO_INT16 || type == X3PIO_INT32;
}

#endif /* X3PIO_SRC_INFO_H */
