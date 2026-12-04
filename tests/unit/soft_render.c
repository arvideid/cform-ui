/*
 * The reference renderer, compared as bytes. Every assertion here follows a rule stated in
 * include/cf/backend.h before this file was ever run: which pixels a rect reaches, what a clip
 * keeps, how a corner is cut, which texel a pixel takes, how many signs a run leaves. That order is
 * the point - a byte comparison that only records whatever the code happened to do proves nothing
 * about the machine that runs it next year.
 */
#include <stdio.h>
#include <string.h>

#include "cf/backend.h"
#include "cform_test.h"

#define W 16u
#define H 16u

/*
 * The red every text case inks its run with, and what a sign is recognized by afterwards. Alpha is
 * the wrong thing to measure: each case lays its run on an opaque paper, so a helper that asked how
 * opaque a pixel was would report the background as ink and pass whatever the renderer did.
 */
#define INK_BYTE 250u

static const uint8_t *pixel_of(const cf_software *frame, uint32_t x, uint32_t y) {
    return frame->pixels + ((size_t)y * frame->width + x) * 4u;
}

/* Every byte of the frame, folded to one number. Two frames that agree here agree everywhere; the
 * cases that care about one pixel read that pixel rather than trusting this. */
static uint32_t digest_of(const cf_software *frame) {
    uint32_t hash = 2166136261u;
    const size_t bytes = (size_t)frame->width * (size_t)frame->height * 4u;

    for (size_t at = 0u; at < bytes; ++at) {
        hash = (hash ^ frame->pixels[at]) * 16777619u;
    }

    return hash;
}

static bool transparent_row(const cf_software *frame, uint32_t row) {
    for (uint32_t x = 0u; x < frame->width; ++x) {
        if (pixel_of(frame, x, row)[3] != 0u) {
            return false;
        }
    }

    return true;
}

static bool frame_is_clear(const cf_software *frame) {
    for (uint32_t y = 0u; y < frame->height; ++y) {
        if (!transparent_row(frame, y)) {
            return false;
        }
    }

    return true;
}

static cf_command fill_at(cf_rect rect, cf_color color, float radius) {
    return (cf_command){.kind = CF_COMMAND_FILL, .rect = rect, .color = color, .radius = radius};
}

static cf_command bordered(cf_rect rect, cf_edges widths, cf_color color) {
    return (cf_command){.kind = CF_COMMAND_BORDER, .rect = rect, .widths = widths, .color = color};
}

static cf_command lined(cf_rect rect, cf_string text, bool ellipsis, bool rtl, cf_color color) {
    return (cf_command){.kind = CF_COMMAND_TEXT,
                        .rect = rect,
                        .color = color,
                        .text = text,
                        .ellipsis = ellipsis,
                        .rtl = rtl};
}

static cf_backend open_canvas(cf_software *frame, uint32_t width, uint32_t height) {
    *frame = (cf_software){0};

    return cf_backend_software(frame, &(cf_software_config){width, height});
}

/* The rect's span, then its clip, then the output's. An empty answer is what a rect that reaches no
 * pixel of this frame has to come to, and the renderer counts the command as skipped for it. */
static void a_rect_covers_the_pixels_its_own_span_reaches(void) {
    cf_software frame;
    const cf_backend backend = open_canvas(&frame, W, H);

    CF_CHECK(frame.pixels != NULL, "the renderer took the frame it was asked for");
    CF_CHECK(backend.surface != NULL && backend.surface(backend.user_data).width == (float)W,
             "and reports the output it holds");

    const cf_command stream[] = {
        fill_at((cf_rect){2.0f, 3.0f, 4.0f, 5.0f}, (cf_color){200u, 0u, 0u, 255u}, 0.0f)};

    backend.submit(backend.user_data, stream, 1u);

    CF_CHECK(pixel_of(&frame, 2u, 3u)[0] == 200u, "the column and row the rect opens on are inked");
    CF_CHECK(pixel_of(&frame, 5u, 7u)[0] == 200u, "and the last pixel its span reaches");
    CF_CHECK(pixel_of(&frame, 6u, 3u)[3] == 0u, "one column past the width is not");
    CF_CHECK(pixel_of(&frame, 2u, 8u)[3] == 0u, "nor is one row past the height");
    CF_CHECK(frame.drawn == 1u && frame.skipped == 0u, "the command is counted as drawn");

    backend.destroy(backend.user_data);
}

static void a_frame_with_nothing_submitted_is_a_layer(void) {
    cf_software frame;
    const cf_backend backend = open_canvas(&frame, W, H);
    const cf_command stream[] = {
        fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, (cf_color){1u, 2u, 3u, 255u}, 0.0f)};

    backend.submit(backend.user_data, stream, 1u);

    CF_CHECK(!frame_is_clear(&frame), "a submitted frame has pixels of its own");

    backend.submit(backend.user_data, NULL, 0u);

    CF_CHECK(frame_is_clear(&frame), "the next submit wipes it rather than adding to it");
    CF_CHECK(frame.drawn == 0u && frame.skipped == 0u, "and it drew no command");

    /* Off the output entirely: nothing to show, and nothing written outside the buffer. */
    const cf_command elsewhere[] = {
        fill_at((cf_rect){40.0f, 40.0f, 8.0f, 8.0f}, (cf_color){9u, 9u, 9u, 255u}, 0.0f)};

    backend.submit(backend.user_data, elsewhere, 1u);

    CF_CHECK(frame.drawn == 0u && frame.skipped == 1u, "a rect outside the output is skipped");
    CF_CHECK(frame_is_clear(&frame), "which is another way of saying it wrote nothing");

    backend.destroy(backend.user_data);
}

static void a_clip_keeps_the_pixels_its_own_span_covers(void) {
    cf_software frame;
    const cf_backend backend = open_canvas(&frame, W, H);
    const cf_color blue = {0u, 0u, 255u, 255u};
    const cf_color red = {255u, 0u, 0u, 255u};

    /* paint.h keeps a command's true rect and names the clip it must not cross, because cutting a
     * fill by rewriting its own rect is only possible for a sharp one. */
    const cf_command straddling[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, blue, 0.0f),
                                     (cf_command){.kind = CF_COMMAND_FILL,
                                                  .rect = (cf_rect){0.0f, 0.0f, (float)W, (float)H},
                                                  .clip = (cf_rect){8.0f, 0.0f, 8.0f, (float)H},
                                                  .color = red}};

    backend.submit(backend.user_data, straddling, 2u);

    CF_CHECK(pixel_of(&frame, 4u, 4u)[2] == 255u, "left of the clip the first fill stays");
    CF_CHECK(pixel_of(&frame, 12u, 4u)[0] == 255u, "inside it the second one lands");
    CF_CHECK(pixel_of(&frame, 8u, 4u)[0] == 255u, "the clip's own first column is inside");
    CF_CHECK(frame.drawn == 2u && frame.skipped == 0u, "both had something to show");

    /* A rounded fill cannot be cut by rewriting its rect - the arcs would move - so the clip has to
     * reach the corner test itself. */
    const cf_command rounded[] = {(cf_command){.kind = CF_COMMAND_FILL,
                                               .rect = (cf_rect){0.0f, 0.0f, (float)W, (float)H},
                                               .clip = (cf_rect){0.0f, 0.0f, 8.0f, (float)H},
                                               .color = red,
                                               .radius = 8.0f}};

    backend.submit(backend.user_data, rounded, 1u);

    CF_CHECK(pixel_of(&frame, 15u, 8u)[3] == 0u, "a pixel past the clip is left alone");
    CF_CHECK(pixel_of(&frame, 8u, 8u)[3] == 0u, "even one on the far side of the middle");
    CF_CHECK(pixel_of(&frame, 4u, 8u)[0] == 255u, "and the half inside the clip is drawn");

    /* A clip the rect never enters is a command with nothing to show, counted as skipped. */
    const cf_command cut_out[] = {(cf_command){.kind = CF_COMMAND_FILL,
                                               .rect = (cf_rect){0.0f, 0.0f, 4.0f, 4.0f},
                                               .clip = (cf_rect){8.0f, 8.0f, 4.0f, 4.0f},
                                               .color = red}};

    backend.submit(backend.user_data, cut_out, 1u);

    CF_CHECK(frame.skipped == 1u && frame.drawn == 0u, "a rect the clip erases draws nothing");
    CF_CHECK(frame_is_clear(&frame), "and no pixel of the frame was written for it");

    backend.destroy(backend.user_data);
}

static void a_rounded_corner_is_cut_by_the_distance_to_a_pixel_centre(void) {
    cf_software frame;
    const cf_backend backend = open_canvas(&frame, W, H);
    const cf_color ink = {10u, 20u, 30u, 255u};
    const cf_command disc[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, ink, 8.0f)};

    backend.submit(backend.user_data, disc, 1u);

    const uint32_t rounded = digest_of(&frame);

    CF_CHECK(pixel_of(&frame, 8u, 8u)[3] == 255u, "the middle of the box is inked");
    CF_CHECK(pixel_of(&frame, 0u, 0u)[3] == 0u, "a corner the arc cannot reach is not");
    CF_CHECK(pixel_of(&frame, 1u, 1u)[3] == 0u, "nor is the pixel just inside it");
    CF_CHECK(pixel_of(&frame, 8u, 0u)[3] == 255u, "an edge's own middle is, at half the box");

    /* A radius past half the shorter side is bounded to it, the way the SDL perimeter bounds it:
     * past there two corners on one side curl past each other. */
    const cf_command past[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, ink, 100.0f)};

    backend.submit(backend.user_data, past, 1u);

    CF_CHECK(digest_of(&frame) == rounded, "a radius past half the box draws the same frame");

    const cf_command sharp[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, ink, 0.0f)};

    backend.submit(backend.user_data, sharp, 1u);

    CF_CHECK(digest_of(&frame) != rounded, "and a square corner is another frame altogether");
    CF_CHECK(pixel_of(&frame, 0u, 0u)[3] == 255u, "which reaches the corner the arc cut off");

    backend.destroy(backend.user_data);
}

static void a_border_paints_the_band_between_the_box_and_its_inset(void) {
    cf_software frame;
    const cf_backend backend = open_canvas(&frame, W, H);
    const cf_color paper = {240u, 240u, 240u, 255u};
    const cf_color ink = {1u, 2u, 3u, 255u};

    const cf_command stream[] = {
        fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
        bordered((cf_rect){2.0f, 2.0f, 12.0f, 12.0f}, (cf_edges){1.0f, 2.0f, 3.0f, 4.0f}, ink)};

    backend.submit(backend.user_data, stream, 2u);

    CF_CHECK(pixel_of(&frame, 2u, 2u)[0] == 1u, "the outer corner is stroked");
    CF_CHECK(pixel_of(&frame, 3u, 3u)[0] == 1u, "the top band is two rows, so is the row under it");
    CF_CHECK(pixel_of(&frame, 3u, 4u)[0] == 240u, "and the paper shows from the third row");
    CF_CHECK(pixel_of(&frame, 2u, 8u)[0] == 1u, "the left band is one column");
    CF_CHECK(pixel_of(&frame, 3u, 8u)[0] == 240u, "so the hole opens at once");
    CF_CHECK(pixel_of(&frame, 13u, 8u)[0] == 1u, "the right band is three");
    CF_CHECK(pixel_of(&frame, 10u, 8u)[0] == 240u, "and the hole ends where the widths say");
    CF_CHECK(pixel_of(&frame, 8u, 10u)[0] == 1u, "the bottom band is four rows");
    CF_CHECK(pixel_of(&frame, 8u, 9u)[0] == 240u, "and the last paper row is the tenth");
    CF_CHECK(frame.drawn == 2u && frame.skipped == 0u, "both commands had something to show");

    /* Uneven widths on a rounded box: the band stays inside the outer arc, so a corner where the
     * two sides differ keeps the pixels between the two arcs and no more. */
    const cf_command round[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
                                (cf_command){.kind = CF_COMMAND_BORDER,
                                             .rect = (cf_rect){2.0f, 2.0f, 12.0f, 12.0f},
                                             .widths = (cf_edges){2.0f, 2.0f, 2.0f, 2.0f},
                                             .color = ink,
                                             .radius = 6.0f}};

    backend.submit(backend.user_data, round, 2u);

    CF_CHECK(pixel_of(&frame, 2u, 2u)[0] == 240u, "a corner the arc cuts is not stroked");
    CF_CHECK(pixel_of(&frame, 8u, 2u)[0] == 1u, "the edge's middle is");

    /* A stroke with nothing to stroke is not a thin one: it draws nothing and says so. */
    const cf_command nothing[] = {
        bordered((cf_rect){2.0f, 2.0f, 12.0f, 12.0f}, (cf_edges){0.0f, 0.0f, 0.0f, 0.0f}, ink)};

    backend.submit(backend.user_data, nothing, 1u);

    CF_CHECK(frame.skipped == 1u && frame.drawn == 0u, "a border of no widths is skipped");

    backend.destroy(backend.user_data);
}

/*
 * The sprite the image cases upload: every texel its own pair of numbers, the row in the red
 * channel and the column in the green one, so a byte read back out of a frame names the texel it
 * came from in both directions. Stripes of one color per row cannot do that - a row's whole width
 * is the same bytes, so a sample that ignored the column entirely would still pass.
 */
static uint32_t upload_sprite(cf_backend backend, uint8_t *buffer) {
    for (uint32_t row = 0u; row < 8u; ++row) {
        for (uint32_t column = 0u; column < 8u; ++column) {
            uint8_t *texel = buffer + ((size_t)row * 8u + column) * 4u;

            texel[0] = (uint8_t)(row * 32u);
            texel[1] = (uint8_t)(column * 32u);
            texel[2] = 255u;
            texel[3] = 255u;
        }
    }

    return backend.create_texture(backend.user_data, 8u, 8u, buffer);
}

static void an_image_takes_the_texel_a_pixel_centre_falls_in(void) {
    cf_software frame;
    const cf_backend backend = open_canvas(&frame, W, H);
    uint8_t source[8u * 8u * 4u];
    const uint32_t id = upload_sprite(backend, source);

    CF_CHECK(id != 0u, "an upload is handed a number");
    CF_CHECK(frame.held == 1u, "and the renderer says it is holding one");

    const cf_color paper = {9u, 9u, 9u, 255u};
    const cf_command stretched[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
                                    (cf_command){.kind = CF_COMMAND_IMAGE,
                                                 .rect = (cf_rect){0.0f, 0.0f, (float)W, (float)H},
                                                 .texture = id}};

    backend.submit(backend.user_data, stretched, 2u);

    /* Sixteen pixels across eight texels: two pixels share a texel, and the pair that straddles a
     * boundary is the one that takes the next. */
    CF_CHECK(pixel_of(&frame, 0u, 0u)[2] == 255u && pixel_of(&frame, 0u, 0u)[0] == 0u,
             "the first pixel takes the first texel");
    CF_CHECK(pixel_of(&frame, 1u, 0u)[1] == 0u, "and its neighbour shares it");
    CF_CHECK(pixel_of(&frame, 2u, 0u)[1] == 32u, "the third is into the second column");
    CF_CHECK(pixel_of(&frame, 0u, 10u)[0] == 5u * 32u && pixel_of(&frame, 0u, 10u)[1] == 0u,
             "and a pixel six rows down is five texels deep");

    /* One to one, in order: a pixel of the rect is a texel of the upload. */
    const cf_command exact[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
                                (cf_command){.kind = CF_COMMAND_IMAGE,
                                             .rect = (cf_rect){0.0f, 0.0f, 8.0f, 8.0f},
                                             .texture = id}};

    backend.submit(backend.user_data, exact, 2u);

    bool copied = true;

    for (uint32_t y = 0u; y < 8u && copied; ++y) {
        for (uint32_t x = 0u; x < 8u; ++x) {
            const uint8_t *at = pixel_of(&frame, x, y);

            copied = at[0] == (uint8_t)(y * 32u) && at[1] == (uint8_t)(x * 32u) && at[2] == 255u &&
                     at[3] == 255u;
        }
    }

    CF_CHECK(copied, "at its own size an upload copies texel for texel, in order");
    CF_CHECK(pixel_of(&frame, 9u, 9u)[0] == 9u, "and past the rect the paper is still the paper");

    /* The buffer was the caller's. Overwriting it moves nothing, because the upload was copied. */
    memset(source, 7u, sizeof source);
    backend.submit(backend.user_data, exact, 2u);

    CF_CHECK(pixel_of(&frame, 0u, 0u)[2] == 255u && pixel_of(&frame, 0u, 0u)[1] == 0u,
             "an upload the caller overwrote still draws what it was uploaded as");

    backend.release_texture(backend.user_data, id);

    CF_CHECK(frame.held == 0u, "a release hands the upload back");

    backend.submit(backend.user_data, exact, 2u);

    CF_CHECK(pixel_of(&frame, 0u, 0u)[0] == 9u, "an id that is retired draws nothing");
    CF_CHECK(frame.drawn == 1u && frame.skipped == 1u, "and says that it did");

    const uint32_t reused = backend.create_texture(backend.user_data, 8u, 8u, source);

    CF_CHECK(reused == id, "the number comes back to the next upload");
    CF_CHECK(frame.texture_slots == 1u, "and no slot was added to get it");

    /* A release nobody asked for, and an id that was never one: both are answers, not errors. */
    backend.release_texture(backend.user_data, 0u);
    backend.release_texture(backend.user_data, 999u);
    backend.release_texture(backend.user_data, reused);
    backend.release_texture(backend.user_data, reused);

    CF_CHECK(frame.held == 0u, "an id twice retired is retired once");

    backend.destroy(backend.user_data);

    CF_CHECK(frame.pixels == NULL && frame.textures == NULL,
             "the destroy hands the frame and the uploads back");
    CF_CHECK(frame.texture_slots == 0u, "and the table goes with them");
}

static void an_upload_is_refused_when_there_is_nothing_to_copy(void) {
    cf_software frame;
    const cf_backend backend = open_canvas(&frame, W, H);
    uint8_t source[8u * 8u * 4u];

    memset(source, 3u, sizeof source);

    CF_CHECK(backend.create_texture(backend.user_data, 0u, 8u, source) == 0u,
             "a side of none is not an image");
    CF_CHECK(backend.create_texture(backend.user_data, 8u, 8u, NULL) == 0u,
             "and neither are bytes that are not there");
    CF_CHECK(frame.held == 0u && frame.texture_slots == 0u,
             "a refused upload takes no id and no slot");

    const cf_command orphan[] = {(cf_command){
        .kind = CF_COMMAND_IMAGE, .rect = (cf_rect){0.0f, 0.0f, 8.0f, 8.0f}, .texture = 1u}};

    backend.submit(backend.user_data, orphan, 1u);

    CF_CHECK(frame.skipped == 1u, "an id the renderer never issued draws nothing");
    CF_CHECK(frame_is_clear(&frame), "and that claim is about the bytes, not only the counter");

    backend.destroy(backend.user_data);
}

/*
 * The cells a run leaves: the inked columns of the band's bottom row, which every sign stands on.
 * Reading them back as columns is what lets a test say "three clusters, three signs" without naming
 * a glyph.
 */
static uint32_t sign_columns(const cf_software *frame, uint32_t row, uint32_t *out,
                             uint32_t capacity) {
    uint32_t count = 0u;

    for (uint32_t x = 0u; x < frame->width && count < capacity; ++x) {
        if (pixel_of(frame, x, row)[0] == INK_BYTE) {
            out[count++] = x;
        }
    }

    return count;
}

/*
 * How far up one column the ink reaches from the bottom row. A column the frame does not have reads
 * as no ink: a run that failed to leave its third sign should cost a failed comparison, not a fault
 * the tier never gets to name.
 */
static uint32_t sign_height(const cf_software *frame, uint32_t column) {
    uint32_t height = 0u;

    if (column >= frame->width) {
        return 0u;
    }

    for (uint32_t row = frame->height; row > 0u; --row) {
        if (pixel_of(frame, column, row - 1u)[0] != INK_BYTE) {
            break;
        }

        height++;
    }

    return height;
}

static void a_run_leaves_one_sign_for_every_cluster_it_carries(void) {
    cf_software frame;
    const cf_backend backend = open_canvas(&frame, W, H);
    const cf_color paper = {0u, 0u, 0u, 255u};
    const cf_color ink = {INK_BYTE, INK_BYTE, INK_BYTE, 255u};
    const cf_rect strip = {0.0f, 0.0f, (float)W, (float)H};
    uint32_t columns[8] = {0u};

    const cf_command three[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
                                lined(strip, (cf_string){"abc", 3u}, false, false, ink)};

    backend.submit(backend.user_data, three, 2u);

    const uint32_t abc = digest_of(&frame);

    CF_CHECK(sign_columns(&frame, H - 1u, columns, 8u) == 3u, "three letters, three signs");
    CF_CHECK(columns[0] < columns[1] && columns[1] < columns[2],
             "and they stand in the order the run travels");

    for (uint32_t at = 0u; at < 3u; ++at) {
        const uint32_t height = sign_height(&frame, columns[at]);

        CF_CHECK(height >= 1u && height <= H, "every sign fits the band it was laid in");
    }

    /* A whole number out of the cluster's bytes, so two different letters in the same cell leave
     * different bytes and the same letters leave the same ones. */
    const cf_command other[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
                                lined(strip, (cf_string){"abd", 3u}, false, false, ink)};

    backend.submit(backend.user_data, other, 2u);

    CF_CHECK(digest_of(&frame) != abc, "the same three cells with other bytes are another frame");
    CF_CHECK(sign_columns(&frame, H - 1u, columns, 8u) == 3u, "in the same three cells");

    /* Four bytes, two characters: a mark written on a letter rides with it, so the accented letter
     * is one thing a reader sees and leaves one sign - and the letter after it leaves the second.
     */
    const cf_command accents[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
                                  lined(strip, (cf_string){"e\xcc\x81x", 4u}, false, false, ink)};

    backend.submit(backend.user_data, accents, 2u);

    CF_CHECK(sign_columns(&frame, H - 1u, columns, 8u) == 2u,
             "a combining mark joins the letter it follows instead of standing on its own");

    /* The order a run travels. Handed the letters reversed with the direction set, the renderer
     * places them from the right edge - which is the same frame, and the only way these two agree.
     */
    const cf_command ltr[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
                              lined(strip, (cf_string){"abc", 3u}, false, false, ink)};
    const cf_command rtl_reversed[] = {
        fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
        lined(strip, (cf_string){"cba", 3u}, false, true, ink)};
    const cf_command rtl_same[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
                                   lined(strip, (cf_string){"abc", 3u}, false, true, ink)};

    backend.submit(backend.user_data, ltr, 2u);

    const uint32_t forwards = digest_of(&frame);

    backend.submit(backend.user_data, rtl_reversed, 2u);

    CF_CHECK(digest_of(&frame) == forwards,
             "a run turned round carries its letters to the other end");

    backend.submit(backend.user_data, rtl_same, 2u);

    CF_CHECK(digest_of(&frame) != forwards,
             "and the same bytes without the turn are another frame");

    /* A run the width cannot hold: more clusters than columns, so signs share columns and the later
     * one lands on top. Nothing is written outside the band, which is the claim worth keeping. */
    const cf_command crowded[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
                                  lined((cf_rect){4.0f, 0.0f, 3.0f, (float)H},
                                        (cf_string){"abcdefgh", 8u}, false, false, ink)};

    backend.submit(backend.user_data, crowded, 2u);

    CF_CHECK(sign_columns(&frame, H - 1u, columns, 8u) >= 1u, "the crowded run still draws");

    bool inside = true;

    for (uint32_t y = 0u; y < H && inside; ++y) {
        for (uint32_t x = 0u; x < W; ++x) {
            if (pixel_of(&frame, x, y)[0] == INK_BYTE && (x < 4u || x > 6u)) {
                inside = false;
                break;
            }
        }
    }

    CF_CHECK(inside, "and not one of its signs leaves the three columns it was given");

    backend.destroy(backend.user_data);
}

static void an_ellipsis_takes_the_cell_after_the_bytes(void) {
    cf_software frame;
    const cf_backend backend = open_canvas(&frame, W, H);
    const cf_color paper = {0u, 0u, 0u, 255u};
    const cf_color ink = {INK_BYTE, INK_BYTE, INK_BYTE, 255u};
    const cf_rect strip = {0.0f, 0.0f, (float)W, (float)H};
    uint32_t columns[8] = {0u};

    /* Three cells across sixteen columns: the pixel whose centre falls in the third of them is the
     * one the closing sign stands on. */
    const uint32_t last_cell = (2u * 2u + 1u) * W / (2u * 3u);
    const uint32_t height = 1u + CF_ELLIPSIS % H;

    const cf_command capped[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
                                 lined(strip, (cf_string){"ab", 2u}, true, false, ink)};

    backend.submit(backend.user_data, capped, 2u);

    CF_CHECK(sign_columns(&frame, H - 1u, columns, 8u) == 3u,
             "two letters and the sign that closes them fill three cells");
    CF_CHECK(columns[2] == last_cell, "and the cap takes the cell after the bytes");
    CF_CHECK(sign_height(&frame, columns[2]) == height,
             "its height is the closing codepoint's own number, bounded to the band");

    /* The cap alone, which is what a widget draws when a value will not fit in one pixel. */
    const cf_command only[] = {fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, paper, 0.0f),
                               lined(strip, (cf_string){NULL, 0u}, true, false, ink)};

    backend.submit(backend.user_data, only, 2u);

    CF_CHECK(sign_columns(&frame, H - 1u, columns, 8u) == 1u, "the cap alone takes the band");
    CF_CHECK(frame.drawn == 2u && frame.skipped == 0u, "and it is a command the renderer drew");

    /* A run with neither bytes nor a cap has no sign to leave, so it is counted as nothing shown -
     * the same answer an empty line of a page costs. */
    const cf_command nothing[] = {lined(strip, (cf_string){NULL, 0u}, false, false, ink)};

    backend.submit(backend.user_data, nothing, 1u);

    CF_CHECK(frame.skipped == 1u && frame.drawn == 0u, "a run that carries nothing leaves nothing");
    CF_CHECK(frame_is_clear(&frame), "and the frame is a layer again");

    backend.destroy(backend.user_data);
}

static void two_renderers_of_one_stream_agree_to_the_byte(void) {
    const cf_command stream[] = {
        fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, (cf_color){20u, 30u, 40u, 255u}, 0.0f),
        fill_at((cf_rect){1.0f, 1.0f, 10.0f, 10.0f}, (cf_color){200u, 0u, 0u, 128u}, 4.0f),
        bordered((cf_rect){2.0f, 2.0f, 8.0f, 8.0f}, (cf_edges){1.0f, 1.0f, 1.0f, 1.0f},
                 (cf_color){0u, 0u, 0u, 255u}),
        lined((cf_rect){0.0f, 10.0f, 12.0f, 12.0f}, (cf_string){"hello", 5u}, false, false,
              (cf_color){255u, 255u, 255u, 255u}),
    };

    cf_software one;
    cf_software two;
    const cf_backend first = open_canvas(&one, W, H);
    const cf_backend second = open_canvas(&two, W, H);

    first.submit(first.user_data, stream, 4u);
    const uint32_t once = digest_of(&one);

    first.submit(first.user_data, stream, 4u);

    CF_CHECK(digest_of(&one) == once, "one renderer, submitted twice, is one frame");

    second.submit(second.user_data, stream, 4u);

    /* The claim the whole tier rests on: two renderers that never met, in one process, drawing one
     * stream. A float anywhere in the geometry would come out different here. */
    CF_CHECK(digest_of(&one) == digest_of(&two), "another renderer of the same stream agrees");
    CF_CHECK(one.drawn == two.drawn && one.skipped == two.skipped, "and counts the commands alike");
    CF_CHECK(one.drawn + one.skipped == 4u, "every command was drawn or skipped, never both");

    /* Translucent over opaque: the page's own fill is under the panel, and the panel's alpha is
     * what a byte comparison of that one pixel then measures. */
    const uint8_t *over = pixel_of(&two, 6u, 6u);

    CF_CHECK(over[3] == 255u, "a translucent fill over an opaque one is opaque");
    CF_CHECK(over[0] > 20u && over[0] < 200u, "and its red sits between the two it joined");

    first.destroy(first.user_data);
    second.destroy(second.user_data);
}

static int log_count;

static void count_backend_logs(cf_log_channel channel, const char *message, void *user_data) {
    (void)message;
    (void)user_data;

    if (channel == CF_LOG_BACKEND) {
        log_count++;
    }
}

static void a_refused_output_and_a_destroyed_renderer_draw_nothing(void) {
    /* Nobody's renderer: the slots answer, and no byte is written because there is nowhere to. */
    const cf_backend none = cf_backend_software(NULL, &(cf_software_config){W, H});
    const cf_command stream[] = {
        fill_at((cf_rect){0.0f, 0.0f, (float)W, (float)H}, (cf_color){1u, 2u, 3u, 255u}, 0.0f)};

    CF_CHECK(none.user_data == NULL && none.submit != NULL,
             "a renderer nobody named still answers");

    none.submit(none.user_data, stream, 1u);
    none.present(none.user_data);
    none.destroy(none.user_data);

    CF_CHECK(none.surface(none.user_data).width == 0.0f, "and it reports no output to nobody");
    CF_CHECK(none.create_texture(none.user_data, 8u, 8u, stream) == 0u,
             "and uploads nothing it could not draw");

    cf_software frame = {0};
    const cf_backend refused = cf_backend_software(&frame, &(cf_software_config){0u, 0u});

    CF_CHECK(frame.pixels == NULL && frame.width == 0u, "an output of no extent holds no bytes");
    CF_CHECK(refused.surface(refused.user_data).width == 0.0f, "and it says so as an empty output");

    refused.submit(refused.user_data, stream, 1u);

    CF_CHECK(refused.create_texture(refused.user_data, 8u, 8u, stream) == 0u,
             "a renderer with no frame takes no upload either");

    cf_log_install(count_backend_logs, NULL);
    log_count = 0;

    const cf_backend too_big = cf_backend_software(&frame, &(cf_software_config){70000u, 4u});

    CF_CHECK(frame.pixels == NULL, "a side no buffer can hold is refused too");
    CF_CHECK(log_count == 1, "and the refusal is the kind a person has to be told about");

    too_big.destroy(too_big.user_data);
    cf_log_install(NULL, NULL);

    /* Asked again at a size it can hold, the same renderer takes the frame it was refused, and the
     * teardown after a submit leaves the bytes handed back rather than dangling. */
    const cf_backend open = cf_backend_software(&frame, &(cf_software_config){4u, 2u});

    CF_CHECK(frame.pixels != NULL && frame.width == 4u && frame.height == 2u,
             "the same renderer, asked for a real extent, takes it");

    const cf_command small[] = {
        fill_at((cf_rect){0.0f, 0.0f, 4.0f, 2.0f}, (cf_color){5u, 6u, 7u, 255u}, 0.0f)};

    open.submit(open.user_data, small, 1u);
    open.present(open.user_data);

    const uint32_t presented = frame.presents;

    open.destroy(open.user_data);
    open.submit(open.user_data, small, 1u);
    open.present(open.user_data);

    CF_CHECK(frame.pixels == NULL, "the destroy handed the bytes back");
    CF_CHECK(frame.drawn == 1u, "and a submit through a destroyed backend drew nothing new");
    /* A present counts the host's turn rather than a draw: the shell presents every loop whether or
     * not a frame was behind it, and the history a host reads after the teardown is the session's.
     */
    CF_CHECK(frame.presents == presented + 1u, "and the present the host took is still counted");
}

int main(void) {
    CF_RUN(a_rect_covers_the_pixels_its_own_span_reaches);
    CF_RUN(a_frame_with_nothing_submitted_is_a_layer);
    CF_RUN(a_clip_keeps_the_pixels_its_own_span_covers);
    CF_RUN(a_rounded_corner_is_cut_by_the_distance_to_a_pixel_centre);
    CF_RUN(a_border_paints_the_band_between_the_box_and_its_inset);
    CF_RUN(an_image_takes_the_texel_a_pixel_centre_falls_in);
    CF_RUN(an_upload_is_refused_when_there_is_nothing_to_copy);
    CF_RUN(a_run_leaves_one_sign_for_every_cluster_it_carries);
    CF_RUN(an_ellipsis_takes_the_cell_after_the_bytes);
    CF_RUN(two_renderers_of_one_stream_agree_to_the_byte);
    CF_RUN(a_refused_output_and_a_destroyed_renderer_draw_nothing);

    return CF_REPORT();
}
