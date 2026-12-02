/*
 * List: a run of equal rows, with only the ones the viewport can show declared.
 *
 * The pane below holds two hundred rows and builds the handful that fit it, so the frame's
 * nodes, its measurements and its commands all stay the size of the window rather than the
 * size of the data. Scrolling the pane is the proof: the line under it counts the rows this
 * frame declared, and that number does not grow however far the wheel has been turned.
 */
#include "pages.h"

#define LIST_KEY "cf/site/list"
#define SEEN_KEY "cf/site/list/seen"
#define LIST_ROWS 200u
#define ROW_BYTES 32u
#define CAPTION_BYTES 64u

/* What the row factory needs beyond the index: the table of values to paint with, and the
 * count it is asked to keep for the line under the pane. */
typedef struct list_demo {
    const site_view *view;
    uint32_t *declared;
} list_demo;

static cf_node make_list_row(cf_ctx *ctx, uint32_t index, void *user_data) {
    list_demo *const demo = user_data;
    char *chars = cf_frame_alloc(ctx, ROW_BYTES);

    if (demo == NULL || demo->view == NULL || chars == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    ++*demo->declared;
    snprintf(chars, ROW_BYTES, "Row %u", index);

    cf_node row = site_text(ctx, demo->view, SITE_FACE_PROSE, demo->view->prose, chars);
    /* The list holds every row to the height it was given, so the row only has to say what
     * makes it a row rather than a paragraph: the rule under it. */
    row.style.width = CF_PERCENT(100.0f);
    row.style.border.bottom = CF_PT(CHIP_EDGE);
    row.style.border_color = demo->view->edge;

    return row;
}

static cf_node list_demo_box(cf_ctx *ctx, const site_view *view) {
    uint32_t *const declared = cf_state(ctx, cf_ctx_key(ctx, SEEN_KEY), sizeof *declared);
    char *caption = cf_frame_alloc(ctx, CAPTION_BYTES);

    if (declared == NULL || caption == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    *declared = 0u;

    /* The builder runs inside the call below and nothing keeps the pointer after it, so the
     * struct it is handed can be a local of this frame. */
    list_demo demo = {.view = view, .declared = declared};

    cf_node rows = cf_list(ctx, LIST_KEY, PREVIEW_BOX_HEIGHT, PREVIEW_ROW_HEIGHT, LIST_ROWS,
                           make_list_row, &demo);

    snprintf(caption, CAPTION_BYTES, "%u of %u rows declared by this frame", *declared, LIST_ROWS);

    cf_node line = site_text(ctx, view, SITE_FACE_PROSE, view->aside, caption);
    /* Both the pane and the line under it are told the width the page's box is allowed: a
     * caption left to measure its whole run would widen the preview past a phone's column,
     * and the width is the one axis no scroller saves a page from. The pane's height is a
     * whole number of rows, so no row is cut in half above the line under it. */
    rows.style.width = CF_PT(PREVIEW_BOX_WIDTH);
    line.style.width = CF_PT(PREVIEW_BOX_WIDTH);
    line.style.max_width = CF_AUTO;

    return cf_col(ctx,
                  (cf_style){.direction = CF_DIRECTION_COLUMN,
                             .row_gap = CF_PT(BLOCK_GAP),
                             .align_items = CF_ALIGN_START},
                  (cf_node[]){rows, line}, 2u);
}

static const char *const shown[] = {
    "static cf_node make_row(cf_ctx *ctx, uint32_t index, void *user_data) {",
    "    const note_list *const notes = user_data;",
    "    return cf_label(ctx, note_title(notes, index), &notes->fonts, notes->theme->ink);",
    "}",
    "",
    "cf_node pane = cf_list(ctx, \"notes\", 320.0f, 40.0f, note_count, make_row, notes);",
};

static const char *const named[] = {
    "/* a row keeps its slot while it is on screen and yields it when it is not */",
    "cf_scroll *held = cf_scroll_of(ctx, cf_ctx_key(ctx, \"notes\"));",
    "const float walked = held != NULL ? held->offset : 0.0f; /* the first row is int(walked/h) */",
};

static const char *const words[] = {
    "ctx", "name", "viewport_height", "row_height", "row_count", "make_row", "user_data",
};

static const char *const meanings[] = {
    "The context this frame is being declared into.",
    "The list's name. It keys the offset the wheel walks and the rows beside it, each under the "
    "index it is standing for, so a row that stays on screen keeps its place in the tree.",
    "How tall the list makes its own box. The rows past it are not declared at all, which is the "
    "point of the widget, so this is the number that decides what a frame costs.",
    "What every row is held to. One notch of the wheel walks one of these, and the count that "
    "fits the viewport is the count the frame builds.",
    "How many rows there are, whether or not this frame declares any of them.",
    "The function that declares one row at one index, counted from the start of the list rather "
    "than from wherever the window happens to be standing.",
    "Handed to the builder untouched, on every call it makes.",
};

cf_node site_page_list(cf_ctx *ctx, const site_view *view) {
    const cf_node usage = site_section(
        ctx, view, "Usage", "usage",
        (cf_node[]){
            site_p(ctx, view,
                   "A list is a viewport, a row height and a way to build one row. It works out "
                   "which rows the window can show, asks for exactly those, and holds each to "
                   "the height it was given - the geometry stays the virtualization's, so a row "
                   "factory that states one is stating it twice."),
            site_panel(ctx, view, named, SITE_COUNT(named)),
            site_aside(ctx, view,
                       "A row that is off screen does not exist this frame, so anything a page "
                       "wants to survive a row leaving the window belongs in the keyed block "
                       "rather than in the row. A builder allocating from the frame is fine: the "
                       "rows it hands over are read by this declaration alone."),
        },
        3u);

    const cf_node blocks[] = {
        site_preview(ctx, view, (cf_node[]){list_demo_box(ctx, view)}, 1u),
        site_panel(ctx, view, shown, SITE_COUNT(shown)),
        usage,
        site_section(ctx, view, "Arguments", "arguments",
                     (cf_node[]){site_pairs(ctx, view, SITE_FACE_MONO, words, meanings,
                                            SITE_COUNT(words), TERM_WIDTH)},
                     1u),
    };

    return site_page(ctx, view, "List", "list",
                     "Displays a run of equal rows, declaring only the ones the viewport can "
                     "show.",
                     blocks, SITE_COUNT(blocks));
}
