/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Putting the description together from what the scan of main.xml
 * collected.
 */

#include "allocate.h"
#include "text.h"
#include "timestamp.h"
#include "vendor.h"
#include "xml_state.h"
#include <limits.h>
#include <math.h>

/* The text of a leaf, without white space around it; empty if it is missing. */
static const char *leaf_text(const state *s, int id, size_t *size)
{
    const char *text = s->leaves[id] != NULL ? s->leaves[id] : "";
    *size = strlen(text);
    x3pio_trim(&text, size);
    return text;
}

static bool have(const state *s, int id)
{
    return s->leaf_seen[id];
}

/* A number from a leaf; the fallback if the leaf is missing or empty. */
static x3pio_status number_of(state *s, int id, double fallback, double *out)
{
    size_t size = 0;
    const char *text = leaf_text(s, id, &size);
    if (size == 0)
    {
        *out = fallback;
        return X3PIO_OK;
    }
    double value = 0.0;
    if (!x3pio_parse_number(&s->point, text, size, &value) || !isfinite(value))
    {
        return x3pio_fail(s->message, X3PIO_ERR_FORMAT,
                          "A number of main.xml is not valid");
    }
    *out = value;
    return X3PIO_OK;
}

static x3pio_status size_of_leaf(state *s, int id, size_t *out)
{
    size_t size = 0;
    const char *text = leaf_text(s, id, &size);
    double value = 0.0;
    if (!x3pio_parse_number(&s->point, text, size, &value) || !(value >= 0.0)
        || value != floor(value) || value > 9007199254740992.0
        || value > (double)SIZE_MAX)
    {
        return x3pio_fail(s->message, X3PIO_ERR_FORMAT,
                          "A size of main.xml is not valid");
    }
    *out = (size_t)value;
    return X3PIO_OK;
}

/* The revision that the text of the Revision element names, which is false for
 * a text that names none. The dashes that appear in real files instead of '-',
 * U+2010 to U+2015 and the minus sign U+2212 in UTF-8, count as a hyphen. */
static bool revision_of_text(const char *text, size_t size,
                             x3pio_revision *revision)
{
    static const char amd1[] = "ISO25178-72:2017/DAM1";
    static const char first[] = "ISO5436 - 2000";
    char normalized[sizeof amd1 + 8];
    size_t used = 0;
    for (size_t i = 0; i < size; ++i)
    {
        const unsigned char c0 = (unsigned char)text[i];
        char c = (char)c0;
        if (c0 == 0xE2 && i + 2 < size)
        {
            const unsigned char c1 = (unsigned char)text[i + 1];
            const unsigned char c2 = (unsigned char)text[i + 2];
            if ((c1 == 0x80 && c2 >= 0x90 && c2 <= 0x95)
                || (c1 == 0x88 && c2 == 0x92))
            {
                c = '-';
                i += 2;
            }
        }
        if (used >= sizeof normalized)
        {
            return false;
        }
        normalized[used++] = c;
    }
    /* A missing revision is the first one, as in files of the first
     * implementations. */
    if (used == 0
        || (used == sizeof first - 1 && memcmp(normalized, first, used) == 0))
    {
        *revision = X3PIO_2017;
        return true;
    }
    if (used == sizeof amd1 - 1 && memcmp(normalized, amd1, used) == 0)
    {
        *revision = X3PIO_AMD1;
        return true;
    }
    return false;
}

static bool parse_code(const char *text, size_t size, const char *codes,
                       size_t *index)
{
    if (size != 1)
    {
        return false;
    }
    const char c =
        (char)((text[0] >= 'a' && text[0] <= 'z') ? text[0] - 'a' + 'A'
                                                  : text[0]);
    const char *found = strchr(codes, c);
    if (found == NULL || c == '\0')
    {
        return false;
    }
    *index = (size_t)(found - codes);
    return true;
}

static x3pio_status build_axis(state *s, size_t k, double *offset)
{
    x3pio_axis *axis = &s->description->info.axes[k];
    const int base = L_AXIS_BASE + 4 * (int)k;
    size_t size = 0;
    if (!have(s, base + L_AXIS_TYPE))
    {
        return x3pio_fail(s->message, X3PIO_ERR_FORMAT,
                          "An axis has no AxisType");
    }
    const char *text = leaf_text(s, base + L_AXIS_TYPE, &size);
    size_t index = 0;
    if (!parse_code(text, size, "IA", &index))
    {
        return x3pio_fail(s->message, X3PIO_ERR_FORMAT,
                          "An axis has an unknown AxisType");
    }
    axis->incremental = index == 0;
    text = leaf_text(s, base + L_AXIS_DATA, &size);
    axis->type = X3PIO_DOUBLE;
    if (size == 0)
    {
        if (!axis->incremental)
        {
            return x3pio_fail(s->message, X3PIO_ERR_FORMAT,
                              "An absolute axis has no DataType");
        }
    }
    else if (parse_code(text, size, "ILFD", &index))
    {
        static const x3pio_type types[4] = {X3PIO_INT16, X3PIO_INT32,
                                            X3PIO_FLOAT, X3PIO_DOUBLE};
        axis->type = types[index];
    }
    else
    {
        return x3pio_fail(s->message, X3PIO_ERR_FORMAT,
                          "An axis has an unknown DataType");
    }
    x3pio_status status =
        number_of(s, base + L_AXIS_INCREMENT, 1.0, &axis->increment);
    if (status != X3PIO_OK)
    {
        return status;
    }
    return number_of(s, base + L_AXIS_OFFSET, 0.0, offset);
}

static x3pio_status build_rotation(state *s, int base,
                                   x3pio_transformation *place)
{
    for (int i = 0; i < 9; ++i)
    {
        if (!have(s, base + i))
        {
            return x3pio_fail(s->message, X3PIO_ERR_FORMAT,
                              "The rotation lacks an element");
        }
        double v = 0.0;
        const x3pio_status status = number_of(s, base + i, 0.0, &v);
        if (status != X3PIO_OK)
        {
            return status;
        }
        /* Elements a hair beyond +-1 come from rounding when writing. */
        if (fabs(v) > 1.0 + 1e-5)
        {
            return x3pio_fail(s->message, X3PIO_ERR_FORMAT,
                              "A rotation element lies outside [-1, 1]");
        }
        place->rotation[i] = x3pio_clamp_unit(v);
    }
    return X3PIO_OK;
}

static bool any_of(const state *s, int base, int count)
{
    for (int i = 0; i < count; ++i)
    {
        if (have(s, base + i))
        {
            return true;
        }
    }
    return false;
}

/* Copies the text of a leaf to a string that the description owns. */
static bool assign(state *s, char **field, int id)
{
    size_t size = 0;
    const char *text = leaf_text(s, id, &size);
    if (!x3pio_assign(field, text, size))
    {
        x3pio_xml_fail_memory(s);
        return false;
    }
    return true;
}

/* A date from a leaf; a text that is no date, such as "N/A", is none. */
static void date_of(const state *s, int id, x3pio_time *date)
{
    size_t size = 0;
    const char *text = leaf_text(s, id, &size);
    char buffer[64];
    if (size < sizeof buffer)
    {
        memcpy(buffer, text, size);
        buffer[size] = '\0';
        if (!x3pio_time_parse(buffer, date))
        {
            *date = (x3pio_time){0};
        }
    }
}

static x3pio_status build_metadata(state *s)
{
    x3pio_description *d = s->description;
    d->info.metadata = &d->metadata;
    date_of(s, L_DATE, &d->metadata.date);
    date_of(s, L_CALIBRATION, &d->metadata.calibration_date);
    size_t size = 0;
    const char *text = leaf_text(s, L_PROBING_TYPE, &size);
    d->metadata.probing = X3PIO_PROBING_UNKNOWN;
    if (x3pio_equals_nocase(text, size, "contacting"))
    {
        d->metadata.probing = X3PIO_CONTACTING;
    }
    else if (x3pio_equals_nocase(text, size, "noncontacting"))
    {
        d->metadata.probing = X3PIO_NON_CONTACTING;
    }
    else if (x3pio_equals_nocase(text, size, "software"))
    {
        d->metadata.probing = X3PIO_SOFTWARE;
    }
    static const int leaves[X3PIO_TEXT_COUNT] = {
        L_CREATOR, L_MANUFACTURER, L_MODEL,  L_SERIAL,
        L_VERSION, L_PROBING_ID,   L_COMMENT};
    for (size_t i = 0; i < X3PIO_TEXT_COUNT; ++i)
    {
        /* A comment keeps its white space. */
        if (i == X3PIO_TEXT_COMMENT)
        {
            text = s->leaves[L_COMMENT] != NULL ? s->leaves[L_COMMENT] : "";
            size = strlen(text);
        }
        else
        {
            text = leaf_text(s, leaves[i], &size);
        }
        if (!x3pio_description_set_text(d, (x3pio_text)i, text, size))
        {
            return x3pio_fail(s->message, X3PIO_ERR_MEMORY, "Out of memory");
        }
    }
    return X3PIO_OK;
}

/* Checks what was seen of the Datum elements against the axes. */
static x3pio_status check_datums(const state *s)
{
    const x3pio_info *info = &s->description->info;
    const datum_summary *sum = &s->summary;
    if (sum->count != (uint64_t)x3pio_info_points(info))
    {
        return x3pio_fail(s->message, X3PIO_ERR_FORMAT,
                          "DataList does not hold a Datum for every point");
    }
    if (sum->fields != 0 && sum->fields != x3pio_info_stored_axes(info))
    {
        return x3pio_fail(
            s->message, X3PIO_ERR_FORMAT,
            "A Datum does not hold a number for every axis that is stored");
    }
    size_t column = 0;
    for (size_t k = 0; k < 3 && sum->fields != 0; ++k)
    {
        if (info->axes[k].incremental)
        {
            continue;
        }
        if (x3pio_integer_type(info->axes[k].type))
        {
            const double limit =
                info->axes[k].type == X3PIO_INT16 ? 32768.0 : 2147483648.0;
            if (sum->fraction[column] || !(sum->lowest[column] >= -limit)
                || !(sum->highest[column] < limit))
            {
                return x3pio_fail(s->message, X3PIO_ERR_FORMAT,
                                  "A Datum holds a number that is no value of "
                                  "an integer axis");
            }
        }
        ++column;
    }
    return X3PIO_OK;
}

x3pio_status x3pio_xml_finish(state *s)
{
    x3pio_description *d = s->description;
    x3pio_info *info = &d->info;
    const char **m = s->message;
    if (!s->root_seen)
    {
        return x3pio_fail(m, X3PIO_ERR_FORMAT,
                          "main.xml has no ISO5436_2 element");
    }
    if (!s->container_seen[E_RECORD1])
    {
        return x3pio_fail(m, X3PIO_ERR_FORMAT, "main.xml has no Record1");
    }
    if (!s->container_seen[E_AXES])
    {
        return x3pio_fail(m, X3PIO_ERR_FORMAT, "Record1 has no Axes");
    }
    double offsets[3] = {0, 0, 0};
    for (size_t k = 0; k < 3; ++k)
    {
        if (!s->container_seen[E_AXIS_X + k])
        {
            return x3pio_fail(m, X3PIO_ERR_FORMAT,
                              "Axes lacks one of CX, CY and CZ");
        }
        const x3pio_status status = build_axis(s, k, &offsets[k]);
        if (status != X3PIO_OK)
        {
            return status;
        }
    }
    memcpy(info->transformation.offset, offsets, sizeof offsets);
    x3pio_status status = X3PIO_OK;
    if (any_of(s, L_ROTATION_AXES, 9) || s->container_seen[E_ROTATION_AXES])
    {
        status = build_rotation(s, L_ROTATION_AXES, &info->transformation);
    }
    else if (any_of(s, L_ROTATION_RECORD, 9)
             || s->container_seen[E_ROTATION_RECORD])
    {
        status = build_rotation(s, L_ROTATION_RECORD, &info->transformation);
    }
    if (status != X3PIO_OK)
    {
        return status;
    }
    if (!have(s, L_FEATURE))
    {
        return x3pio_fail(m, X3PIO_ERR_FORMAT, "Record1 has no FeatureType");
    }
    size_t size = 0;
    const char *text = leaf_text(s, L_FEATURE, &size);
    x3pio_feature feature = X3PIO_SURFACE;
    if (x3pio_equals_nocase(text, size, "prf"))
    {
        feature = X3PIO_PROFILE;
    }
    else if (x3pio_equals_nocase(text, size, "sur"))
    {
        feature = X3PIO_SURFACE;
    }
    else if (x3pio_equals_nocase(text, size, "pcl"))
    {
        feature = X3PIO_POINT_CLOUD;
    }
    else
    {
        return x3pio_fail(m, X3PIO_ERR_FORMAT,
                          "Record1 has an unknown FeatureType");
    }
    if (s->container_seen[E_RECORD2])
    {
        status = build_metadata(s);
        if (status != X3PIO_OK)
        {
            return status;
        }
    }
    if (!s->container_seen[E_RECORD3])
    {
        return x3pio_fail(m, X3PIO_ERR_FORMAT, "main.xml has no Record3");
    }
    const bool matrix = s->container_seen[E_MATRIX];
    const bool list = have(s, L_LIST);
    if (matrix == list)
    {
        return x3pio_fail(m, X3PIO_ERR_FORMAT,
                          "Record3 needs exactly one of MatrixDimension and "
                          "ListDimension");
    }
    if (matrix)
    {
        size_t u = 0;
        size_t v = 0;
        size_t w = 0;
        if (!have(s, L_SIZE_X) || !have(s, L_SIZE_Y) || !have(s, L_SIZE_Z))
        {
            return x3pio_fail(m, X3PIO_ERR_FORMAT,
                              "MatrixDimension needs SizeX, SizeY and SizeZ");
        }
        status = size_of_leaf(s, L_SIZE_X, &u);
        if (status == X3PIO_OK)
        {
            status = size_of_leaf(s, L_SIZE_Y, &v);
        }
        if (status == X3PIO_OK)
        {
            status = size_of_leaf(s, L_SIZE_Z, &w);
        }
        if (status != X3PIO_OK)
        {
            return status;
        }
        info->size[0] = u;
        info->size[1] = v;
        info->size[2] = w;
    }
    else
    {
        size_t count = 0;
        status = size_of_leaf(s, L_LIST, &count);
        if (status != X3PIO_OK)
        {
            return status;
        }
        info->size[0] = count;
        info->size[1] = 1;
        info->size[2] = 1;
    }
    /* The data is what counts if the feature type disagrees with it. */
    info->feature = feature;
    if (list)
    {
        info->feature = X3PIO_POINT_CLOUD;
    }
    else if (feature == X3PIO_POINT_CLOUD
             || (feature == X3PIO_PROFILE && info->size[1] != 1))
    {
        info->feature = X3PIO_SURFACE;
    }
    text = leaf_text(s, L_REVISION, &size);
    /* A revision that is not known may store its data differently. */
    if (!revision_of_text(text, size, &info->revision))
    {
        return x3pio_fail(m, X3PIO_ERR_FORMAT,
                          "The revision is not one that the library reads");
    }
    /* Only Amd 1 allows several vendor identifiers. */
    if (d->vendor_count > 1)
    {
        info->revision = X3PIO_AMD1;
    }
    const char *reason = "";
    if (!x3pio_info_check(info, false, &reason))
    {
        return x3pio_fail(m, X3PIO_ERR_FORMAT, reason);
    }

    const bool link = s->container_seen[E_DATALINK];
    if (link == s->container_seen[E_DATALIST])
    {
        return x3pio_fail(m, X3PIO_ERR_FORMAT,
                          "Record3 needs exactly one of DataLink and DataList");
    }
    if (link)
    {
        if (!have(s, L_POINT_LINK) || leaf_text(s, L_POINT_LINK, &size) == NULL
            || size == 0)
        {
            return x3pio_fail(m, X3PIO_ERR_FORMAT,
                              have(s, L_POINT_LINK) ? "PointDataLink is empty"
                                                    : "DataLink has no "
                                                      "PointDataLink");
        }
        d->binary = true;
        if (!assign(s, &d->point_path, L_POINT_LINK)
            || !assign(s, &d->point_md5, L_POINT_MD5)
            || !assign(s, &d->valid_path, L_VALID_LINK)
            || !assign(s, &d->valid_md5, L_VALID_MD5))
        {
            return X3PIO_ERR_MEMORY;
        }
    }
    else
    {
        status = check_datums(s);
        if (status != X3PIO_OK)
        {
            return status;
        }
    }
    text = leaf_text(s, L_CHECKSUM_FILE, &size);
    if (!x3pio_assign(&d->checksum_file, size > 0 ? text : X3PIO_CHECKSUM_FILE,
                      size > 0 ? size : strlen(X3PIO_CHECKSUM_FILE)))
    {
        return X3PIO_ERR_MEMORY;
    }
    return X3PIO_OK;
}
