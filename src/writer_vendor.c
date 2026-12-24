/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief The files of vendors in a container being written.
 */

#include "allocate.h"
#include "text.h"
#include "vendor.h"
#include "writer.h"

static bool has_id(const x3pio_writer *writer, const char *id)
{
    for (size_t i = 0; i < writer->description.vendor_count; ++i)
    {
        if (strcmp(writer->description.vendor_ids[i], id) == 0)
        {
            return true;
        }
    }
    return false;
}

/* Tells whether one normalized path lies below the other, so that one would be
 * a file and the other a folder. */
static bool lies_below(const char *path, const char *folder)
{
    const size_t size = strlen(folder);
    return strncmp(path, folder, size) == 0 && path[size] == '/';
}

/* Adds a file of a vendor under a name of the container. In Amd 1 an identifier
 * that names a file in the container already, with the same content, shares it;
 * otherwise a name is used once. */
static x3pio_status add_vendor_checked(x3pio_writer *writer, const char *id,
                                       const char *name, const void *content,
                                       size_t size, bool amd1)
{
    char *key = NULL;
    x3pio_status status = x3pio_member_path(name, strlen(name), &key);
    if (status == X3PIO_ERR_MEMORY)
    {
        return x3pio_fail(&writer->message, status, "Out of memory");
    }
    if (status != X3PIO_OK)
    {
        return x3pio_fail(
            &writer->message, X3PIO_ERR_ARGUMENT,
            "The name does not point to a member of the container");
    }
    if (x3pio_is_reserved_name(key))
    {
        free(key);
        return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                          "The name is one that the format uses");
    }
    bool share = false;
    for (size_t i = 0; i < writer->vendor_file_count; ++i)
    {
        const x3pio_vendor_entry *entry = &writer->vendor_files[i];
        char *other = NULL;
        const x3pio_status other_status =
            x3pio_member_path(entry->name, strlen(entry->name), &other);
        if (other_status == X3PIO_ERR_MEMORY)
        {
            free(key);
            return x3pio_fail(&writer->message, other_status, "Out of memory");
        }
        if (other_status != X3PIO_OK)
        {
            continue;
        }
        const bool same = strcmp(other, key) == 0;
        const bool folder = lies_below(other, key) || lies_below(key, other);
        free(other);
        if (folder)
        {
            free(key);
            return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                              "The name would be both a file and a folder of "
                              "the container");
        }
        if (same)
        {
            if (amd1 && entry->size == size
                && (size == 0 || memcmp(entry->content, content, size) == 0))
            {
                share = true;
                continue;
            }
            free(key);
            return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                              "The container has a file of that name already");
        }
    }
    free(key);

    /* Nothing was refused: commit. The file comes first, as an identifier
     * that cannot be added takes it back. */
    if (!share)
    {
        char *name_copy = x3pio_strdup(name);
        unsigned char *content_copy = x3pio_allocate(size);
        x3pio_vendor_entry *files =
            x3pio_allocate_array(writer->vendor_file_count + 1, sizeof *files);
        if (name_copy == NULL || content_copy == NULL || files == NULL)
        {
            free(name_copy);
            free(content_copy);
            free(files);
            return x3pio_fail(&writer->message, X3PIO_ERR_MEMORY,
                              "Out of memory");
        }
        if (size > 0)
        {
            memcpy(content_copy, content, size);
        }
        if (writer->vendor_file_count > 0)
        {
            memcpy(files, writer->vendor_files,
                   writer->vendor_file_count * sizeof *files);
        }
        free(writer->vendor_files);
        writer->vendor_files = files;
        writer->vendor_files[writer->vendor_file_count++] =
            (x3pio_vendor_entry){name_copy, content_copy, size};
    }
    if (!has_id(writer, id))
    {
        if (!x3pio_description_add_vendor(&writer->description, id, strlen(id)))
        {
            if (!share)
            {
                --writer->vendor_file_count;
                free(writer->vendor_files[writer->vendor_file_count].name);
                free(writer->vendor_files[writer->vendor_file_count].content);
            }
            return x3pio_fail(&writer->message, X3PIO_ERR_MEMORY,
                              "Out of memory");
        }
    }
    return X3PIO_OK;
}

/* Adds an identifier without a file. */
static x3pio_status append_id(x3pio_writer *writer, const char *id)
{
    if (!x3pio_description_add_vendor(&writer->description, id, strlen(id)))
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    return X3PIO_OK;
}

/* Tells whether a file of the container has the name, which is normalized. */
static bool has_file(x3pio_writer *writer, const char *name, bool *found)
{
    char *key = NULL;
    if (x3pio_member_path(name, strlen(name), &key) != X3PIO_OK)
    {
        return false;
    }
    *found = false;
    for (size_t i = 0; i < writer->vendor_file_count && !*found; ++i)
    {
        char *other = NULL;
        if (x3pio_member_path(writer->vendor_files[i].name,
                              strlen(writer->vendor_files[i].name), &other)
            == X3PIO_OK)
        {
            *found = strcmp(other, key) == 0;
            free(other);
        }
    }
    free(key);
    return true;
}

/* Amd 1: the identifier names the file, and the file lies where it says. An
 * identifier that was registered without a file takes its file here. */
static x3pio_status add_with_id(x3pio_writer *writer, const char *id,
                                const void *content, size_t size)
{
    if (!x3pio_vendor_host_is_plain(id, strlen(id)))
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                          "A vendor id names a domain name without a user "
                          "name or a port");
    }
    char *name = NULL;
    x3pio_status status = x3pio_vendor_member(id, strlen(id), &name);
    if (status == X3PIO_ERR_MEMORY)
    {
        return x3pio_fail(&writer->message, status, "Out of memory");
    }
    if (status != X3PIO_OK)
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                          "A vendor id must be a URI with a host name and a "
                          "path to a file");
    }
    bool named = false;
    if (has_id(writer, id) && has_file(writer, name, &named) && named)
    {
        free(name);
        return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                          "The vendor id is registered already");
    }
    status = add_vendor_checked(writer, id, name, content, size, true);
    free(name);
    return status;
}

/* ISO 25178-72:2017 has one identifier for all files, the vendor, and the
 * files lie under any name. The identifier of a file is the vendor and the
 * name. */
static x3pio_status add_below_vendor(x3pio_writer *writer, const char *id,
                                     const void *content, size_t size)
{
    const char *text = id;
    size_t text_size = strlen(id);
    x3pio_trim(&text, &text_size);
    const char *path = NULL;
    char *vendor = NULL;
    if (writer->description.vendor_count > 0)
    {
        /* The identifier may lie below the vendor that the file has. */
        const char *base = writer->description.vendor_ids[0];
        size_t base_size = strlen(base);
        x3pio_vendor_base(&base, &base_size);
        if (text_size > base_size + 1 && memcmp(text, base, base_size) == 0
            && text[base_size] == '/')
        {
            path = text + base_size + 1;
            vendor = x3pio_strdup(writer->description.vendor_ids[0]);
        }
    }
    if (path == NULL)
    {
        size_t host_end = 0;
        path = x3pio_vendor_path(id, &host_end);
        if (path == NULL)
        {
            return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                              "A vendor id of a file is a URI with a host name "
                              "and a path");
        }
        const size_t start = (size_t)(text - id);
        vendor = x3pio_copy_text(text, host_end - start);
    }
    if (vendor == NULL)
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    x3pio_status status = X3PIO_OK;
    if (writer->description.vendor_count > 0
        && !x3pio_vendor_same(writer->description.vendor_ids[0], vendor))
    {
        status = x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                            "ISO 25178-72:2017 allows one vendor id for all "
                            "files");
    }
    else
    {
        char *name = x3pio_copy_text(path, strlen(path));
        if (name == NULL)
        {
            status =
                x3pio_fail(&writer->message, X3PIO_ERR_MEMORY, "Out of memory");
        }
        else
        {
            const char *trimmed = name;
            size_t name_size = strlen(name);
            x3pio_trim(&trimmed, &name_size);
            name[name_size] = '\0';
            status = add_vendor_checked(writer,
                                        writer->description.vendor_count > 0
                                            ? writer->description.vendor_ids[0]
                                            : vendor,
                                        name, content, size, false);
            free(name);
        }
    }
    free(vendor);
    return status;
}

/* An identifier without a file. */
static x3pio_status add_without_file(x3pio_writer *writer, const char *id)
{
    const char *text = id;
    size_t size = strlen(id);
    x3pio_trim(&text, &size);
    if (size == 0)
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                          "A vendor id is not empty");
    }
    if (writer->description.info.revision == X3PIO_AMD1)
    {
        if (has_id(writer, id))
        {
            return x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                              "The vendor id is registered already");
        }
        return append_id(writer, id);
    }
    if (writer->description.vendor_count > 0)
    {
        return x3pio_vendor_same(writer->description.vendor_ids[0], id)
                   ? X3PIO_OK
                   : x3pio_fail(&writer->message, X3PIO_ERR_ARGUMENT,
                                "ISO 25178-72:2017 allows one vendor id for "
                                "all files");
    }
    return append_id(writer, id);
}

x3pio_status x3pio_vendor_add(x3pio_writer *writer, const char *id,
                              const void *data, size_t size)
{
    if (writer == NULL || id == NULL || (data == NULL && size != 0))
    {
        return X3PIO_ERR_ARGUMENT;
    }
    if (writer->finished || writer->failed)
    {
        return x3pio_fail(&writer->message, X3PIO_ERR_STATE,
                          "The file is finished");
    }
    if (data == NULL)
    {
        return add_without_file(writer, id);
    }
    return writer->description.info.revision == X3PIO_AMD1
               ? add_with_id(writer, id, data, size)
               : add_below_vendor(writer, id, data, size);
}
