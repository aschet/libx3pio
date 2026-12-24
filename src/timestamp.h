/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Dates and times of the metadata.
 */

#ifndef X3PIO_SRC_TIMESTAMP_H
#define X3PIO_SRC_TIMESTAMP_H

#include "common.h"

/** Whether a date is one of the calendar, with a year from 1 to 9999. */
bool x3pio_time_valid(const x3pio_time *time);

/**
 * The local time of the machine with its zone.
 *
 * @param[out] time Receives the time.
 * @retval X3PIO_ERR_RANGE The clock cannot be read.
 */
x3pio_status x3pio_time_now(x3pio_time *time);

/**
 * Writes a date as an xsd:dateTime.
 *
 * @param[in] time The date.
 * @param[out] text Receives the text.
 * @param capacity The size of the buffer.
 * @return The length of the text, 0 for an invalid date.
 */
size_t x3pio_time_format(const x3pio_time *time, char *text, size_t capacity);

/**
 * Reads an xsd:dateTime.
 *
 * @param[in] text The text.
 * @param[out] time Receives the date.
 * @return False if the text is none.
 */
bool x3pio_time_parse(const char *text, x3pio_time *time);

#endif /* X3PIO_SRC_TIMESTAMP_H */
