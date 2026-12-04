#ifndef CF_EXAMPLES_GAME_HOST_H
#define CF_EXAMPLES_GAME_HOST_H

/*
 * The route for a program that already draws a frame of its own: a game, a video pipeline, an
 * editor with an immediate-mode viewport. It owns its loop, its render target and its clock, and it
 * wants the page over the top. That is the third adoption route, after the shell (cf_app_run) and
 * the host that fills a backend struct by hand (host_loop.h); what it reaches for is not a window
 * but bytes - the reference renderer, which turns the same stream into RGBA8 with no driver in the
 * way and no clock in it at all.
 *
 * Three things stay the host's and are never the framework's, and the whole of this header exists
 * to show that they can: the scene underneath, the interval between frames, and the texture that
 * was uploaded from host memory. The renderer hands back a layer that is transparent wherever the
 * page drew nothing, so the scene shows through; the damage the page reports is a rect, so the host
 * copies a region rather than a screen; and the upload leaves the renderer's held count when the
 * host says it is finished with it, which is the only way a long run stays the same size.
 *
 * Header-only for the reason host_loop.h is: game_host.c runs it as a program and the headless tier
 * (tests/unit/game_host.c) asserts over it. An adapter only the demo could reach would prove
 * nothing about the route a third-party renderer takes.
 */

#include <stdio.h>
#include <string.h>

#include "cf/backend.h"
#include "cf/build.h"
#include "cf/widget.h"

/* The output this host claims. Small on purpose: a whole frame is a few thousand pixels, so the
 * tier can read every one of them and say which bytes came from where. */
#define GAME_WIDTH 160u
#define GAME_HEIGHT 96u
#define GAME_PIXELS (GAME_WIDTH * GAME_HEIGHT)

/* The sprite the host uploads once and draws as an image box. Eight by eight, four bands of four
 * rows, so a sampled texel is always a whole number of rows from the top and a byte read back out
 * of the frame names the texel it came from. */
#define GAME_SPRITE 8u

/* What the button's handler writes and the next build reads. */
#define GAME_SAID_BYTES 32u

/* One face, answered by the host, exactly as host_loop.h answers it: measuring never rasterizes, so
 * three questions are all a host has to answer before it can lay a page out. */
#define GAME_ADVANCE 8.0f
#define GAME_LINE 16.0f
#define GAME_ROW_HEIGHT 24.0f
#define GAME_FRAME_BYTES (32u * 1024u)

static cf_text_metrics game_face_metrics(void *font) {
    (void)font;

    return (cf_text_metrics){.line_height = GAME_LINE};
}

static float game_face_advance(void *font, uint32_t codepoint, uint32_t previous) {
    (void)font, (void)codepoint, (void)previous;

    return GAME_ADVANCE;
}

static bool game_face_glyph(void *font, uint32_t codepoint) {
    (void)font;

    return codepoint != 0u;
}

static const cf_text_ops game_face_ops = {
    game_face_metrics,
    game_face_advance,
    game_face_glyph,
};

/* The sprite's own bytes, one band per row group: a color a test can name from a texel's row. */
static const uint8_t game_sprite_band[GAME_SPRITE][4u] = {
    {255u, 0u, 0u, 255u}, {255u, 128u, 0u, 255u}, {0u, 255u, 0u, 255u},     {0u, 255u, 255u, 255u},
    {0u, 0u, 255u, 255u}, {255u, 0u, 255u, 255u}, {255u, 255u, 255u, 255u}, {32u, 32u, 32u, 255u},
};

/*
 * What the host keeps between frames. The scene is its own render target and the layer is the
 * reference renderer's, and the two never change places: nothing the framework draws lands in
 * `scene` except through the composite below, and nothing the host draws lands in `layer`.
 */
typedef struct game_host {
    cf_ctx *ctx;
    /* The renderer's state and the backend struct that reads it. The host owns the struct, so it
     * opens it once and hands the same one to every frame. */
    cf_software layer;
    cf_backend ui;
    /* The struct the framework is handed: the host's own submit, which is where the two layers get
     * joined. Filled once, before the first frame. */
    cf_backend out;
    const cf_theme *theme;
    cf_font face;
    cf_text_stack fonts;
    cf_size surface;
    cf_size offered;

    uint8_t scene[GAME_PIXELS * 4u];
    uint8_t sprite[GAME_SPRITE * GAME_SPRITE * 4u];
    /* The upload's id and the content the image box borrows. Both outlive every frame the page
     * declares them in, which is the lifetime rule the widget states. */
    uint32_t sprite_id;
    cf_image_content art;

    char said[GAME_SAID_BYTES];
    uint32_t presses;

    uint32_t builds;
    uint32_t presents;
    uint32_t submits;
    uint32_t commands;
    uint32_t uploads;
    uint32_t releases;
    /* The host's own motion: one step per turn, and the scene's gradient reads it. The page resting
     * does not stop it, which is how a turn that cost no build can be told from one that did. */
    uint32_t tints;

    /* The box the last frame's commands covered, and how many of its pixels the page owned. Damage
     * and coverage are the two numbers an existing renderer needs and the framework cannot hand it
     * - the stream names rects, not pixels. */
    cf_rect damage;
    uint32_t inked;

    /* The loop's own state: whether the last turn drew, and whether anything arrived for it to
     * read. The idle test needs both, because the page's ask is only one of the three things that
     * defeat it and an event the host took off its queue moves no bit the framework can see. */
    bool painted;
    bool woke;
} game_host;

/*
 * One pixel of the host's gradient. Stated as a function rather than only written in the loop below
 * so a check of "this byte is the host's own" can name the value it expects instead of comparing a
 * picture with a memory of one.
 */
static inline void game_scene_pixel(uint32_t x, uint32_t y, uint32_t step, uint8_t out[4]) {
    out[0] = (uint8_t)(40u + (x + step) % 128u);
    out[1] = (uint8_t)(90u + (y * 2u) % 96u);
    out[2] = (uint8_t)(200u - (y * 2u) % 96u);
    out[3] = 255u;
}

/*
 * The host's pass, run once per turn whatever the page has to say. No framework function is in it,
 * so a byte that reads as this formula drew it is a byte the page never reached - which is the
 * claim the tier goes on about.
 */
static void game_scene(game_host *host) {
    host->tints++;

    for (uint32_t y = 0u; y < GAME_HEIGHT; ++y) {
        for (uint32_t x = 0u; x < GAME_WIDTH; ++x) {
            game_scene_pixel(x, y, host->tints, host->scene + ((size_t)y * GAME_WIDTH + x) * 4u);
        }
    }
}

/* One pixel of the host's layer over one of its scene, source-over, in the host's own arithmetic.
 * A page that fills its whole box costs the scene nothing; a translucent panel costs it a quarter
 * of itself, and a pixel the page left alone costs it nothing at all. */
static void game_over(uint8_t *dst, const uint8_t *src) {
    const uint32_t alpha = src[3];

    if (alpha == 0u) {
        return;
    }

    for (uint32_t channel = 0u; channel < 3u; ++channel) {
        dst[channel] = (uint8_t)(((uint32_t)src[channel] * alpha +
                                  (uint32_t)dst[channel] * (255u - alpha) + 127u) /
                                 255u);
    }

    dst[3] = (uint8_t)(alpha + (uint32_t)dst[3] * (255u - alpha) / 255u);
}

/* The rect a command covers, cut to the output. The renderer's own rule about which pixels a rect
 * reaches is not what the host needs here - it needs a box big enough to copy, and one number it
 * can fold every command into. */
static void game_union(cf_rect *damage, const cf_rect rect, cf_size surface) {
    float x0 = rect.x < 0.0f ? 0.0f : rect.x;
    float y0 = rect.y < 0.0f ? 0.0f : rect.y;
    float x1 = rect.x + rect.width > surface.width ? surface.width : rect.x + rect.width;
    float y1 = rect.y + rect.height > surface.height ? surface.height : rect.y + rect.height;

    if (x1 <= x0 || y1 <= y0) {
        return;
    }

    if (damage->width <= 0.0f || damage->height <= 0.0f) {
        *damage = (cf_rect){x0, y0, x1 - x0, y1 - y0};
        return;
    }

    const float right = damage->x + damage->width;
    const float bottom = damage->y + damage->height;

    x0 = x0 < damage->x ? x0 : damage->x;
    y0 = y0 < damage->y ? y0 : damage->y;
    x1 = x1 > right ? x1 : right;
    y1 = y1 > bottom ? y1 : bottom;
    *damage = (cf_rect){x0, y0, x1 - x0, y1 - y0};
}

/*
 * The page over the scene, inside the box the last stream of commands covered. The layer is
 * retained
 * - it holds the frame the last submit drew - so this runs on a turn that submitted and on one that
 * did not alike: a page with nothing to say stays on screen while the host's own scene moves under
 * it.
 */
static void game_composite(game_host *host) {
    const int32_t x0 = (int32_t)host->damage.x;
    const int32_t y0 = (int32_t)host->damage.y;
    const int32_t x1 = (int32_t)(host->damage.x + host->damage.width);
    const int32_t y1 = (int32_t)(host->damage.y + host->damage.height);

    host->inked = 0u;

    for (int32_t y = y0; y < y1 && y < (int32_t)GAME_HEIGHT; ++y) {
        for (int32_t x = x0; x < x1 && x < (int32_t)GAME_WIDTH; ++x) {
            const uint8_t *over = host->layer.pixels + ((size_t)y * GAME_WIDTH + (size_t)x) * 4u;

            if (over[3] == 0u) {
                continue;
            }

            host->inked++;
            game_over(host->scene + ((size_t)y * GAME_WIDTH + (size_t)x) * 4u, over);
        }
    }
}

/*
 * The page's commands arriving. All this does is turn them into a layer and record the box they
 * covered - the two numbers an existing renderer needs and the stream is the only place they exist.
 * The commands are read inside the call, which is what lets nothing about a frame be kept.
 */
static void game_submit(void *user_data, const cf_command *commands, uint32_t count) {
    game_host *const host = user_data;

    host->submits++;
    host->commands = count;
    host->damage = (cf_rect){0.0f, 0.0f, 0.0f, 0.0f};

    host->ui.submit(host->ui.user_data, commands, count);

    for (uint32_t at = 0u; at < count; ++at) {
        game_union(&host->damage, commands[at].rect, host->surface);
    }

    game_composite(host);
}

static void game_present(void *user_data) {
    ((game_host *)user_data)->presents++;
}

static cf_size game_surface(void *user_data) {
    return ((game_host *)user_data)->surface;
}

/* The host had a texture and now it does not. The id goes with it: a page that still names it in an
 * image command draws the scene under it, because the renderer knows the number is retired. */
static void game_destroy(void *user_data) {
    game_host *const host = user_data;

    host->ui.destroy(host->ui.user_data);
}

/* The ask a button fires. Given the host, as every handler on this route is: the page's state is
 * the run's, not the frame's. */
static inline void game_count(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)ctx, (void)node;

    game_host *const host = user_data;

    if (host == NULL) {
        return;
    }

    host->presses++;
    snprintf(host->said, sizeof host->said, "frames %u", (unsigned)host->submits);
}

/*
 * The page: a heading, the button, the sprite the host uploaded and a line that says what the
 * button did. The image box borrows the content the host filled at upload, which is the one widget
 * here whose bytes live outside the frame - and the reason its texture has to be a number the
 * renderer still answers to.
 */
static inline cf_node game_build(cf_ctx *ctx, void *user_data) {
    game_host *const host = user_data;

    if (host == NULL) {
        return (cf_node){0};
    }

    const cf_node inside =
        cf_label(ctx, cf_string_of("once more"), &host->fonts, host->theme->on_ink);
    const cf_node heading =
        cf_label(ctx, cf_string_of("the page over the scene"), &host->fonts, host->theme->ink);
    const cf_node said = cf_label(ctx, cf_string_of(host->said), &host->fonts, host->theme->muted);
    const cf_node button = cf_button(ctx, "count", game_count, host, &inside, 1u);
    const cf_node art = cf_image(ctx, "sprite", &host->art);

    cf_style page = host->theme->page;
    /* A panel, not a screen. The page covers three fifths of the output and the host's own scene is
     * what the other two fifths read back as - which is the difference between an overlay and a
     * replacement, and the number a test can check without knowing what either color means. */
    page.width = CF_PERCENT(60.0f);
    page.height = CF_PERCENT(60.0f);
    page.direction = CF_DIRECTION_COLUMN;
    page.row_gap = CF_PT(8.0f);

    const cf_node rows[] = {heading, button, art, said};

    return cf_col(ctx, page, rows, (uint32_t)(sizeof rows / sizeof rows[0]));
}

/*
 * The upload, and the box that will draw it. Bytes the host owns, an id the renderer hands back,
 * and a content the build points at for as long as the page declares the box - which is the whole
 * lifetime agreement in one call and one release.
 */
static inline uint32_t game_host_upload(game_host *host, float width, float height) {
    if (host == NULL || host->layer.pixels == NULL) {
        return 0u;
    }

    for (uint32_t row = 0u; row < GAME_SPRITE; ++row) {
        for (uint32_t column = 0u; column < GAME_SPRITE; ++column) {
            memcpy(host->sprite + ((size_t)row * GAME_SPRITE + column) * 4u, game_sprite_band[row],
                   4u);
        }
    }

    host->sprite_id =
        host->ui.create_texture(host->ui.user_data, GAME_SPRITE, GAME_SPRITE, host->sprite);
    host->art = (cf_image_content){host->sprite_id, width, height};
    host->uploads++;
    /* The build reads `art`, so the frame after an upload has to be a real one. A host that changed
     * something its own declaration reads has no door but this: no event arrives, the output did
     * not move, and the framework cannot see past the frame it was handed. */
    host->woke = true;

    return host->sprite_id;
}

/* The way back: the host says it is done with the texture, and the id stops meaning anything to the
 * renderer from that call onwards - the host also stops naming it, so both halves of that promise
 * are exercised in tests/unit/game_host.c, one by the page and one by a stream that does not know.
 * The box stays where it is - the layout never knew the number - and the frame after draws the
 * scene under it. */
static inline void game_host_release(game_host *host) {
    if (host == NULL || host->sprite_id == 0u) {
        return;
    }

    host->ui.release_texture(host->ui.user_data, host->sprite_id);
    host->sprite_id = 0u;
    host->art = (cf_image_content){0u, host->art.width, host->art.height};
    host->releases++;
    host->woke = true;
}

static inline bool game_host_open(game_host *host, cf_size surface) {
    if (host == NULL) {
        return false;
    }

    memset(host, 0, sizeof *host);
    host->surface = surface;
    snprintf(host->said, sizeof host->said, "nothing asked yet");

    host->theme = cf_theme_default();
    host->ctx = cf_ctx_new((cf_ctx_config){.frame_bytes = GAME_FRAME_BYTES, .theme = host->theme});

    if (host->ctx == NULL) {
        return false;
    }

    host->face = (cf_font){.handle = host, .ops = &game_face_ops};
    host->fonts = (cf_text_stack){.fonts = &host->face, .count = 1u};

    /* The renderer, opened to the host's own output. Its backend struct is what the host draws
     * through; the one the framework is handed is the host's, which forwards here. */
    host->ui = cf_backend_software(
        &host->layer, &(cf_software_config){(uint32_t)surface.width, (uint32_t)surface.height});
    host->out = (cf_backend){
        .abi_version = CF_BACKEND_ABI_VERSION,
        .size = (uint32_t)sizeof(cf_backend),
        .user_data = host,
        .submit = game_submit,
        .present = game_present,
        .surface = game_surface,
        .destroy = game_destroy,
    };

    return true;
}

static inline void game_host_send(game_host *host, cf_event event) {
    if (host == NULL) {
        return;
    }

    host->woke = true;
    cf_input(host->ctx, event);
}

/* Where the last layout put the box a key names, so a script can aim a click it has no pointer for.
 */
static inline const cf_rect *game_host_rect_of(game_host *host, const char *key) {
    if (host == NULL || host->ctx == NULL) {
        return NULL;
    }

    return cf_frame_rect(host->ctx, cf_slot_named(host->ctx, cf_ctx_key(host->ctx, key)));
}

static inline void game_host_click(game_host *host, const char *key) {
    if (host == NULL) {
        return;
    }

    const cf_rect *rect = game_host_rect_of(host, key);

    if (rect == NULL) {
        return;
    }

    const cf_point at = {rect->x + rect->width / 2.0f, rect->y + rect->height / 2.0f};

    game_host_send(host, (cf_event){.type = CF_EVENT_POINTER_MOVE, .position = at});
    game_host_send(host, (cf_event){.type = CF_EVENT_POINTER_DOWN, .position = at});
    game_host_send(host, (cf_event){.type = CF_EVENT_POINTER_UP, .position = at});
}

/*
 * One turn of the join, in the order an existing renderer has to keep it: the host's own pass, then
 * the page over it, then the frame handed to whoever shows the target. And the same idle rule every
 * route owes its clock: a page at rest - nothing arrived, the output did not move, the last frame
 * asked for no more - costs a present and no build. A host with a renderer of its own has to run
 * that test itself, because nobody else knows whether its events moved the tree.
 */
static inline bool game_host_frame(game_host *host, float seconds) {
    if (host == NULL || host->layer.pixels == NULL) {
        return false;
    }

    const cf_size now = host->surface;

    game_scene(host);

    if (host->painted && !host->woke && !cf_frame_requested(host->ctx) &&
        now.width == host->offered.width && now.height == host->offered.height) {
        /* No new stream, so the last one is what stands: the damage it reported is still the region
         * the page owns, and the scene under it has just been painted afresh. */
        game_composite(host);
        host->out.present(host->out.user_data);

        return false;
    }

    host->woke = false;
    host->offered = now;
    host->builds++;

    cf_command_list list = {0};
    cf_frame_run(host->ctx, game_build, host, now, seconds, &list);
    host->painted = true;

    host->out.submit(host->out.user_data, list.commands, list.count);
    host->out.present(host->out.user_data);

    return true;
}

/* A color the host can read back out of its own target: the pixel at a point, as four bytes. */
static inline const uint8_t *game_host_pixel(const game_host *host, uint32_t x, uint32_t y) {
    return host->scene + ((size_t)y * GAME_WIDTH + x) * 4u;
}

static inline void game_host_close(game_host *host) {
    if (host == NULL) {
        return;
    }

    cf_ctx_free(host->ctx);
    host->out.destroy(host->out.user_data);
}

#endif
