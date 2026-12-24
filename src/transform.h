/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief What the library itself asks of a transformation.
 */

#ifndef X3PIO_SRC_TRANSFORM_H
#define X3PIO_SRC_TRANSFORM_H

#include "common.h"

/**
 * Checks a transformation: finite numbers and a rotation matrix.
 *
 * @param[in] transformation The transformation.
 * @param[out] message Receives the reason if it is invalid.
 */
bool x3pio_transformation_check(const x3pio_transformation *transformation,
                                const char **message);

/**
 * The transformation with the elements of the rotation that differ from 0, 1 or
 * -1 by rounding only set to these, so that a rotation by a full turn is none,
 * and a coordinate that a rotation does not mix into another does not.
 */
x3pio_transformation x3pio_snapped(const x3pio_transformation *transformation);

/** Whether a snapped transformation rotates. */
bool x3pio_rotates(const x3pio_transformation *snapped);

#endif /* X3PIO_SRC_TRANSFORM_H */
