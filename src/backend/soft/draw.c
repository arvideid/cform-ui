/*
 * The reference renderer's draw path: the four commands the stream carries, the uploads that
 * image commands name, and the backend struct that hands both to a host. Nothing here asks a
 * platform for anything. The bytes land in a buffer the renderer owns and the caller reads, so a
 * test can compare what a frame drew as data, and a host with a renderer of its own can copy the
 * same bytes into whatever it presents with.
 *
 * The order the stream is walked in is the order the commands arrive in, because paint.h puts a
 * parent before its children and a border after its own fill: a later command composites over an
 * earlier one, and that is the whole of the layering a page gets.
 */
#include <string.h>

#include "cf/backend.h"
#include "cf/base.h"

#include "internal.h"

/*
 * A frame and an upload both have to fit a buffer somebody can hold. The same bound the SDL
 * backend gives its textures, so a stream that draws one place draws the other; past it the
 * answer is a refusal the caller can see, not a half-uploaded texture.
 */
#define SOFT_MAX_SIDE 16384u
/* Slots the table starts with, and doubles from. One upload costs no table at all. */
#define SOFT_FIRST_SLOTS 8u

static soft_texture *soft_lookup(const cf_software *frame, uint32_t id) {
    if (frame->textures == NULL || id == 0u || id > frame->texture_slots) {
        return NULL;
    }

    return (soft_texture *)frame->textures[id - 1u];
}

static void draw_fill(cf_software *frame, const cf_command *command) {
    const soft_box box = soft_box_of(frame, command->rect, command->clip);

    if (soft_box_empty(box)) {
        frame->skipped++;
        return;
    }

    soft_fill(frame, box, soft_radius(box, command->radius), command->color);
    frame->drawn++;
}

/*
 * The stroke between the box and the box inset by its widths, which is what paint.h means by
 * "painted inside rect in cf_edges order": a side with no width leaves the inset touching it, so
 * that side's band is empty on its own and needs no special case. Both boxes round by the same
 * stated radius, each bounded to its own extent, so the band stays inside the outer arc.
 */
static void draw_border(cf_software *frame, const cf_command *command) {
    const cf_edges widths = command->widths;

    if (!(widths.left > 0.0f) && !(widths.top > 0.0f) && !(widths.right > 0.0f) &&
        !(widths.bottom > 0.0f)) {
        frame->skipped++;
        return;
    }

    const soft_box outer = soft_box_of(frame, command->rect, command->clip);
    const cf_rect hole = {command->rect.x + widths.left, command->rect.y + widths.top,
                          command->rect.width - widths.left - widths.right,
                          command->rect.height - widths.top - widths.bottom};
    const soft_box inner = soft_box_of(frame, hole, command->clip);

    if (soft_box_empty(outer)) {
        frame->skipped++;
        return;
    }

    const uint32_t r_out = soft_radius(outer, command->radius);
    const uint32_t r_in = soft_radius(inner, command->radius);

    for (int32_t y = outer.y0; y < outer.y1; ++y) {
        for (int32_t x = outer.x0; x < outer.x1; ++x) {
            if (soft_covers(outer, r_out, x, y) && !soft_covers(inner, r_in, x, y)) {
                soft_blend(frame, x, y, command->color);
            }
        }
    }

    frame->drawn++;
}

/*
 * How many clusters a run carries, counted the way an editor steps through it. A run the bytes
 * are not there for is a run with nothing to place, which the caller counts as skipped rather
 * than drawing a band nobody typed.
 */
static uint32_t soft_clusters(cf_string text) {
    if (text.chars == NULL || text.length == 0u) {
        return 0u;
    }

    uint32_t count = 0u;
    uint32_t at = 0u;

    while (at < text.length) {
        const uint32_t next = cf_text_next_cluster(text, at);

        /* A door that cannot step forward is a door this renderer must not follow: one byte is
         * the smallest answer it will accept, so the walk ends rather than spinning. */
        if (next <= at) {
            break;
        }

        at = next;
        count++;
    }

    return count;
}

/*
 * The column a cell stands in: the cell's own share of the rect's width, and the pixel whose
 * centre falls inside that share. Where a run has more clusters than the rect has columns two
 * signs land in one column, the one the run reaches later on top - which is what a field clipped
 * to three pixels of a long value looks like.
 */
static int32_t soft_column(soft_box box, uint32_t columns, uint32_t cell, uint32_t cells) {
    const uint64_t centre = (uint64_t)(2u * cell + 1u) * (uint64_t)columns;

    return box.x0 + (int32_t)(centre / (2u * (uint64_t)cells));
}

/*
 * A whole number read out of one cluster's own bytes, and the sign it becomes: a bar of that many
 * rows, standing on the band's bottom edge. Nothing here is a glyph - the renderer draws no font -
 * but two different characters leave marks of different heights, one character left twice costs
 * the same pixels, and a byte comparison of a frame can therefore tell one run from another of the
 * same width.
 */
static uint32_t soft_sign(cf_string text, uint32_t from, uint32_t to, uint32_t rows) {
    uint32_t hash = 2166136261u;

    for (uint32_t at = from; at < to; ++at) {
        hash = (hash ^ (uint32_t)(uint8_t)text.chars[at]) * 16777619u;
    }

    return 1u + hash % rows;
}

static void draw_sign(cf_software *frame, soft_box box, uint32_t columns, uint32_t cells,
                      uint32_t travel, bool rtl, uint32_t height, cf_color color) {
    const uint32_t cell = rtl ? cells - 1u - travel : travel;
    const int32_t column = soft_column(box, columns, cell, cells);

    for (uint32_t step = 0u; step < height; ++step) {
        soft_blend(frame, column, box.y1 - 1 - (int32_t)step, color);
    }
}

/*
 * One run, one row of signs across the rect the measure charged for it. A run travelling to the
 * left starts its first byte at the rect's right edge, so its cell numbers run the other way and
 * the ellipsis - which follows the bytes in the order the run travels - ends up on the left.
 */
static void draw_text(cf_software *frame, const cf_command *command) {
    const soft_box box = soft_box_of(frame, command->rect, command->clip);

    if (soft_box_empty(box)) {
        frame->skipped++;
        return;
    }

    const uint32_t columns = (uint32_t)(box.x1 - box.x0);
    const uint32_t rows = (uint32_t)(box.y1 - box.y0);
    const uint32_t clusters = soft_clusters(command->text);
    const uint32_t cells = clusters + (command->ellipsis ? 1u : 0u);

    if (cells == 0u) {
        frame->skipped++;
        return;
    }

    uint32_t at = 0u;

    for (uint32_t index = 0u; index < clusters; ++index) {
        const uint32_t next = cf_text_next_cluster(command->text, at);

        draw_sign(frame, box, columns, cells, index, command->rtl,
                  soft_sign(command->text, at, next, rows), command->color);
        at = next;
    }

    if (command->ellipsis) {
        draw_sign(frame, box, columns, cells, clusters, command->rtl, 1u + CF_ELLIPSIS % rows,
                  command->color);
    }

    frame->drawn++;
}

/*
 * The upload stretched over the rect, nearest-texel: a pixel takes the texel whose span its own
 * centre falls in, so a texture drawn at its own size copies one for one and one drawn at a third
 * of it shows every third texel rather than a blur nobody can reproduce.
 */
static void draw_image(cf_software *frame, const cf_command *command) {
    const soft_texture *texture = soft_lookup(frame, command->texture);
    const soft_box box = soft_box_of(frame, command->rect, command->clip);

    if (texture == NULL || soft_box_empty(box)) {
        frame->skipped++;
        return;
    }

    const uint32_t columns = (uint32_t)(box.x1 - box.x0);
    const uint32_t rows = (uint32_t)(box.y1 - box.y0);

    for (int32_t y = box.y0; y < box.y1; ++y) {
        const uint32_t ty =
            (uint32_t)(((uint64_t)(2u * (uint32_t)(y - box.y0) + 1u) * (uint64_t)texture->height) /
                       (2u * (uint64_t)rows));

        for (int32_t x = box.x0; x < box.x1; ++x) {
            const uint32_t tx = (uint32_t)(((uint64_t)(2u * (uint32_t)(x - box.x0) + 1u) *
                                            (uint64_t)texture->width) /
                                           (2u * (uint64_t)columns));
            const uint8_t *texel = texture->pixels + ((size_t)ty * texture->width + tx) * 4u;
            soft_blend(frame, x, y, (cf_color){texel[0], texel[1], texel[2], texel[3]});
        }
    }

    frame->drawn++;
}

/*
 * A fresh layer, then the stream in order. The bytes the submit handed over are borrowed for the
 * call alone, and this draws inside the call, so nothing is kept and nothing can outlive it - which
 * is also why a text run's bytes are read here and nowhere else. Transparent where the page drew
 * nothing: the frame is a layer, and a host that composites it over a scene of its own has to be
 * able to tell the pixels the page owns from the ones it left alone.
 */
static void soft_submit(void *user_data, const cf_command *commands, uint32_t count) {
    cf_software *frame = user_data;

    if (frame == NULL || frame->pixels == NULL) {
        return;
    }

    memset(frame->pixels, 0, (size_t)frame->width * (size_t)frame->height * 4u);

    frame->drawn = 0u;
    frame->skipped = 0u;

    if (commands == NULL) {
        return;
    }

    for (uint32_t at = 0u; at < count; ++at) {
        const cf_command *command = &commands[at];

        switch (command->kind) {
        case CF_COMMAND_FILL:
            draw_fill(frame, command);
            break;
        case CF_COMMAND_BORDER:
            draw_border(frame, command);
            break;
        case CF_COMMAND_TEXT:
            draw_text(frame, command);
            break;
        case CF_COMMAND_IMAGE:
            draw_image(frame, command);
            break;
        }
    }
}

/*
 * The bytes are the host's already: a present says the frame is finished. A shell presents every
 * turn of its loop, so this has to be safe to call with nothing submitted since the last time, and
 * the count is what lets a test see the turns the host took.
 */
static void soft_present(void *user_data) {
    cf_software *frame = user_data;

    if (frame != NULL) {
        frame->presents++;
    }
}

/* Room for one more id, doubling from nothing. The base allocator zeroes what a growth adds,
 * which is what makes an untouched slot read as free. */
static bool soft_grow(cf_software *frame) {
    const uint32_t capacity =
        frame->texture_slots == 0u ? SOFT_FIRST_SLOTS : frame->texture_slots * 2u;
    void **grown = cf_resize_block(frame->textures, (size_t)frame->texture_slots * sizeof *grown,
                                   (size_t)capacity * sizeof *grown);

    if (grown == NULL) {
        return false;
    }

    frame->textures = grown;

    return true;
}

static uint32_t soft_create_texture(void *user_data, uint32_t width, uint32_t height,
                                    const void *pixels) {
    cf_software *frame = user_data;

    if (frame == NULL || frame->pixels == NULL || width == 0u || height == 0u || pixels == NULL) {
        return 0u;
    }

    if (width > SOFT_MAX_SIDE || height > SOFT_MAX_SIDE) {
        cf_logf(CF_LOG_BACKEND, "backend: a %ux%u upload is past the %u side this renderer holds",
                width, height, SOFT_MAX_SIDE);
        return 0u;
    }

    /* The lowest retired slot is the next id handed out, so a host that loads and drops an image a
     * thousand times holds one texture rather than a thousand, and no id outlives the bytes behind
     * it. */
    uint32_t at = 0u;

    while (at < frame->texture_slots && frame->textures[at] != NULL) {
        ++at;
    }

    if (at == frame->texture_slots && !soft_grow(frame)) {
        return 0u;
    }

    soft_texture *texture = cf_alloc_block(sizeof *texture);

    if (texture == NULL) {
        return 0u;
    }

    const size_t bytes = (size_t)width * (size_t)height * 4u;

    texture->pixels = cf_alloc_block(bytes);

    if (texture->pixels == NULL) {
        cf_free_block(texture);
        return 0u;
    }

    memcpy(texture->pixels, pixels, bytes);
    texture->width = width;
    texture->height = height;
    frame->textures[at] = texture;

    if (at == frame->texture_slots) {
        frame->texture_slots = at + 1u;
    }

    frame->held++;

    return at + 1u;
}

static void soft_release_texture(void *user_data, uint32_t texture) {
    cf_software *frame = user_data;

    if (frame == NULL || texture == 0u || texture > frame->texture_slots) {
        return;
    }

    soft_texture *held = soft_lookup(frame, texture);

    if (held == NULL) {
        return;
    }

    cf_free_block(held->pixels);
    cf_free_block(held);
    frame->textures[texture - 1u] = NULL;
    frame->held--;
}

/*
 * Everything the renderer took for itself, and nothing it did not. The counters stay: they are the
 * session's history, and the host reads them after the teardown for the same reason it reads a
 * recorder's. The pixel array going NULL is what makes a submit through a destroyed backend cost
 * nothing rather than write where the frame used to be.
 */
static void soft_destroy(void *user_data) {
    cf_software *frame = user_data;

    if (frame == NULL) {
        return;
    }

    if (frame->textures != NULL) {
        for (uint32_t at = 0u; at < frame->texture_slots; ++at) {
            soft_texture *held = soft_lookup(frame, at + 1u);

            if (held != NULL) {
                cf_free_block(held->pixels);
                cf_free_block(held);
            }
        }

        cf_free_block(frame->textures);
        frame->textures = NULL;
    }

    cf_free_block(frame->pixels);
    frame->pixels = NULL;
    frame->width = 0u;
    frame->height = 0u;
    frame->texture_slots = 0u;
    frame->held = 0u;
}

static cf_size soft_surface(void *user_data) {
    const cf_software *frame = user_data;

    if (frame == NULL || frame->pixels == NULL) {
        return (cf_size){0.0f, 0.0f};
    }

    return (cf_size){(float)frame->width, (float)frame->height};
}

/*
 * The slots this renderer answers, and the ones it leaves for somebody else: no event queue (the
 * host feeds the frames it has), no image decoder (an upload is the door for that), no cursor,
 * keyboard or candidate box to show, and no way to sleep - an output with no device behind it
 * wakes on nothing, so its caller keeps the turn it already runs.
 */
static cf_backend soft_bind(cf_software *frame) {
    return (cf_backend){.abi_version = CF_BACKEND_ABI_VERSION,
                        .size = sizeof(cf_backend),
                        .user_data = frame,
                        .submit = soft_submit,
                        .present = soft_present,
                        .create_texture = soft_create_texture,
                        .release_texture = soft_release_texture,
                        .destroy = soft_destroy,
                        .surface = soft_surface};
}

cf_backend cf_backend_software(cf_software *out, const cf_software_config *config) {
    /* Bound to nothing: every slot answers and writes no byte, which is how a host keeps running a
     * frame loop before it has picked an output. */
    if (out == NULL) {
        return soft_bind(NULL);
    }

    /*
     * A renderer that already holds a frame keeps it, and one asked for nothing keeps what it has
     * rather than freeing a buffer somebody may still be reading: refusing an extent is not the
     * same as taking one away. The bytes are the size asked for or the refusal, never in between.
     */
    if (config == NULL || (out->width == config->width && out->height == config->height)) {
        return soft_bind(out);
    }

    const uint32_t width = config->width;
    const uint32_t height = config->height;
    uint8_t *pixels = out->pixels;

    if (width > 0u && height > 0u && width <= SOFT_MAX_SIDE && height <= SOFT_MAX_SIDE) {
        const size_t held =
            out->pixels == NULL ? 0u : (size_t)out->width * (size_t)out->height * 4u;
        uint8_t *grown = cf_resize_block(pixels, held, (size_t)width * (size_t)height * 4u);

        if (grown == NULL) {
            cf_logf(CF_LOG_BACKEND, "backend: no frame: %ux%u", width, height);
            return soft_bind(out);
        }

        pixels = grown;
        out->width = width;
        out->height = height;
    } else {
        cf_logf(CF_LOG_BACKEND, "backend: no frame: %ux%u is not an output", width, height);
        return soft_bind(out);
    }

    out->pixels = pixels;

    return soft_bind(out);
}
