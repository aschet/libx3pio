/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * Writer of a file or of memory.
 *
 * @par Process
 * A writer writes one file at a time, from the start to the end:
 * -# x3pio_writer_create() creates the writer, and x3pio_writer_set_storage(),
 *    x3pio_writer_set_compression() and x3pio_writer_set_chunk() set the
 *    options.
 * -# x3pio_create_file() (in `<x3pio/file.h>`) or x3pio_create_memory() starts
 *    the file from a document, which fixes the layout of the points.
 * -# x3pio_write_z_matrix() writes the z coordinates of all points, or
 *    x3pio_write_points() or x3pio_write_data() writes 3-d points in metres or
 *    as the file stores them, in parts, in the order of the file, until all
 *    points of the document are written.
 * -# x3pio_add_vendor_file() adds files of vendors, which is optional.
 * -# x3pio_end_file() writes main.xml and the checksum, and completes the
 *    container. A file is complete only after it.
 * -# x3pio_writer_free() releases the writer.
 *
 * @par States
 * A writer is in one of four states. It is new until a file is created, then
 * created. x3pio_end_file() moves it to ended, from created if all points are
 * written. An error that loses the position in the file moves it to failed: an
 * error of the file, and a value in a call that writes that
 * cannot be written.
 * - The options can be set in the state new only. The first creation that
 * passes the checks of the document fixes them.
 * - The document is checked and copied when the file is created, so later
 *   changes of it have no effect.
 * - A call that the state does not allow returns X3PIO_ERR_STATE, and an
 * invalid argument returns X3PIO_ERR_ARGUMENT. Neither changes the state or the
 *   position in the file.
 * - A creation that fails leaves the writer new, so it can create the file
 *   again.
 * - A writer that is released before x3pio_end_file() leaves an incomplete
 * file.
 *
 * @par Missing Points
 * A point that was not measured is NaN or infinity in a buffer of metres, and
 * in a file of floats NaN in z. A file of integers cannot hold it in the
 * values, and keeps a file of validity bits: the `valid` field of
 * x3pio_write_data() with 0 for a point that was not measured. A point cloud
 * has none.
 */

#ifndef X3PIO_WRITER_H
#define X3PIO_WRITER_H

#include <x3pio/document.h>
#include <x3pio/layout.h>
#include <x3pio/types.h>
#include <x3pio/x3pio_export.h>

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C"
{
#endif

/** Opaque handle of a writer. */
typedef struct x3pio_writer x3pio_writer;

/**
 * Creates a writer. The writer writes nothing until a file is created.
 *
 * Only the handle is allocated here. The program may set the options of the
 * writer, and the buffers are allocated when a file is created. Release the
 * writer with x3pio_writer_free().
 *
 * @param[out] writer Receives the writer, or null if the call fails.
 * @retval X3PIO_ERR_ARGUMENT `writer` is null.
 * @retval X3PIO_ERR_MEMORY An allocation failed.
 */
X3PIO_API x3pio_status x3pio_writer_create(x3pio_writer **writer);

/**
 * Sets how the points are stored: in a binary file of the container, which is
 * compact and fast and the default, or as text in main.xml, which is readable.
 * ISO 25178-72 recommends the binary format for more than 10,000 points. The
 * numbers of all points of a file in text are collected in memory until the
 * file ends.
 *
 * @param[in,out] writer The writer.
 * @param storage The storage.
 * @retval X3PIO_ERR_ARGUMENT The writer is null or the value is not an
 * enumerator.
 * @retval X3PIO_ERR_STATE The writer tried to create a file earlier.
 */
X3PIO_API x3pio_status x3pio_writer_set_storage(x3pio_writer *writer,
                                                x3pio_storage storage);

/**
 * Sets how the members of the container are compressed: the points, main.xml
 * and the files of vendors that have no setting of their own. The default is
 * deflate at the default level. A lower level is faster and a higher level
 * gives a smaller file. The method store writes the numbers as they are, in a
 * zip file that every program reads.
 *
 * @param[in,out] writer The writer.
 * @param[in] compression The compression.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, or the method or the level is
 * not valid.
 * @retval X3PIO_ERR_STATE The writer tried to create a file earlier.
 */
X3PIO_API x3pio_status x3pio_writer_set_compression(
    x3pio_writer *writer, const x3pio_compression *compression);

/**
 * Sets the number of points that the writer converts at a time. The default is
 * 8192.
 *
 * @param[in,out] writer The writer.
 * @param count The number of points, not 0 and not so large that the chunk
 * cannot be counted in bytes.
 * @retval X3PIO_ERR_ARGUMENT The writer is null or the number is not valid.
 * @retval X3PIO_ERR_STATE The writer tried to create a file earlier.
 */
X3PIO_API x3pio_status x3pio_writer_set_chunk(x3pio_writer *writer,
                                              size_t count);

/**
 * Releases a writer. A file that x3pio_create_file() created and
 * x3pio_end_file() did not end is closed in its incomplete state. A null
 * pointer is ignored.
 *
 * @param[in,out] writer The writer.
 */
X3PIO_API void x3pio_writer_free(x3pio_writer *writer);

/**
 * Starts a file in memory. The writer collects the container in memory, because
 * a zip file is not written in one go. After x3pio_end_file(),
 * x3pio_writer_memory() returns the bytes, which the program can write where it
 * wants, for example to a network connection.
 *
 * @param[in,out] writer The writer.
 * @param[in] document The document of the file.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, or the document cannot be
 * written. The document is checked and copied, its revision decides the form of
 * the file, and its points, links and vendor identifiers are not used.
 * @retval X3PIO_ERR_STATE The writer has created a file already.
 * @retval X3PIO_ERR_MEMORY An allocation failed.
 */
X3PIO_API x3pio_status x3pio_create_memory(x3pio_writer *writer,
                                           const x3pio_document *document);

/**
 * Returns the bytes of a file that x3pio_create_memory() started and
 * x3pio_end_file() completed. The bytes are the writer's: they remain valid
 * until the writer is freed.
 *
 * @param[in] writer The writer.
 * @param[out] data Receives the address of the bytes.
 * @param[out] size Receives the number of bytes.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null.
 * @retval X3PIO_ERR_STATE The file is not in memory, or is not ended.
 */
X3PIO_API x3pio_status x3pio_writer_memory(const x3pio_writer *writer,
                                           const void **data, size_t *size);

/**
 * Writes the next 3-d points as the file stores them.
 *
 * Each field that is bound holds `points` values, in the order of the file and
 * in the byte order of the machine: u is the fastest index, v the second and w,
 * the layer, the slowest. Any number of points can be written in a call. A
 * buffer with a row stride holds whole runs along u, so `points` and the number
 * of points written before are multiples of `size_x`; a buffer without one,
 * such as the member of an array of structures, holds any part of a run. The
 * buffer lies in memory as its layout specifies, and the type of the layout has
 * to be the type in which the file stores the axis, as for x3pio_read_data().
 * The numbers are written as they are.
 *
 * - Every axis that the file stores has to be bound, and an axis that it does
 * not store, an incremental one, cannot be.
 * - `valid` marks the points that were not measured by 0. It is how integers
 *   carry them; without it all points count as measured. A point of a file of
 *   floats is also not measured when a coordinate is not a number. A point
 * cloud cannot hold a point that was not measured.
 * - The z axis of the document must have its increment set, not
 *   X3PIO_AUTO_INCREMENT.
 *
 * The first points written are the first points stored in the file.
 *
 * @param[in,out] writer The writer.
 * @param[in] from The buffers to write.
 * @param points The number of 3-d points to write.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, no field is bound, `points`
 * exceeds the points remaining, a buffer with a row stride does not hold whole
 * runs along u, the type or the strides of a layout are invalid, an axis that
 * the file stores is not bound or one that it does not is, a point of a cloud
 * was not measured, or the increment is not set.
 * @retval X3PIO_ERR_STATE No file is created, or an earlier error ended the
 * writing.
 * @retval X3PIO_ERR_IO The file or the container could not be written.
 */
X3PIO_API x3pio_status x3pio_write_data(x3pio_writer *writer,
                                        const x3pio_const_fields *from,
                                        size_t points);

/**
 * Writes the next 3-d points from coordinates in metres in the view
 * coordinate system of the file, from buffers of floats or doubles. A stored
 * value is a coordinate divided by the increment of its axis, rounded to the
 * nearest value for an integer type, a tie to the even one. The rules of
 * x3pio_write_data() apply, except for the types and the mask: the type of a
 * layout is X3PIO_TYPE_FLOAT or X3PIO_TYPE_DOUBLE, NaN and infinity mark the
 * points that were not measured, and `valid` cannot be bound.
 *
 * A program that has points in the global coordinate system writes them with
 * x3pio_write_global_points().
 *
 * @param[in,out] writer The writer.
 * @param[in] from The buffers to write.
 * @param points The number of 3-d points to write.
 * @retval X3PIO_ERR_ARGUMENT As for x3pio_write_data(), and `valid` is bound.
 * @retval X3PIO_ERR_RANGE A coordinate does not fit the type of its axis. The
 * error ends the writing.
 * @return Otherwise the errors of x3pio_write_data().
 */
X3PIO_API x3pio_status x3pio_write_points(x3pio_writer *writer,
                                          const x3pio_const_fields *from,
                                          size_t points);

/**
 * Writes the next 3-d points from coordinates in metres in the global
 * coordinate system. The writer takes them to the view system with the inverse
 * of the transformation of the document, which the file states, and stores them
 * as x3pio_write_points() does. The buffers of the program are not changed. The
 * file must store x, y and z, as a point cloud does. A point with a coordinate
 * that is NaN or infinite was not measured.
 *
 * Set the transformation of the document before the file is created.
 * x3pio_transformation_center() gives it an offset that keeps the stored values
 * small.
 *
 * @param[in,out] writer The writer.
 * @param[in] from The buffers to write.
 * @param points The number of 3-d points to write.
 * @retval X3PIO_ERR_ARGUMENT As for x3pio_write_points(), or the file does not
 * store x, y and z.
 * @return Otherwise the errors of x3pio_write_points().
 */
X3PIO_API x3pio_status x3pio_write_global_points(x3pio_writer *writer,
                                                 const x3pio_const_fields *from,
                                                 size_t points);

/**
 * Writes the z coordinates of all points in metres from a buffer that lies in
 * memory as the layout specifies. x3pio_layout_packed() specifies a plain
 * array. The file must store z alone, that is, its x and y axes are
 * incremental.
 *
 * The layout is that of x3pio_read_z_matrix(): the point (u, v) of the first
 * layer is at `src + v * layout.row_stride + u * layout.element_stride`, and
 * the next layer follows the runs of the first one. For an integer type with
 * X3PIO_AUTO_INCREMENT the increment is selected from the z coordinates. NaN
 * and infinity label points that were not measured. Call x3pio_end_file()
 * afterwards.
 *
 * @param[in,out] writer The writer.
 * @param[in] layout The layout of the buffer, of floats or doubles.
 * @param[in] src The z coordinates.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, the layout is invalid, or the
 * file stores x and y.
 * @retval X3PIO_ERR_STATE No file is created, an earlier error ended the
 * writing, or points were written already.
 * @retval X3PIO_ERR_RANGE A z coordinate does not fit the type of the axis with
 * its increment.
 * @retval X3PIO_ERR_IO The file or the container could not be written.
 */
X3PIO_API x3pio_status x3pio_write_z_matrix(x3pio_writer *writer,
                                            const x3pio_layout *layout,
                                            const void *src);

/**
 * Writes the z coordinates of all points from z of the global coordinate
 * system: x3pio_write_z_matrix() with the offset of z of the transformation of
 * the document subtracted. The transformation must not have a rotation, under
 * which z of the global system is no matrix. The buffer of the program is not
 * changed, and X3PIO_AUTO_INCREMENT selects the increment from the values that
 * the file stores.
 *
 * @param[in,out] writer The writer.
 * @param[in] layout The layout of the buffer, of floats or doubles.
 * @param[in] src The z coordinates.
 * @retval X3PIO_ERR_ARGUMENT As for x3pio_write_z_matrix(), or the
 * transformation has a rotation.
 * @return Otherwise the errors of x3pio_write_z_matrix().
 */
X3PIO_API x3pio_status x3pio_write_global_z_matrix(x3pio_writer *writer,
                                                   const x3pio_layout *layout,
                                                   const void *src);

/**
 * Adds a file of a vendor to the container. The same call serves both
 * revisions of the standard, which register vendor files in different ways:
 * - In Amd 1 the identifier of the file, its `VendorSpecificID`, is `vendor`, a
 *   `/` and `path`, and the file lies in the container where the identifier
 *   says: the labels of the host name and the segments of the path, with
 *   backslashes as separators. The vendor is a URI with a host name, such as
 *   `http://www.vendor.com`, and `path` is below it, such as `mypath/a.xml`.
 * - In ISO 25178-72:2017 the vendor is the one identifier of the extension as a
 *   whole, and `path` is the name of the file in the container. The first file
 *   fixes the vendor, and a file of another vendor is refused.
 *
 * In both the identifier that the reader reports for the file is `vendor`, a
 * `/` and `path`. The content is copied, and the file is written when the file
 * ends. A name is a file or a folder of the container, not both.
 *
 * @param[in,out] writer The writer.
 * @param[in] vendor The vendor, a domain name or a URI that the vendor owns. It
 * is written as it is given.
 * @param[in] path The path of the file below the vendor.
 * @param[in] content The bytes of the file. May be null if the size is 0.
 * @param size The size of the file in bytes.
 * @param[in] compression The compression of this file, or null for the one of
 * the writer. A file that is compressed already, such as a PNG image, is best
 * stored.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, or the vendor or the path
 * cannot be used: it is taken or reserved, leaves the container, would be a
 * file and a folder at once, in Amd 1 has a user name or a port, or in 2017 is
 * the file of another vendor.
 * @retval X3PIO_ERR_STATE No file is created, or it is ended.
 * @retval X3PIO_ERR_MEMORY An allocation failed.
 */
X3PIO_API x3pio_status x3pio_add_vendor_file(
    x3pio_writer *writer, const char *vendor, const char *path,
    const void *content, size_t size, const x3pio_compression *compression);

/**
 * Adds a file of a vendor by its identifier in full, as a reader reports it
 * with x3pio_reader_vendor_file_id(). A program that copies the files of one
 * file into another uses it, whatever the revisions of the two.
 * - In Amd 1 the identifier is a URI with a host name and a path to a file, and
 *   the file lies where it says.
 * - In ISO 25178-72:2017 the identifier lies below the vendor that an earlier
 *   file fixed, and the rest of it is the name in the container.
 *
 * @param[in,out] writer The writer.
 * @param[in] id The identifier.
 * @param[in] content The bytes of the file. May be null if the size is 0.
 * @param size The size of the file in bytes.
 * @param[in] compression The compression of this file, or null for the one of
 * the writer.
 * @retval X3PIO_ERR_ARGUMENT As for x3pio_add_vendor_file(), or in 2017 no
 * vendor is fixed yet or the identifier does not lie below it.
 * @retval X3PIO_ERR_STATE No file is created, or it is ended.
 * @retval X3PIO_ERR_MEMORY An allocation failed.
 */
X3PIO_API x3pio_status x3pio_add_vendor_file_by_id(
    x3pio_writer *writer, const char *id, const void *content, size_t size,
    const x3pio_compression *compression);

/**
 * Registers an identifier without a file, as a reader reports one that names
 * none, such as a bare domain name. In Amd 1 it is one more identifier. In
 * ISO 25178-72:2017 it fixes the vendor, or must be the vendor that is fixed.
 *
 * @param[in,out] writer The writer.
 * @param[in] id The identifier.
 * @retval X3PIO_ERR_ARGUMENT A pointer is null, the identifier is empty or
 * registered already, or in 2017 another vendor is fixed.
 * @retval X3PIO_ERR_STATE No file is created, or it is ended.
 * @retval X3PIO_ERR_MEMORY An allocation failed.
 */
X3PIO_API x3pio_status x3pio_add_vendor_id(x3pio_writer *writer,
                                           const char *id);

/**
 * Ends the file: writes main.xml and the checksum, completes the container, and
 * for a file that x3pio_create_file() created closes the file. All points of
 * the document must be written. Nothing can be written afterwards.
 *
 * @param[in,out] writer The writer.
 * @retval X3PIO_ERR_ARGUMENT The writer is null.
 * @retval X3PIO_ERR_STATE No file is created, points are missing, the file is
 * ended already, or an earlier error ended the writing.
 * @retval X3PIO_ERR_IO The file could not be written.
 */
X3PIO_API x3pio_status x3pio_end_file(x3pio_writer *writer);

/**
 * Returns the text of the most recent failure of the writer, or an empty
 * string if none occurred. The result is never null, and a string of the
 * library, valid for the life of the program.
 *
 * @param[in] writer The writer.
 */
X3PIO_API const char *x3pio_writer_error_message(const x3pio_writer *writer);

#ifdef __cplusplus
}
#endif

#endif /* X3PIO_WRITER_H */
