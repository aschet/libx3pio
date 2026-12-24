/*
 * SPDX-FileCopyrightText: 2026 Thomas Ascher <thomas.ascher@gmx.at>
 *
 * SPDX-License-Identifier: MIT
 */

/**
 * @file
 * @brief Reading main.xml with Expat: the parse, fed in chunks.
 */

#include "allocate.h"
#include "text.h"
#include "xml.h"
#include "xml_state.h"
#include <math.h>

static void release_state(state *s)
{
    for (int i = 0; i < L_COUNT; ++i)
    {
        free(s->leaves[i]);
    }
    free(s->queue);
    x3pio_buffer_free(&s->text);
    if (s->parser != NULL)
    {
        XML_ParserFree(s->parser);
    }
}

/* Sets up the parse, for a description or, without one, for Datum elements. */
static x3pio_status start_state(state *s, x3pio_description *description,
                                const char **message)
{
    *s = (state){0};
    s->message = message;
    s->collecting = -1;
    s->point = x3pio_decimal_point_now();
    s->description = description;
    for (size_t k = 0; k < 3; ++k)
    {
        s->summary.lowest[k] = INFINITY;
        s->summary.highest[k] = -INFINITY;
    }
    x3pio_buffer_init(&s->text);
    s->parser = XML_ParserCreate(NULL);
    if (s->parser == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    XML_SetUserData(s->parser, s);
    XML_SetElementHandler(s->parser, x3pio_xml_on_start, x3pio_xml_on_end);
    XML_SetCharacterDataHandler(s->parser, x3pio_xml_on_characters);
    XML_SetEntityDeclHandler(s->parser, x3pio_xml_on_entity_declaration);
    return X3PIO_OK;
}

/* Feeds the parser one chunk of the supplier. */
static x3pio_status feed(state *s, x3pio_xml_pull pull, void *user,
                         unsigned char *chunk, bool *last, const char **message)
{
    size_t got = 0;
    const x3pio_status status = pull(user, chunk, PARSE_CHUNK, &got, message);
    if (status != X3PIO_OK)
    {
        return status;
    }
    *last = got == 0;
    s->message = message;
    const enum XML_Status parsed =
        XML_Parse(s->parser, (const char *)chunk, (int)got, *last ? 1 : 0);
    if (s->status != X3PIO_OK)
    {
        return s->status;
    }
    if (parsed == XML_STATUS_ERROR)
    {
        return XML_GetErrorCode(s->parser) == XML_ERROR_NO_MEMORY
                   ? x3pio_fail(message, X3PIO_ERR_MEMORY, "Out of memory")
                   : x3pio_fail(message, X3PIO_ERR_FORMAT,
                                XML_ErrorString(XML_GetErrorCode(s->parser)));
    }
    return X3PIO_OK;
}

x3pio_status x3pio_xml_parse(x3pio_xml_pull pull, void *user,
                             x3pio_description *description,
                             const char **message)
{
    state s;
    x3pio_status status = start_state(&s, description, message);
    unsigned char *chunk = x3pio_allocate(PARSE_CHUNK);
    if (status == X3PIO_OK && chunk == NULL)
    {
        status = x3pio_fail(message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    bool last = false;
    while (status == X3PIO_OK && !last)
    {
        status = feed(&s, pull, user, chunk, &last, message);
    }
    if (status == X3PIO_OK)
    {
        status = x3pio_xml_finish(&s);
    }
    free(chunk);
    release_state(&s);
    return status;
}

struct x3pio_datums
{
    state s;
    x3pio_xml_pull pull;
    void *user;
    bool ended;
    unsigned char chunk[PARSE_CHUNK];
};

x3pio_status x3pio_datums_open(x3pio_xml_pull pull, void *user,
                               x3pio_datums **datums, const char **message)
{
    *datums = NULL;
    x3pio_datums *d = x3pio_allocate(sizeof *d);
    if (d == NULL)
    {
        return x3pio_fail(message, X3PIO_ERR_MEMORY, "Out of memory");
    }
    const x3pio_status status = start_state(&d->s, NULL, message);
    if (status != X3PIO_OK)
    {
        release_state(&d->s);
        free(d);
        return status;
    }
    d->pull = pull;
    d->user = user;
    d->ended = false;
    *datums = d;
    return X3PIO_OK;
}

x3pio_status x3pio_datums_next(x3pio_datums *datums, double values[3],
                               size_t *fields, const char **message)
{
    state *s = &datums->s;
    while (s->queue_head == s->queue_count)
    {
        s->queue_head = 0;
        s->queue_count = 0;
        if (datums->ended)
        {
            return x3pio_fail(message, X3PIO_ERR_FORMAT,
                              "DataList ends before all points");
        }
        const x3pio_status status =
            feed(s, datums->pull, datums->user, datums->chunk, &datums->ended,
                 message);
        if (status != X3PIO_OK)
        {
            return status;
        }
    }
    const datum *next = &s->queue[s->queue_head++];
    memcpy(values, next->values, sizeof next->values);
    *fields = next->fields;
    return X3PIO_OK;
}

void x3pio_datums_close(x3pio_datums *datums)
{
    if (datums != NULL)
    {
        release_state(&datums->s);
        free(datums);
    }
}
