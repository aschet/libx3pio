/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * Writing of x3p files.
 *
 * A writer is created with the description of the file, gets the points in the
 * order in which the file stores them, in one call or in many, and finishes the
 * file. It writes the points as they come and does not hold them.
 *
 * A writer may be used by one thread at a time.
 */

#ifndef X3PIO_WRITER_H
#define X3PIO_WRITER_H

#include <x3pio/types.h>
#include <x3pio/x3pio_export.h>

#if defined(_WIN32)
#include <wchar.h>
#endif

#ifdef __cplusplus
extern "C"
{
#endif

/** A file that is being written. */
typedef struct x3pio_writer x3pio_writer;

/** The compression_level of x3pio_write_options that stores without
 * compression. */
#define X3PIO_UNCOMPRESSED (-1)

/** How a file is written. A zeroed structure gives the defaults. */
typedef struct x3pio_write_options
{
    /** Stores the points as text in main.xml instead of binary data. */
    bool text;
    /**
     * 0 for the default of the compression library, 1 (fastest) to 9
     * (smallest), or #X3PIO_UNCOMPRESSED.
     */
    int compression_level;
} x3pio_write_options;

/**
 * Creates the file at a path. An existing file is truncated, and the data is
 * written in place: what a program has to do to keep the old file, such as
 * writing to another name and renaming, is up to the program. A description
 * that cannot be written creates no file.
 *
 * The description is copied. Its vendors are added with x3pio_vendor_add().
 *
 * There is a writer if the call returns #X3PIO_OK, and only then; after a
 * failure `*writer` is null and there is nothing to close.
 *
 * @param[in] path The path of the file, in UTF-8, also on Windows.
 * @param[in] info The description of the file.
 * @param[in] options The options, or null for the defaults.
 * @param[out] writer Receives the writer.
 * @param[out] message Receives the reason of a failure, or an empty text; may
 * be null. The text stays valid for the life of the program.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, or the description or the
 * options cannot be written.
 * @retval X3PIO_ERR_IO The file cannot be created.
 * @retval X3PIO_ERR_MEMORY An allocation failed.
 */
X3PIO_API x3pio_status x3pio_create_file(const char *path,
                                         const x3pio_info *info,
                                         const x3pio_write_options *options,
                                         x3pio_writer **writer,
                                         const char **message);

/**
 * Creates a file in memory, as x3pio_create_file(); x3pio_memory() gives the
 * bytes.
 *
 * @param[in] info The description of the file.
 * @param[in] options The options, or null for the defaults.
 * @param[out] writer Receives the writer.
 * @param[out] message Receives the reason of a failure; may be null.
 * @return The results of x3pio_create_file().
 */
X3PIO_API x3pio_status x3pio_create_memory(const x3pio_info *info,
                                           const x3pio_write_options *options,
                                           x3pio_writer **writer,
                                           const char **message);

#if defined(_WIN32)
/**
 * Variant of x3pio_create_file() with a path of wide characters, UTF-16.
 *
 * @param[in] path The path of the file.
 * @param[in] info The description of the file.
 * @param[in] options The options, or null for the defaults.
 * @param[out] writer Receives the writer.
 * @param[out] message Receives the reason of a failure; may be null.
 * @return The results of x3pio_create_file().
 */
X3PIO_API x3pio_status x3pio_create_wfile(const wchar_t *path,
                                          const x3pio_info *info,
                                          const x3pio_write_options *options,
                                          x3pio_writer **writer,
                                          const char **message);
#endif

/**
 * Writes the next points, in the order of the file: u changes fastest, then v,
 * then w.
 *
 * With #X3PIO_STORED and #X3PIO_VIEW every stored axis is bound; with
 * #X3PIO_GLOBAL, every channel that the stored axes depend on: x, y and z for a
 * rotation, z alone for a surface without one. A channel of an incremental axis
 * may be bound with #X3PIO_VIEW and #X3PIO_GLOBAL; its numbers have to lie on
 * the grid, to within a hundredth of the increment. A point is not measured if
 * its validity is 0 or a bound coordinate is not finite. A point cloud has no
 * such points.
 *
 * Channels without a stride along v and w are lists: a call may take any number
 * of points. With a stride along v, a call takes whole rows, and with a stride
 * along w whole layers.
 *
 * @param[in] writer The writer.
 * @param values What the numbers mean.
 * @param[in] from The buffers, with the first point of the call.
 * @param count The number of points.
 * @retval X3PIO_ERR_ARGUMENT A channel is missing or cannot be bound, a type or
 * a stride is invalid, there are more points than the file has, a point does
 * not lie on the grid, or an increment of #X3PIO_AUTO_INCREMENT does not get
 * all points in this call.
 * @retval X3PIO_ERR_RANGE A number does not fit the type of its axis.
 * @retval X3PIO_ERR_STATE The file is finished, or an earlier failure left it
 * incomplete.
 * @retval X3PIO_ERR_IO The file cannot be written.
 */
X3PIO_API x3pio_status x3pio_write(x3pio_writer *writer, x3pio_values values,
                                   const x3pio_const_buffers *from,
                                   size_t count);

/**
 * Adds the file of a vendor, or registers an identifier without a file.
 *
 * The identifier is a URI such as `http://www.vendor.com/settings/a.xml`. In
 * the revision of Amd 1 it is the VendorSpecificID, and the name in the zip
 * file follows from it. The revision of 2017 has one VendorSpecificID in a
 * file. It is the identifier that is added first without a file, and otherwise
 * the URI up to the host name; the rest of the identifier of a file names the
 * file.
 *
 * @param[in] writer The writer.
 * @param[in] id The identifier.
 * @param[in] data The content; null with a size of 0 registers the identifier
 * without a file.
 * @param size The number of bytes.
 * @retval X3PIO_ERR_ARGUMENT The identifier is unusable or registered already,
 * or the revision of 2017 gets a second vendor.
 * @retval X3PIO_ERR_STATE The file is finished, or an earlier failure left it
 * incomplete.
 */
X3PIO_API x3pio_status x3pio_vendor_add(x3pio_writer *writer, const char *id,
                                        const void *data, size_t size);

/**
 * Finishes the file: writes what remains and closes it.
 *
 * @param[in] writer The writer.
 * @retval X3PIO_ERR_STATE Points are missing, the file is finished already, or
 * an earlier failure left it incomplete.
 * @retval X3PIO_ERR_IO The file cannot be written.
 */
X3PIO_API x3pio_status x3pio_finish(x3pio_writer *writer);

/**
 * The bytes of a finished file that was created in memory.
 *
 * @param[in] writer The writer.
 * @param[out] data Receives the bytes, valid until the writer is closed.
 * @param[out] size Receives their number.
 * @retval X3PIO_ERR_STATE The file is not in memory or not finished.
 */
X3PIO_API x3pio_status x3pio_memory(const x3pio_writer *writer,
                                    const void **data, size_t *size);

/**
 * @param[in] writer The writer.
 * @return The reason of the last failure, or an empty text.
 */
X3PIO_API const char *x3pio_writer_message(const x3pio_writer *writer);

/**
 * Closes a writer. A file that was not finished is left as it is, incomplete.
 *
 * @param writer The writer; may be null.
 */
X3PIO_API void x3pio_writer_close(x3pio_writer *writer);

#ifdef __cplusplus
}
#endif

#endif /* X3PIO_WRITER_H */
