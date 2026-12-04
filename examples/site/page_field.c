/*
 * Field: a box whose bytes a person types, and the buffer the build keeps for them.
 *
 * The box below edits for real: click in it, select a word, paste a run, walk the value back
 * with the key that undoes. What is typed lands in the block this page keeps under its own
 * name, which is why the line under the box can say what the value holds - the field writes
 * through the struct, and the build reads it back on the frame after the key.
 */
#include "pages.h"

#define FIELD_KEY "cf/site/field"
#define VALUE_BYTES 64u
#define CAPTION_BYTES 96u

/* The bytes and the marks over them, in one block: a field that edited a frame's own array
 * would be writing into memory the next build had already handed back to the arena. */
typedef struct site_value {
    char bytes[VALUE_BYTES];
    cf_text_edit edit;
} site_value;

/* The block is asked for at one size every frame, so the store never moves it. The pointer is
 * stated again anyway, because a struct that indexes its own array is only true of the address
 * it was seeded at, and a page that copies one of these has to be able to do it in one line. */
static site_value *held_value(cf_ctx *ctx) {
    site_value *const held = cf_state(ctx, cf_ctx_key(ctx, FIELD_KEY), sizeof *held);

    if (held == NULL) {
        return NULL;
    }

    if (held->edit.chars == NULL) {
        snprintf(held->bytes, sizeof held->bytes, "%s", "edit me");
        held->edit = (cf_text_edit){.chars = held->bytes,
                                    .length = (uint32_t)(sizeof("edit me") - 1u),
                                    .capacity = VALUE_BYTES,
                                    .caret = (uint32_t)(sizeof("edit me") - 1u)};
    }

    held->edit.chars = held->bytes;

    return held;
}

static cf_node field_demo(cf_ctx *ctx, const site_view *view) {
    site_value *const held = held_value(ctx);
    char *caption = cf_frame_alloc(ctx, CAPTION_BYTES);

    if (held == NULL || caption == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    cf_node box =
        cf_field(ctx, FIELD_KEY, &held->edit, &view->faces[SITE_FACE_PROSE], CF_FIELD_SINGLE);
    /* The field is a box before it is a run of text: with nothing stating its extent it hugs
     * whatever it holds, and a person typing into it watches the layout move. */
    box.style.width = CF_PT(PREVIEW_BOX_WIDTH);

    const uint32_t refused = held->edit.refusals;
    snprintf(caption, CAPTION_BYTES, "%u of %u bytes used, the caret at %u, %u run%s refused",
             held->edit.length, held->edit.capacity, held->edit.caret, refused,
             refused == 1u ? "" : "s");

    cf_node line = site_text(ctx, view, SITE_FACE_PROSE, view->aside, caption);
    /* The line is told the measure the box above it took rather than the length of its own
     * run: a caption that measured whole would make the preview wider than a phone's column
     * is, and the column takes its width from the widest thing in it. */
    line.style.width = CF_PT(PREVIEW_BOX_WIDTH);
    line.style.max_width = CF_AUTO;

    return cf_col(ctx,
                  (cf_style){.direction = CF_DIRECTION_COLUMN,
                             .row_gap = CF_PT(BLOCK_GAP),
                             .align_items = CF_ALIGN_START},
                  (cf_node[]){box, line}, 2u);
}

static const char *const shown[] = {
    "static char bytes[64];",
    "static cf_text_edit edit = {.chars = bytes, .capacity = sizeof bytes};",
    "",
    "cf_node box = cf_field(ctx, \"subscribe\", &edit, &fonts, CF_FIELD_SINGLE);",
    "box.style.width = CF_PT(280.0f);",
};

static const char *const multiline[] = {
    "/* the mode is the build's word, never a reading of the box */",
    "cf_node note = cf_field(ctx, \"note\", &edit, &fonts, CF_FIELD_MULTILINE);",
    "note.style.min_height = CF_PT(64.0f);",
};

static const char *const turning[] = {
    "/* the same box, reading from the other edge */",
    "edit.direction = CF_TEXT_RTL;",
    "cf_node box = cf_field(ctx, \"subscribe\", &edit, &fonts, CF_FIELD_SINGLE);",
    "/* the rows begin at the box's right edge and the arrows are read against that edge, */",
    "/* while the value the build reads back stays the sentence in the order it was written */",
};

static const char *const words[] = {
    "ctx", "name", "text", "stack", "mode",
};

static const char *const meanings[] = {
    "The context this frame is being declared into.",
    "The field's name. It keys the box, and the undo history is keyed under a name built from "
    "it, so a field that changes name between frames loses what it holds and what it could step "
    "back to. A page that keeps the value under this same name is never handed the field's block.",
    "The buffer and the marks over it: how much of it is written, where the caret stands, where "
    "the selection runs back to, how many runs it has refused for want of room, and which way its "
    "letters travel.",
    "The fonts the value is laid in. Without them the field still edits and only draws nothing.",
    "Whether Enter breaks a line. cf_field_mode.CF_FIELD_SINGLE keeps one row's height whatever "
    "it holds and leaves Enter for the box's own activate; cf_field_mode.CF_FIELD_MULTILINE lays "
    "the value into rows and answers up and down among them.",
};

cf_node site_page_field(cf_ctx *ctx, const site_view *view) {
    const cf_node usage = site_section(
        ctx, view, "Usage", "usage",
        (cf_node[]){
            site_p(ctx, view,
                   "A field is a buffer the build owns and a name. The keys a focused field "
                   "receives edit it in place: what the keyboard wrote lands at the caret over "
                   "whatever is selected, a press places the caret under the pointer and a drag "
                   "from it selects to wherever the pointer went."),
            site_p(ctx, view,
                   "Left and right held on Control or a command key step a word rather than a "
                   "character, C, X and V trade the selection with the host's clipboard, and Z "
                   "walks back over the field's own edits. That history is kept beside the box, "
                   "for as long as the box is declared and in a fixed amount of memory, so a "
                   "field over a long value walks back through fewer steps."),
            site_panel(ctx, view, multiline, SITE_COUNT(multiline)),
            site_p(ctx, view,
                   "A value whose letters travel to the left says so on the buffer, and the box "
                   "follows: its rows begin at the right edge, the key pointing left steps toward "
                   "the end of the bytes, and the erase key travels with the arrow it belongs to "
                   "rather than naming a side. What none of that touches is the value itself - the "
                   "bytes and the offsets inside them stay in the order they were written, so the "
                   "line a build writes about the field says the same sentence either way."),
            site_panel(ctx, view, turning, SITE_COUNT(turning)),
            site_aside(ctx, view,
                       "A value the buffer has no room for is refused whole rather than cut in "
                       "half, so the number a page watches is edit.refusals and not a caret that "
                       "stopped moving. A bare space is kept as the character the device sent, so "
                       "typing into a box never asks the page to act."),
        },
        6u);

    const cf_node blocks[] = {
        site_preview(ctx, view, (cf_node[]){field_demo(ctx, view)}, 1u),
        site_panel(ctx, view, shown, SITE_COUNT(shown)),
        usage,
        site_section(ctx, view, "Arguments", "arguments",
                     (cf_node[]){site_pairs(ctx, view, SITE_FACE_MONO, words, meanings,
                                            SITE_COUNT(words), TERM_WIDTH)},
                     1u),
    };

    return site_page(ctx, view, "Field", "field",
                     "Displays a box whose text a person types, selects, edits and copies.", blocks,
                     SITE_COUNT(blocks));
}
