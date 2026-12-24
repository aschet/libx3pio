/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * Reading of x3p files.
 *
 * A reader holds the description of a file and reads the points from the file
 * when they are asked for, straight into the buffers of the program. It never
 * holds all points, whether the file stores them as binary data or as text.
 *
 * A reader may be used by one thread at a time.
 */

#ifndef X3PIO_READER_H
#define X3PIO_READER_H

#include <x3pio/types.h>
#include <x3pio/x3pio_export.h>

#if defined(_WIN32)
#include <wchar.h>
#endif

#ifdef __cplusplus
extern "C"
{
#endif

/** A file that is open for reading. */
typedef struct x3pio_reader x3pio_reader;

/** How a file is read. A zeroed structure gives the defaults. */
typedef struct x3pio_read_options
{
    /**
     * Opens and reads a file whose checksums do not match, instead of failing
     * with #X3PIO_ERR_CHECKSUM. x3pio_verify() still reports them.
     */
    bool ignore_checksum;
} x3pio_read_options;

/**
 * Opens the file at a path and reads its description. What cannot be read is
 * refused here: a description that the library returns is valid. The file has
 * to stay unchanged while the reader is in use.
 *
 * There is a reader if the call returns #X3PIO_OK, and only then; after a
 * failure `*reader` is null and there is nothing to close.
 *
 * @param[in] path The path of the file, in UTF-8, also on Windows.
 * @param[in] options The options, or null for the defaults.
 * @param[out] reader Receives the reader.
 * @param[out] message Receives the reason of a failure, or an empty text; may
 * be null. The text stays valid for the life of the program.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null.
 * @retval X3PIO_ERR_IO The file cannot be opened.
 * @retval X3PIO_ERR_FORMAT The data is not a valid x3p file.
 * @retval X3PIO_ERR_UNSUPPORTED The zip file uses a method that the library
 * does not have.
 * @retval X3PIO_ERR_CHECKSUM The checksum of main.xml or of the validity of
 * the points does not match.
 * @retval X3PIO_ERR_MEMORY An allocation failed.
 */
X3PIO_API x3pio_status x3pio_open_file(const char *path,
                                       const x3pio_read_options *options,
                                       x3pio_reader **reader,
                                       const char **message);

/**
 * Opens a file that is in memory, as x3pio_open_file(). The bytes are not
 * copied and have to stay until the reader is closed.
 *
 * @param[in] data The bytes of the zip file.
 * @param size The number of bytes.
 * @param[in] options The options, or null for the defaults.
 * @param[out] reader Receives the reader.
 * @param[out] message Receives the reason of a failure; may be null.
 * @return The results of x3pio_open_file().
 */
X3PIO_API x3pio_status x3pio_open_memory(const void *data, size_t size,
                                         const x3pio_read_options *options,
                                         x3pio_reader **reader,
                                         const char **message);

#if defined(_WIN32)
/**
 * Variant of x3pio_open_file() with a path of wide characters, UTF-16.
 *
 * @param[in] path The path of the file.
 * @param[in] options The options, or null for the defaults.
 * @param[out] reader Receives the reader.
 * @param[out] message Receives the reason of a failure; may be null.
 * @return The results of x3pio_open_file().
 */
X3PIO_API x3pio_status x3pio_open_wfile(const wchar_t *path,
                                        const x3pio_read_options *options,
                                        x3pio_reader **reader,
                                        const char **message);
#endif

/**
 * Closes a reader.
 *
 * @param reader The reader; may be null.
 */
X3PIO_API void x3pio_reader_close(x3pio_reader *reader);

/**
 * @param[in] reader The reader.
 * @return The description of the file, valid until the reader is closed, or
 * null if `reader` is null. It can be passed to x3pio_create_file() to write a
 * file of the same form.
 */
X3PIO_API const x3pio_info *x3pio_reader_info(const x3pio_reader *reader);

/**
 * @param[in] reader The reader.
 * @return The reason of the last failure, or an empty text.
 */
X3PIO_API const char *x3pio_reader_message(const x3pio_reader *reader);

/**
 * Reads points into the buffers of the program.
 *
 * Any of the channels may be bound. With #X3PIO_STORED, x, y and z are bound
 * for stored axes only, in the type of the axis. A point that was not measured
 * has a validity of 0, and a z of NaN in #X3PIO_VIEW and #X3PIO_GLOBAL. Its x
 * and y are those that the file holds; a file of integers cannot say that they
 * are not known. In #X3PIO_GLOBAL, x or y is NaN if the rotation makes it
 * depend on the unknown z.
 *
 * Regions may be read in any order. The data of a file is compressed, so a
 * call that begins before the end of the previous one starts from the beginning
 * of the data again. The checksum of the point data is checked when a read
 * reaches its end; #X3PIO_ERR_CHECKSUM then comes with the points in the
 * buffers, unless x3pio_read_options ignores checksums.
 *
 * @param[in] reader The reader.
 * @param values What the numbers have to mean.
 * @param[in] region The points to read, or null for all.
 * @param[in] into The buffers.
 * @retval X3PIO_ERR_ARGUMENT No channel is bound, one cannot be bound, a type
 * or a stride is invalid, or the region does not lie in the matrix.
 * @retval X3PIO_ERR_FORMAT The data is damaged or ends early.
 * @retval X3PIO_ERR_RANGE A number does not fit the type of its channel.
 * @retval X3PIO_ERR_CHECKSUM The checksum of the point data does not match.
 */
X3PIO_API x3pio_status x3pio_read(x3pio_reader *reader, x3pio_values values,
                                  const x3pio_region *region,
                                  const x3pio_buffers *into);

/**
 * Checks everything the file holds: the checksums of the standard and those of
 * the zip file, including the files of vendors.
 *
 * @param[in] reader The reader.
 * @retval X3PIO_ERR_FORMAT A member is damaged.
 * @retval X3PIO_ERR_CHECKSUM A checksum does not match.
 */
X3PIO_API x3pio_status x3pio_verify(x3pio_reader *reader);

/**
 * @param[in] reader The reader.
 * @return The number of files of vendors and of identifiers without a file.
 */
X3PIO_API size_t x3pio_vendor_count(const x3pio_reader *reader);

/**
 * @param[in] reader The reader.
 * @param index 0 to x3pio_vendor_count() - 1.
 * @return The identifier, a URI, or null. In a file of the revision of 2017 the
 * first one is the VendorSpecificID, without a file, and the others are the
 * VendorSpecificID with the name of a file in the zip file behind it. Adding
 * them to a writer in this order keeps them as they are.
 */
X3PIO_API const char *x3pio_vendor_id(const x3pio_reader *reader, size_t index);

/**
 * Reads the file of a vendor.
 *
 * @param[in] reader The reader.
 * @param[in] id The identifier, as x3pio_vendor_id() gives it.
 * @param[out] buffer Receives the bytes.
 * @param capacity The size of the buffer; 0 with a null buffer asks for the
 * size.
 * @param[out] size Receives the size of the file.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, or no file has the identifier.
 * @retval X3PIO_ERR_RANGE The file does not fit the buffer.
 * @retval X3PIO_ERR_FORMAT The file is damaged.
 */
X3PIO_API x3pio_status x3pio_vendor_read(x3pio_reader *reader, const char *id,
                                         void *buffer, size_t capacity,
                                         size_t *size);

#ifdef __cplusplus
}
#endif

#endif /* X3PIO_READER_H */
