/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief The XML of main.xml, on top of Expat.
 *
 * No other file of the library includes a header of Expat, so this is the seam
 * to replace it.
 */

#ifndef X3PIO_SRC_XML_H
#define X3PIO_SRC_XML_H

#include "common.h"
#include "info.h"

/**
 * Supplies the bytes of main.xml.
 *
 * @param user The state of the supplier.
 * @param[out] buffer Receives the bytes.
 * @param capacity The size of the buffer.
 * @param[out] got Receives the number of bytes, 0 at the end.
 * @param[out] message Receives the reason of a failure.
 * @return The status of the supply.
 */
typedef x3pio_status (*x3pio_xml_pull)(void *user, void *buffer,
                                       size_t capacity, size_t *got,
                                       const char **message);

/**
 * Parses main.xml into a description and checks it, the numbers of a DataList
 * included, which are not kept. The reader is tolerant: it matches elements by
 * their local name in any order, ignores what it does not know, and accepts the
 * deviations that real files have.
 *
 * @param pull The supplier of the bytes.
 * @param user The state of the supplier.
 * @param[in,out] description An initialized description, which receives what
 * the file says.
 * @param[out] message Receives the reason of a failure.
 * @retval X3PIO_ERR_FORMAT The text is not XML or not a valid x3p document.
 * @retval X3PIO_ERR_MEMORY An allocation failed.
 * @return Otherwise the status of the supplier.
 */
x3pio_status x3pio_xml_parse(x3pio_xml_pull pull, void *user,
                             x3pio_description *description,
                             const char **message);

/** The points of a DataList, read one after the other. */
typedef struct x3pio_datums x3pio_datums;

/**
 * Starts to read the Datum elements of a main.xml that x3pio_xml_parse() has
 * accepted.
 *
 * @param pull The supplier of the bytes, from the start of main.xml.
 * @param user The state of the supplier.
 * @param[out] datums Receives the state, which the caller closes.
 * @param[out] message Receives the reason of a failure.
 */
x3pio_status x3pio_datums_open(x3pio_xml_pull pull, void *user,
                               x3pio_datums **datums, const char **message);

/**
 * Gives the next Datum.
 *
 * @param[in] datums The state.
 * @param[out] values Receives its numbers.
 * @param[out] fields Receives their number, 0 for a point that is not
 * measured.
 * @param[out] message Receives the reason of a failure.
 * @retval X3PIO_ERR_FORMAT There is no further Datum, or the text is damaged.
 */
x3pio_status x3pio_datums_next(x3pio_datums *datums, double values[3],
                               size_t *fields, const char **message);

/** Releases the state of x3pio_datums_open(); null is allowed. */
void x3pio_datums_close(x3pio_datums *datums);

/**
 * Receives the bytes of main.xml that the writer produced.
 *
 * @param user The state of the receiver.
 * @param data The bytes.
 * @param size The number of bytes.
 * @param[out] message Receives the reason of a failure.
 * @return The status of the receiver.
 */
typedef x3pio_status (*x3pio_xml_emit)(void *user, const void *data,
                                       size_t size, const char **message);

/** A main.xml that is being written. */
typedef struct x3pio_xml_writer x3pio_xml_writer;

/**
 * Writes the start of main.xml: all of it up to the data of Record3. What it
 * writes is valid against the schema of the revision.
 *
 * @param[in] description The description, which has to live as long as the
 * writer of the XML.
 * @param text Whether the points follow as Datum elements.
 * @param emit The receiver of the bytes.
 * @param user The state of the receiver.
 * @param[out] writer Receives the state, which the caller frees.
 * @param[out] message Receives the reason of a failure.
 * @retval X3PIO_ERR_MEMORY An allocation failed.
 * @return Otherwise the status of the receiver.
 */
x3pio_status x3pio_xml_begin(const x3pio_description *description, bool text,
                             x3pio_xml_emit emit, void *user,
                             x3pio_xml_writer **writer, const char **message);

/**
 * Writes a Datum element.
 *
 * @param[in] writer The writer of the XML.
 * @param[in] values The numbers of the stored axes.
 * @param fields Their number, 0 for a point that is not measured.
 * @param[out] message Receives the reason of a failure.
 */
x3pio_status x3pio_xml_datum(x3pio_xml_writer *writer, const double *values,
                             size_t fields, const char **message);

/**
 * Writes the rest of main.xml, with the links of the binary files and the
 * identifiers of the vendors that the description has now.
 *
 * @param[in] writer The writer of the XML.
 * @param[out] message Receives the reason of a failure.
 */
x3pio_status x3pio_xml_end(x3pio_xml_writer *writer, const char **message);

/** Releases the state of x3pio_xml_begin(); null is allowed. */
void x3pio_xml_free(x3pio_xml_writer *writer);

/** Whether a text is UTF-8 and holds no character that XML cannot hold. */
bool x3pio_xml_text_valid(const char *text);

/**
 * The most bytes that main.xml of a file gets: the text of the metadata, which
 * is allowed a fixed room, and the Datum elements with the longest number
 * each.
 *
 * @param[in] info The description.
 * @param text Whether the points are in main.xml.
 * @return The number of bytes.
 */
uint64_t x3pio_xml_size_limit(const x3pio_info *info, bool text);

#endif /* X3PIO_SRC_XML_H */
