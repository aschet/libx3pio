/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * The description of an x3p file and the buffers of its points.
 *
 * A description and the buffers are plain structures of the program. Lengths
 * are in metres. A description that was zeroed is the start of a surface in the
 * revision of Amd 1; its rotation has to be set, for example to that of
 * x3pio_identity().
 */

#ifndef X3PIO_TYPES_H
#define X3PIO_TYPES_H

#include <x3pio/x3pio_export.h>

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/** The result of a function that can fail. */
typedef enum x3pio_status
{
    /** The call succeeded. */
    X3PIO_OK = 0,
    /**
     * An argument is invalid, for example a null pointer, a buffer that is
     * missing or a description that cannot be written.
     */
    X3PIO_ERR_ARGUMENT = 1,
    /**
     * The call is not valid in the current state of the handle, for example
     * writing to a file that is finished.
     */
    X3PIO_ERR_STATE = 2,
    /** A file could not be opened, read or written. */
    X3PIO_ERR_IO = 3,
    /** The data is not an x3p file, is damaged or is truncated. */
    X3PIO_ERR_FORMAT = 4,
    /** The file needs a feature that the library does not have. */
    X3PIO_ERR_UNSUPPORTED = 5,
    /** A number does not fit the type that has to hold it. */
    X3PIO_ERR_RANGE = 6,
    /**
     * A checksum that the file states does not match the data. It is the one
     * failure after which the data is there: see x3pio_open_file() and
     * x3pio_read().
     */
    X3PIO_ERR_CHECKSUM = 7,
    /** An allocation failed. */
    X3PIO_ERR_MEMORY = 8
} x3pio_status;

/**
 * Returns a short English text for a status.
 *
 * @param[in] status The status.
 * @return A string that stays valid for the life of the program.
 */
X3PIO_API const char *x3pio_status_string(x3pio_status status);

/** The type of the numbers of an axis or of a buffer. */
typedef enum x3pio_type
{
    /** `int16_t`, `I` in files. */
    X3PIO_INT16 = 0,
    /** `int32_t`, `L` in files. */
    X3PIO_INT32 = 1,
    /** `float`: IEEE 754 binary32, `F` in files. */
    X3PIO_FLOAT = 2,
    /** `double`: IEEE 754 binary64, `D` in files. */
    X3PIO_DOUBLE = 3,
    /** `uint8_t`, the type of the buffer of validity. Not stored by axes. */
    X3PIO_UINT8 = 4
} x3pio_type;

/**
 * Returns the number of bytes of a type.
 *
 * @param[in] type The type.
 * @return The size, or 0 for a value that is no type.
 */
X3PIO_API size_t x3pio_type_size(x3pio_type type);

/** What the numbers of a buffer of x, y or z mean. */
typedef enum x3pio_values
{
    /**
     * The numbers as the file holds them, without a unit, in the type of the
     * axis. Only axes that are stored have such numbers.
     */
    X3PIO_STORED = 0,
    /**
     * Metres in the view coordinate system, the one of the instrument. A buffer
     * holds `float` or `double`.
     */
    X3PIO_VIEW = 1,
    /**
     * Metres in the global coordinate system, the one of the part or of the
     * machine: the view coordinates rotated and then shifted by the
     * transformation of the description. A buffer holds `float` or `double`.
     */
    X3PIO_GLOBAL = 2
} x3pio_values;

/** The kind of the data, the element FeatureType. */
typedef enum x3pio_feature
{
    /** A matrix of points that have their neighbours, `SUR`. */
    X3PIO_SURFACE = 0,
    /** A line of points, `PRF`. */
    X3PIO_PROFILE = 1,
    /** A list of points without an order, `PCL`. */
    X3PIO_POINT_CLOUD = 2
} x3pio_feature;

/** The revision of the standard. */
typedef enum x3pio_revision
{
    /** ISO 25178-72:2017/Amd 1:2020, named `ISO25178-72:2017/DAM1`. */
    X3PIO_AMD1 = 0,
    /**
     * ISO 25178-72:2017, named `ISO5436 - 2000` in the file. It is also the
     * revision of the files of the openGPS library.
     */
    X3PIO_2017 = 1
} x3pio_revision;

/** The kind of the probing system. */
typedef enum x3pio_probing
{
    /** Not stated. Metadata cannot be written without a kind. */
    X3PIO_PROBING_UNKNOWN = 0,
    /** `Software`: synthetic or filtered data. */
    X3PIO_SOFTWARE = 1,
    /** `Contacting`: a stylus. */
    X3PIO_CONTACTING = 2,
    /** `NonContacting`: optical or other. */
    X3PIO_NON_CONTACTING = 3
} x3pio_probing;

/**
 * The increment of a stored axis of integers that the writer chooses from the
 * points, which then have to come with one call of x3pio_write().
 */
#define X3PIO_AUTO_INCREMENT 0.0

/** An axis, one of x, y and z. */
typedef struct x3pio_axis
{
    /**
     * An incremental axis is not stored: the coordinate is the index of the
     * point times the increment. A stored axis, `A` in files, has a number for
     * every point. The z axis is stored.
     */
    bool incremental;
    /** The type of the numbers of a stored axis; not #X3PIO_UINT8. */
    x3pio_type type;
    /**
     * The step of an incremental axis in metres, or the factor that turns the
     * stored numbers of an axis into metres. Positive and finite, or
     * #X3PIO_AUTO_INCREMENT for a stored axis of integers.
     */
    double increment;
} x3pio_axis;

/**
 * The place of the view coordinate system in the global one: `global =
 * rotation * view + offset`.
 */
typedef struct x3pio_transformation
{
    /** The rotation matrix in row-major order: r11 r12 r13 r21 ... r33. */
    double rotation[9];
    /** The offset in metres along x, y and z. */
    double offset[3];
} x3pio_transformation;

/** A date and a time. */
typedef struct x3pio_time
{
    /** The year, 1 to 9999; 0 says that there is no date. */
    int year;
    /** The month, 1 to 12. */
    int month;
    /** The day of the month, 1 to 31. */
    int day;
    /** The hour, 0 to 23. */
    int hour;
    /** The minute, 0 to 59. */
    int minute;
    /** The second, 0 to 59. */
    int second;
    /** The microsecond, 0 to 999999. */
    int microsecond;
    /** Whether a zone is stated. */
    bool has_offset;
    /** The offset from UTC in minutes, -840 to 840. Used if `has_offset`. */
    int utc_offset_minutes;
} x3pio_time;

/**
 * The metadata of a file, Record2. A text is UTF-8 and may be null, which is
 * an empty text.
 */
typedef struct x3pio_metadata
{
    /** Who created the data set. */
    const char *creator;
    /** The maker of the instrument. */
    const char *manufacturer;
    /** The model of the instrument. */
    const char *model;
    /** The serial number of the instrument. */
    const char *serial;
    /** The version of the software or the firmware. */
    const char *version;
    /** What identifies the probing system. */
    const char *probing_identification;
    /** A comment. */
    const char *comment;
    /** The kind of the probing system. */
    x3pio_probing probing;
    /** When the data was taken. With a year of 0, a writer takes the time of
     * the call that creates the file. */
    x3pio_time date;
    /**
     * When the instrument was last calibrated; a year of 0 says that it was
     * not. The revision of 2017 requires a date, so such a file cannot be
     * written without one.
     */
    x3pio_time calibration_date;
} x3pio_metadata;

/** The description of a file. */
typedef struct x3pio_info
{
    /** The revision of the standard. */
    x3pio_revision revision;
    /** The kind of the data. */
    x3pio_feature feature;
    /**
     * The number of points along u, v and w: the columns, the rows and the
     * layers of a matrix. A profile has one row. A point cloud of n points is
     * {n, 1, 1}. The points are stored with u changing fastest and w slowest.
     */
    size_t size[3];
    /** The axes x, y and z. All axes of a point cloud are stored. */
    x3pio_axis axes[3];
    /** Where the view lies in the global system. */
    x3pio_transformation transformation;
    /** The metadata, or null for a file without it. */
    const x3pio_metadata *metadata;
} x3pio_info;

/**
 * The description of a surface: x and y are incremental and z is stored. The
 * revision is that of Amd 1, the transformation is the identity and there is no
 * metadata. The increment of z is 1, or #X3PIO_AUTO_INCREMENT for integers.
 *
 * @param columns The number of points along u.
 * @param rows The number of points along v.
 * @param dx The step along x in metres.
 * @param dy The step along y in metres.
 * @param z The type of z.
 * @return The description.
 */
X3PIO_API x3pio_info x3pio_surface(size_t columns, size_t rows, double dx,
                                   double dy, x3pio_type z);

/**
 * The description of a profile, as x3pio_surface() with one row.
 *
 * @param points The number of points.
 * @param dx The step along x in metres.
 * @param z The type of z.
 * @return The description.
 */
X3PIO_API x3pio_info x3pio_profile(size_t points, double dx, x3pio_type z);

/**
 * The description of a point cloud: x, y and z are stored.
 *
 * @param points The number of points.
 * @param type The type of x, y and z.
 * @return The description, with the increments as x3pio_surface() sets that of
 * z.
 */
X3PIO_API x3pio_info x3pio_point_cloud(size_t points, x3pio_type type);

/**
 * A buffer of the program that receives one number per point: x, y, z or the
 * validity of the points.
 */
typedef struct x3pio_channel
{
    /** The number of the first point, or null if the channel is not bound. */
    void *data;
    /** The type of the numbers. */
    x3pio_type type;
    /**
     * The distance in bytes to the next number along u, v and w. A stride of 0
     * packs the numbers: along u the size of the type, along v the numbers of
     * a row one after the other, along w the rows of a layer. A stride may be
     * negative, for example for an image whose first row is at the bottom.
     */
    ptrdiff_t stride[3];
} x3pio_channel;

/** A buffer of the program that gives one number per point, as
 * x3pio_channel. */
typedef struct x3pio_const_channel
{
    /** The number of the first point, or null if the channel is not bound. */
    const void *data;
    /** The type of the numbers. */
    x3pio_type type;
    /** The strides, as those of x3pio_channel. */
    ptrdiff_t stride[3];
} x3pio_const_channel;

/** The buffers that receive points. A channel that is not set is not bound. */
typedef struct x3pio_buffers
{
    /** The x coordinates. */
    x3pio_channel x;
    /** The y coordinates. */
    x3pio_channel y;
    /** The z coordinates. */
    x3pio_channel z;
    /** For each point, 1 if it was measured and 0 if not; #X3PIO_UINT8. */
    x3pio_channel valid;
} x3pio_buffers;

/** The buffers that give points, as x3pio_buffers. */
typedef struct x3pio_const_buffers
{
    /** The x coordinates. */
    x3pio_const_channel x;
    /** The y coordinates. */
    x3pio_const_channel y;
    /** The z coordinates. */
    x3pio_const_channel z;
    /** For each point, 0 if it was not measured; #X3PIO_UINT8. */
    x3pio_const_channel valid;
} x3pio_const_buffers;

/**
 * A box of points of the matrix. The buffers of a call with a region hold the
 * points of the region only, the first of them at the pointer of a channel.
 */
typedef struct x3pio_region
{
    /** The index of the first point along u, v and w. */
    size_t first[3];
    /** The number of points along u, v and w, at least 1 each. */
    size_t count[3];
} x3pio_region;

#ifdef __cplusplus
}
#endif

#endif /* X3PIO_TYPES_H */
