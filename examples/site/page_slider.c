/*
 * Slider: a number between two ends, kept by the build and moved by a hand or the keys.
 *
 * The bar below is the widget and the number it writes is a block of this page's own, so a drag
 * changes something the frame reads back rather than a picture of a state. The caption under it is
 * that read, which is all a range asks a page to do.
 */
#include "pages.h"

#define RANGE_KEY "cf/site/slider"
#define SPOKEN_BYTES 48u

/* The number lives in the keyed block rather than beside the bar, for the reason a switch's bit
 * does: a frame's own bytes are gone before the release that would have read them, and a
 * file-scope float is one answer shared by every window in the process. */
static cf_node slider_demo(cf_ctx *ctx, const site_view *view) {
    float *const level = cf_state(ctx, cf_ctx_key(ctx, RANGE_KEY), sizeof *level);
    char *caption = cf_frame_alloc(ctx, SPOKEN_BYTES);

    if (level == NULL || caption == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    cf_node bar = cf_slider(ctx, RANGE_KEY, (cf_range){level, 0.0f, 100.0f, 5.0f}, NULL, NULL);
    /* The bar paints a number and no words about it, so the sentence a person reads out loud has
     * to be said by the build. The number a bridge is handed is written by the widget, in the
     * shape a page cannot choose - which is why a bar that must say "of ten" states its own name
     * and keeps the wording itself. */
    bar.name = cf_string_of("Volume");
    /* A bar carries no text and no image, so it has nothing to be measured by: left alone it is
     * as long as the design system's floor and no longer, which is a bar the reader can see but
     * not one the page laid out. The measure is stated here for the same reason the field states
     * its own - a control's width is the page's decision, not the widget's. */
    bar.style.width = CF_PT(PREVIEW_BOX_WIDTH);

    snprintf(caption, SPOKEN_BYTES, "the build's own number reads %g", (double)*level);

    cf_node line = site_text(ctx, view, SITE_FACE_PROSE, view->aside, caption);
    /* The line under the bar is told the bar's measure rather than the length of its own run,
     * because a caption measured whole would widen the preview past a phone's column. */
    line.style.width = CF_PT(PREVIEW_BOX_WIDTH);
    line.style.max_width = CF_AUTO;

    return cf_col(ctx,
                  (cf_style){.direction = CF_DIRECTION_COLUMN,
                             .row_gap = CF_PT(BLOCK_GAP),
                             .align_items = CF_ALIGN_START},
                  (cf_node[]){bar, line}, 2u);
}

static const char *const shown[] = {
    "float *const level = cf_state(ctx, cf_ctx_key(ctx, \"volume\"), sizeof *level);",
    "cf_range volume = {level, 0.0f, 100.0f, 5.0f};",
    "cf_node bar = cf_slider(ctx, \"volume\", volume, NULL, NULL);",
    "bar.name = cf_string_of(\"Volume\");",
    "/* the bar paints no text and measures nothing, so the page states how long it is */",
    "bar.style.width = CF_PT(160.0f);",
};

static const char *const asked[] = {
    "static void note_volume(cf_ctx *ctx, cf_id bar, void *user_data) {",
    "    const char *const setting = user_data;",
    "",
    "    save_setting(setting); /* the number has already moved by the time this runs */",
    "}",
    "",
    "cf_node bar = cf_slider(ctx, \"volume\", volume, note_volume, (void *)\"volume\");",
};

/* The same bar with the hand taken off it, stated here rather than on a page of its own: a
 * reader who has read what a range is has read everything the well adds. */
static const char *const read_only[] = {
    "cf_node well = cf_progress(ctx, \"work\", (cf_range){done, 0.0f, 100.0f, 0.0f});",
};

static const char *const words[] = {
    "ctx", "name", "range", "on_change", "user_data",
};

static const char *const meanings[] = {
    "The context this frame is being declared into.",
    "The bar's name, which keys its place across rebuilds. A control that changes identity between "
    "frames loses the focus a person is standing on.",
    "The number and where it may stand. `value` is the build's own float, read when the bar is "
    "declared and written when a person moves it. `low` and `high` are the ends it is clamped to. "
    "A `step` above zero is what one arrow moves and what the number snaps to, counted from `low`, "
    "so a range from 2.5 in halves reads 2.5, 3 and 3.5 and never 2.75. A step of zero leaves the "
    "number continuous, and then an arrow takes a twentieth of the range.",
    "Who is told the number moved, or NULL. A page that reads its own float on the next frame "
    "needs nobody to tell it; one that saves a setting does.",
    "Handed back to the handler unread.",
};

cf_node site_page_slider(cf_ctx *ctx, const site_view *view) {
    const cf_node usage = site_section(
        ctx, view, "Usage", "usage",
        (cf_node[]){
            site_p(ctx, view,
                   "A range is a number and two ends. The number is the build's - the widget "
                   "borrows it for as long as the bar is declared - and the theme's slider family "
                   "is what paints the bar while the widget keeps where the mark stands."),
            site_p(ctx, view,
                   "Nothing in a bar asks for a width: the filled part and the room ahead of the "
                   "mark only take the space they are given, so a page states the length the way "
                   "it would for a field. Left unsaid the bar paints the floor the design system "
                   "keeps for it, which is long enough to aim at and not the page's own measure."),
            site_p(ctx, view,
                   "Both hands ask the same way. A press jumps to where the pointer landed and "
                   "follows it until it is released, so a drag that runs off the end of the bar "
                   "keeps the number against that end. The arrows move one step, Page Up and Page "
                   "Down ten of them - a fifth of the range where no step was stated - and Home "
                   "and End take the ends. An arrow carried with a shell key in its chord belongs "
                   "to the host, and a bar the build switched off answers neither hand."),
            site_panel(ctx, view, asked, SITE_COUNT(asked)),
            site_p(
                ctx, view,
                "A bar that answers no hand is this one with the hand taken off it: "
                "`cf_progress` reads the float a page moves as its work runs and never writes to "
                "it, so the filled part is the same share of the same box and the only difference "
                "is who owns the number. A download's bar belongs to whoever counts the chunks, "
                "and a page that has stopped declares that bar `disabled` rather than hiding it - "
                "a bar whose work never started needs no control at all."),
            site_panel(ctx, view, read_only, SITE_COUNT(read_only)),
            site_aside(ctx, view,
                       "A bar nobody is told about still moves: the release repaints the frame, "
                       "the build runs again, and the next declaration reads the float the widget "
                       "wrote. The handler is for the page that has to do something besides "
                       "draw - and every move reports itself through the same door a field's "
                       "typing does, so a live region beside the bar can say the new number out."),
        },
        7u);

    const cf_node blocks[] = {
        site_preview(ctx, view, (cf_node[]){slider_demo(ctx, view)}, 1u),
        site_panel(ctx, view, shown, SITE_COUNT(shown)),
        usage,
        site_section(ctx, view, "Arguments", "arguments",
                     (cf_node[]){site_pairs(ctx, view, SITE_FACE_MONO, words, meanings,
                                            SITE_COUNT(words), TERM_WIDTH)},
                     1u),
    };

    return site_page(ctx, view, "Slider", "slider",
                     "Displays a number between two ends, writing it into a float the build owns "
                     "and telling the page whenever a hand moves it.",
                     blocks, SITE_COUNT(blocks));
}
