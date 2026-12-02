/*
 * Checkbox: a box that is on or off, with the answer kept where the build put it.
 *
 * The square below is the widget and the bit it writes is a block of this page's own, so
 * pressing it changes something the frame reads back rather than a picture of a state. The
 * caption under it is that read, which is the whole of what a switch asks a page to do.
 */
#include "pages.h"

#define SWITCH_KEY "cf/site/checkbox"
#define CAPTION_BYTES 48u

/* The bit lives in the keyed block rather than beside the box: a frame's own bytes are gone
 * before the release that would have read them, and a file-scope bool is one answer shared by
 * every window in the process. */
static cf_node checkbox_demo(cf_ctx *ctx, const site_view *view) {
    bool *const on = cf_state(ctx, cf_ctx_key(ctx, SWITCH_KEY), sizeof *on);
    char *caption = cf_frame_alloc(ctx, CAPTION_BYTES);

    if (on == NULL || caption == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    cf_node box = cf_checkbox(ctx, SWITCH_KEY, on, NULL, NULL);
    /* The widget paints a square and nothing else, so the sentence a person reads out loud
     * about it has to be said by the build. Drawing a label beside the box does not say it. */
    box.name = cf_string_of("Email me when a release lands");

    snprintf(caption, CAPTION_BYTES, "the build's own bit reads %s", *on ? "on" : "off");

    const cf_node line = site_text(ctx, view, SITE_FACE_PROSE, view->aside, caption);

    return site_strip(ctx, (cf_node[]){box, line}, 2u);
}

static const char *const shown[] = {
    "bool *const on = cf_state(ctx, cf_ctx_key(ctx, \"subscribe\"), sizeof *on);",
    "cf_node box = cf_checkbox(ctx, \"subscribe\", on, NULL, NULL);",
    "box.name = cf_string_of(\"Email me when a release lands\");",
};

static const char *const asked[] = {
    "static void note_toggle(cf_ctx *ctx, cf_id box, void *user_data) {",
    "    const char *const field = user_data;",
    "",
    "    save_draft(field); /* the bit has already moved by the time this runs */",
    "}",
    "",
    "cf_node box = cf_checkbox(ctx, \"subscribe\", on, note_toggle, (void *)\"subscribe\");",
};

static const char *const words[] = {
    "ctx", "name", "checked", "on_toggle", "user_data",
};

static const char *const meanings[] = {
    "The context this frame is being declared into.",
    "The box's name, which keys its place across rebuilds. A box that changes identity between "
    "frames loses the focus a person is standing on.",
    "Where the answer is kept. The widget reads it when the box is declared and writes it when "
    "a person flips it, so the page that wants to switch something off itself moves the bit.",
    "Who is told the box moved, or NULL. A page that reads its own bit on the next frame needs "
    "nobody to tell it; one that saves as soon as a box changes does.",
    "Handed back to the handler unread.",
};

cf_node site_page_checkbox(cf_ctx *ctx, const site_view *view) {
    const cf_node usage = site_section(
        ctx, view, "Usage", "usage",
        (cf_node[]){
            site_p(ctx, view,
                   "A switch is a bit and a name. The bit is the build's - the widget borrows "
                   "it for as long as the box is declared - and the theme's checked variant is "
                   "what paints the difference between the two answers."),
            site_p(ctx, view,
                   "Flipping is the same act from either door: a release that starts and ends "
                   "inside the box, or Enter and the space bar while the box holds the focus. "
                   "The handler is not told which came, and a box the build switched off answers "
                   "neither."),
            site_panel(ctx, view, asked, SITE_COUNT(asked)),
            site_aside(ctx, view,
                       "A box nobody is told about still moves: the release repaints the frame, "
                       "the build runs again, and the next declaration states the bit the widget "
                       "wrote. The handler is for the page that has to do something besides "
                       "draw."),
        },
        4u);

    const cf_node blocks[] = {
        site_preview(ctx, view, (cf_node[]){checkbox_demo(ctx, view)}, 1u),
        site_panel(ctx, view, shown, SITE_COUNT(shown)),
        usage,
        site_section(ctx, view, "Arguments", "arguments",
                     (cf_node[]){site_pairs(ctx, view, SITE_FACE_MONO, words, meanings,
                                            SITE_COUNT(words), TERM_WIDTH)},
                     1u),
    };

    return site_page(ctx, view, "Checkbox", "checkbox",
                     "Displays a box that is on or off, writing the answer into a bit the build "
                     "owns.",
                     blocks, SITE_COUNT(blocks));
}
