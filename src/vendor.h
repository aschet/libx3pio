/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Names of the members of an x3p container.
 */

#ifndef X3PIO_SRC_VENDOR_H
#define X3PIO_SRC_VENDOR_H

#include "common.h"

/** The central document of every container. */
#define X3PIO_MAIN_XML "main.xml"
/** The recommended name of the checksum file of main.xml. */
#define X3PIO_CHECKSUM_FILE "md5checksum.hex"
/** The recommended path of the binary coordinate file. */
#define X3PIO_DATA_FILE "bindata/data.bin"
/** The recommended path of the binary validity file. */
#define X3PIO_VALID_FILE "bindata/valid.bin"

/**
 * Normalizes a link of main.xml to a member of the container: backslashes
 * separate, and "." segments and empty segments are dropped.
 *
 * @param link The link.
 * @param size The length of the link.
 * @param[out] path Receives the path, released with free().
 * @retval X3PIO_ERR_FORMAT The link is empty, absolute, has a URI scheme or a
 * drive letter, or climbs out of the container with "..".
 * @retval X3PIO_ERR_MEMORY An allocation failed.
 */
x3pio_status x3pio_member_path(const char *link, size_t size, char **path);

/**
 * Tells whether a normalized path is a name that the writer always uses itself.
 *
 * @param path The normalized path.
 */
bool x3pio_is_reserved_name(const char *path);

/**
 * The member of the container for the file of a VendorSpecificID in Amd 1: the
 * host name and the path of the URI with every separator replaced by a slash,
 * as the zip specification separates names, so
 * "http://www.vendor.com/my/a.xml" gives `www/vendor/com/my/a.xml`.
 *
 * @param uri The identifier.
 * @param size The length of the identifier.
 * @param[out] member Receives the member, released with free().
 * @retval X3PIO_ERR_ARGUMENT The identifier has no host name or no path to a
 * file.
 * @retval X3PIO_ERR_MEMORY An allocation failed.
 */
x3pio_status x3pio_vendor_member(const char *uri, size_t size, char **member);

/**
 * Tells whether the host name of an identifier is a plain domain name, as a
 * file that is registered needs: without a user name or a port, which would
 * make an awkward name in the container.
 *
 * @param uri The identifier.
 * @param size The length of the identifier.
 */
bool x3pio_vendor_host_is_plain(const char *uri, size_t size);

/**
 * Narrows a vendor to what identifies it: without the white space around it
 * and without slashes at its end.
 *
 * @param[in,out] text The vendor; moved to its first character.
 * @param[in,out] size The length; reduced to the trimmed length.
 */
void x3pio_vendor_base(const char **text, size_t *size);

/**
 * Tells whether two vendors are the same, which they are if they differ in the
 * white space around them or in slashes at their end only.
 */
bool x3pio_vendor_same(const char *a, const char *b);

/**
 * Splits an identifier behind its host name.
 *
 * @param uri The identifier.
 * @param[out] host_end Receives the number of characters up to the end of the
 * host name.
 * @return The path behind the host name, or null if the identifier has no host
 * name or no path.
 */
const char *x3pio_vendor_path(const char *uri, size_t *host_end);

#endif /* X3PIO_SRC_VENDOR_H */
