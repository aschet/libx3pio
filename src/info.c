/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief The checks and the copy of a description.
 */

#include "info.h"
#include "allocate.h"
#include "text.h"
#include "timestamp.h"
#include "transform.h"
#include "xml.h"
#include <math.h>

void x3pio_description_init(x3pio_description *description)
{
    *description = (x3pio_description){0};
    description->info.size[1] = 1;
    description->info.size[2] = 1;
    description->info.transformation = x3pio_identity();
}

void x3pio_description_free(x3pio_description *description)
{
    for (size_t i = 0; i < X3PIO_TEXT_COUNT; ++i)
    {
        free(description->texts[i]);
    }
    for (size_t i = 0; i < description->vendor_count; ++i)
    {
        free(description->vendor_ids[i]);
    }
    x3pio_release_strings(description->vendor_ids);
    free(description->point_path);
    free(description->point_md5);
    free(description->valid_path);
    free(description->valid_md5);
    free(description->checksum_file);
    x3pio_description_init(description);
}

bool x3pio_assign(char **field, const char *text, size_t size)
{
    char *copy = x3pio_copy_text(text, size);
    if (copy == NULL)
    {
        return false;
    }
    free(*field);
    *field = copy;
    return true;
}

bool x3pio_description_set_text(x3pio_description *description,
                                x3pio_text which, const char *text, size_t size)
{
    if (!x3pio_assign(&description->texts[which], text, size))
    {
        return false;
    }
    const char *value = description->texts[which];
    x3pio_metadata *m = &description->metadata;
    switch (which)
    {
    case X3PIO_TEXT_CREATOR:
        m->creator = value;
        break;
    case X3PIO_TEXT_MANUFACTURER:
        m->manufacturer = value;
        break;
    case X3PIO_TEXT_MODEL:
        m->model = value;
        break;
    case X3PIO_TEXT_SERIAL:
        m->serial = value;
        break;
    case X3PIO_TEXT_VERSION:
        m->version = value;
        break;
    case X3PIO_TEXT_PROBING_ID:
        m->probing_identification = value;
        break;
    case X3PIO_TEXT_COMMENT:
        m->comment = value;
        break;
    case X3PIO_TEXT_COUNT:
        break;
    }
    return true;
}

bool x3pio_description_add_vendor(x3pio_description *description,
                                  const char *id, size_t size)
{
    char *copy = x3pio_copy_text(id, size);
    char **grown = x3pio_allocate_strings(description->vendor_count + 1);
    if (copy == NULL || grown == NULL)
    {
        free(copy);
        x3pio_release_strings(grown);
        return false;
    }
    x3pio_copy_strings(grown, description->vendor_ids,
                       description->vendor_count);
    x3pio_release_strings(description->vendor_ids);
    grown[description->vendor_count++] = copy;
    description->vendor_ids = grown;
    return true;
}

bool x3pio_description_copy(x3pio_description *description,
                            const x3pio_info *info)
{
    description->info = *info;
    description->info.metadata = NULL;
    const x3pio_metadata *from = info->metadata;
    if (from == NULL)
    {
        return true;
    }
    description->metadata =
        (x3pio_metadata){.probing = from->probing,
                         .date = from->date,
                         .calibration_date = from->calibration_date};
    const char *const texts[X3PIO_TEXT_COUNT] = {
        from->creator, from->manufacturer,           from->model,  from->serial,
        from->version, from->probing_identification, from->comment};
    for (size_t i = 0; i < X3PIO_TEXT_COUNT; ++i)
    {
        if (texts[i] != NULL
            && !x3pio_description_set_text(description, (x3pio_text)i, texts[i],
                                           strlen(texts[i])))
        {
            return false;
        }
    }
    if (from->date.year == 0
        && x3pio_time_now(&description->metadata.date) != X3PIO_OK)
    {
        return false;
    }
    description->info.metadata = &description->metadata;
    return true;
}

static bool refuse(const char **message, const char *reason)
{
    *message = reason;
    return false;
}

static bool axis_check(const x3pio_axis *axis, bool may_be_auto,
                       const char **message)
{
    if (!axis->incremental && axis->type != X3PIO_INT16
        && axis->type != X3PIO_INT32 && axis->type != X3PIO_FLOAT
        && axis->type != X3PIO_DOUBLE)
    {
        return refuse(message, "A stored axis needs a type that files store");
    }
    if (isfinite(axis->increment) && axis->increment > 0.0)
    {
        return true;
    }
    if (may_be_auto && axis->increment == X3PIO_AUTO_INCREMENT
        && !axis->incremental && x3pio_integer_type(axis->type))
    {
        return true;
    }
    return refuse(message, "An increment must be finite and positive");
}

bool x3pio_info_check(const x3pio_info *info, bool may_be_auto,
                      const char **message)
{
    if (info->revision != X3PIO_AMD1 && info->revision != X3PIO_2017)
    {
        return refuse(message, "The revision is not one of the enumerators");
    }
    if (info->feature != X3PIO_SURFACE && info->feature != X3PIO_PROFILE
        && info->feature != X3PIO_POINT_CLOUD)
    {
        return refuse(message, "The feature type is not one of the "
                               "enumerators");
    }
    size_t count = 0;
    if (!x3pio_multiply(info->size[0], info->size[1], &count)
        || !x3pio_multiply(count, info->size[2], &count))
    {
        return refuse(message, "The size of the matrix is too large");
    }
    if (count == 0)
    {
        return refuse(message, "The size of the matrix must not be zero");
    }
    if (info->feature == X3PIO_PROFILE && info->size[1] != 1)
    {
        return refuse(message, "A profile has a matrix with one row");
    }
    for (size_t k = 0; k < 3; ++k)
    {
        if (!axis_check(&info->axes[k], may_be_auto, message))
        {
            return false;
        }
    }
    if (info->axes[2].incremental)
    {
        return refuse(message, "The z axis must be stored");
    }
    if (info->feature == X3PIO_POINT_CLOUD
        && (info->size[1] != 1 || info->size[2] != 1
            || info->axes[0].incremental || info->axes[1].incremental))
    {
        return refuse(message, "A point cloud is a list of points with stored "
                               "axes");
    }
    return x3pio_transformation_check(&info->transformation, message);
}

bool x3pio_metadata_check(const x3pio_info *info, const char **message)
{
    const x3pio_metadata *m = info->metadata;
    if (m == NULL)
    {
        return true;
    }
    if (m->probing != X3PIO_SOFTWARE && m->probing != X3PIO_CONTACTING
        && m->probing != X3PIO_NON_CONTACTING)
    {
        return refuse(message, "The metadata needs the kind of the probing "
                               "system");
    }
    if ((m->date.year != 0 && !x3pio_time_valid(&m->date))
        || (m->calibration_date.year != 0
            && !x3pio_time_valid(&m->calibration_date)))
    {
        return refuse(message, "A date of the metadata is invalid");
    }
    if (info->revision == X3PIO_2017 && m->calibration_date.year == 0)
    {
        return refuse(message, "ISO 25178-72:2017 requires a calibration "
                               "date; the revision of Amd 1 allows none");
    }
    const char *const texts[X3PIO_TEXT_COUNT] = {
        m->creator, m->manufacturer,           m->model,  m->serial,
        m->version, m->probing_identification, m->comment};
    for (size_t i = 0; i < X3PIO_TEXT_COUNT; ++i)
    {
        if (texts[i] != NULL && !x3pio_xml_text_valid(texts[i]))
        {
            return refuse(message, "A text of the metadata is not UTF-8 that "
                                   "XML can hold");
        }
    }
    return true;
}

size_t x3pio_info_stored_axes(const x3pio_info *info)
{
    size_t count = 0;
    for (size_t k = 0; k < 3; ++k)
    {
        count += info->axes[k].incremental ? 0U : 1U;
    }
    return count;
}

size_t x3pio_info_record_offset(const x3pio_info *info, size_t axis)
{
    size_t offset = 0;
    for (size_t k = 0; k < axis; ++k)
    {
        if (!info->axes[k].incremental)
        {
            offset += x3pio_type_size(info->axes[k].type);
        }
    }
    return offset;
}

size_t x3pio_info_record_size(const x3pio_info *info)
{
    return x3pio_info_record_offset(info, 3);
}

bool x3pio_info_has_integers(const x3pio_info *info)
{
    for (size_t k = 0; k < 3; ++k)
    {
        if (!info->axes[k].incremental
            && x3pio_integer_type(info->axes[k].type))
        {
            return true;
        }
    }
    return false;
}
