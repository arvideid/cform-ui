/*
 * Scrolling: content that does not fit, and the two widgets that say so.
 *
 * A scroller is a viewport and a name: it cuts whatever it holds at its own edge and the wheel
 * walks the rest. A list is that same viewport given a row height and a count, so it asks the page
 * for exactly the rows the window can show and declares none of the ones it cannot. The pane below
 * is the second of them, and one preview is enough for both because the boxes a row factory
 * returns are the boxes a scroller would have been handed - the virtualization changes what a frame
 * declares, not what anything looks like.
 */
#include "pages.h"

#define LIST_KEY "cf/site/scrolling/list"
#define ROW_BYTES 32u

/* Twenty rows past a window four of them tall: enough that the wheel has somewhere to go and the
 * frame still builds a handful of them rather than the whole table. */
#define LIST_ROWS 20u

static cf_node scrolling_empty(void) {
    return (cf_node){.style = cf_style_default()};
}

/*
 * One row: a card the page styled, not a line with a rule drawn under it. The list holds every row
 * to the height it was given, so the air between two cards is taken out of that height rather than
 * added to it - the outer box carries the gap, the card grows into what is left, and the words stay
 * centred in the space the row was promised. A gap added on top would have put the last row past
 * the bottom of the pane and left the height the wheel walks wrong by one row.
 */
static cf_node make_row(cf_ctx *ctx, uint32_t index, void *user_data) {
    const site_view *const view = user_data;
    char *chars = cf_frame_alloc(ctx, ROW_BYTES);

    if (view == NULL || chars == NULL) {
        return scrolling_empty();
    }

    snprintf(chars, ROW_BYTES, "Row %u", index + 1u);

    const cf_node label = site_text(ctx, view, SITE_FACE_PROSE, view->prose, chars);

    /* The well a chosen row of the site's own list wears, asked for by name rather than painted:
     * one tone and one round for every lifted box on every page. */
    cf_style card = view->chrome;
    card.direction = CF_DIRECTION_ROW;
    card.align_items = CF_ALIGN_CENTER;
    card.width = CF_PERCENT(100.0f);
    card.flex_grow = 1.0f;
    card.padding.left = CF_PT(CHIP_PADDING);
    card.padding.right = CF_PT(CHIP_PADDING);

    cf_style sheet = cf_style_default();
    sheet.direction = CF_DIRECTION_COLUMN;
    sheet.width = CF_PERCENT(100.0f);
    sheet.padding.bottom = CF_PT(ROW_GAP);

    return cf_col(ctx, sheet, (cf_node[]){cf_row(ctx, card, &label, 1u)}, 1u);
}

static cf_node list_demo(cf_ctx *ctx, const site_view *view) {
    /* The builder runs inside the call below and nothing keeps the pointer after it, so the view
     * can be handed over as the row's own user_data. A row is read, never owned. */
    cf_node rows = cf_list(ctx, LIST_KEY, PREVIEW_BOX_HEIGHT, PREVIEW_ROW_HEIGHT, LIST_ROWS,
                           make_row, (void *)view);

    /* The theme's scroll family paints a track, and a column of cards wants the page behind it
     * rather than a second well to sit in. The width is the page's decision, as it is for every
     * box here that refuses to be measured by what it carries. */
    rows.style.background = view->surface.background;
    rows.style.width = CF_PT(PREVIEW_PANE_WIDTH);

    return rows;
}

static const char *const shown_pane[] = {
    "cf_node pane = cf_scroller(ctx, \"log\", &content, 1u);",
    "pane.style.width = CF_PT(320.0f);",
    "pane.style.height = CF_PT(136.0f);",
};

static const char *const read_offset[] = {
    "/* the offset is the name's, so a handler or a test can read it back */",
    "cf_scroll *held = cf_scroll_of(ctx, cf_ctx_key(ctx, \"log\"));",
    "if (held != NULL && held->offset >= limit) {",
    "    held->offset = limit; /* or cf_scroll_clamp(offset, viewport, content) */",
    "}",
};

static const char *const shown_list[] = {
    "static cf_node make_row(cf_ctx *ctx, uint32_t index, void *user_data) {",
    "    const note_list *const notes = user_data;",
    "    return cf_label(ctx, note_title(notes, index), &notes->fonts, notes->theme->ink);",
    "}",
    "",
    "cf_node pane = cf_list(ctx, \"notes\", 320.0f, 40.0f, note_count, make_row, notes);",
};

static const char *const named_rows[] = {
    "/* a row keeps its slot while it is on screen and yields it when it is not */",
    "cf_scroll *held = cf_scroll_of(ctx, cf_ctx_key(ctx, \"notes\"));",
    "const float walked = held != NULL ? held->offset : 0.0f; /* the first row is int(walked/h) */",
};

static const char *const pane_words[] = {
    "ctx",
    "name",
    "children",
    "child_count",
};

static const char *const pane_meanings[] = {
    "The context this frame is being declared into.",
    /* The parentheses say one row of the table: the two literals are one sentence split for the
     * column, and a comma between them would slide every meaning below its word. */
    ("The scroller's name, which is also the name its offset is kept under. Two scrollers sharing "
     "one name share one offset, and the second one starts where the first left it."),
    "The boxes that ride the content column - usually one column already stating its own gaps.",
    "How many boxes that array holds.",
};

static const char *const list_words[] = {
    "ctx", "name", "viewport_height", "row_height", "row_count", "make_row", "user_data",
};

static const char *const list_meanings[] = {
    "The context this frame is being declared into.",
    "The list's name. It keys the offset the wheel walks, and the rows beside it are keyed under "
    "it with their index, so a row that stays on screen keeps its place in the tree.",
    "How tall the list makes its own box. The rows past it are not declared at all, which is the "
    "point of the widget, so this is the number that decides what a frame costs.",
    "What every row is held to - the height of the box the builder handed over, gap and all. One "
    "notch of the wheel walks one of these, and the count that fits the viewport is the count the "
    "frame builds.",
    "How many rows there are, whether or not this frame declares any of them.",
    "The function that declares one row at one index, counted from the start of the list rather "
    "than from wherever the window happens to be standing.",
    "Handed to the builder untouched, on every call it makes.",
};

cf_node site_page_scrolling(cf_ctx *ctx, const site_view *view) {
    const cf_node viewport = site_section(
        ctx, view, "A viewport that clips", "viewport",
        (cf_node[]){
            site_p(
                ctx, view,
                "A scroller is a box that clips and a name. The wheel it catches moves the "
                "content against the viewport's own extent, and a notch that reaches the end of "
                "the content is answered with nothing: the event goes on up to the page, so a "
                "pane at the bottom of its list stops the document it sits in from jumping under "
                "the same notch. What it holds is the page's business - a heading, a run of "
                "prose, two chips - and none of them has to be the height another is, which is "
                "the freedom the widget below gives up."),
            site_panel(ctx, view, shown_pane, SITE_COUNT(shown_pane)),
            site_panel(ctx, view, read_offset, SITE_COUNT(read_offset)),
            site_aside(ctx, view,
                       "Pad the column the children ride in rather than the window. The walked "
                       "range is the content box against the viewport's, so padding on the "
                       "viewport is spent at the top of the document and lost at the bottom of "
                       "it."),
        },
        4u);

    const cf_node list = site_section(
        ctx, view, "A list that builds what shows", "list",
        (cf_node[]){
            site_p(
                ctx, view,
                "A list is a viewport, a row height and a way to build one row. It works out "
                "which rows the window can show, asks for exactly those, and holds each to the "
                "height it was given - the geometry stays the virtualization's, so a row factory "
                "that states one is stating it twice. What the pane under is the factory's own "
                "work: the rows are cards with air inside them and a round on every corner, and "
                "nothing about them says they were built by index."),
            site_p(
                ctx, view,
                "The price is that every row is the height the page stated and the content is one "
                "factory rather than whatever was declared. The gain is that twenty rows or "
                "twenty thousand cost the same frame, because a row that is off screen is not a "
                "node at all - no box to lay out, no run to measure, nothing for a bridge to be "
                "told about beyond the rows that are standing in the window."),
            site_preview(ctx, view, (cf_node[]){list_demo(ctx, view)}, 1u),
            site_panel(ctx, view, shown_list, SITE_COUNT(shown_list)),
            site_panel(ctx, view, named_rows, SITE_COUNT(named_rows)),
            site_aside(ctx, view,
                       "A row that is off screen does not exist this frame, so anything a page "
                       "wants to survive a row leaving the window belongs in the keyed block "
                       "rather than in the row. A builder allocating from the frame is fine: the "
                       "rows it hands over are read by this declaration alone."),
        },
        6u);

    const cf_node arguments =
        site_section(ctx, view, "Arguments", "arguments",
                     (cf_node[]){
                         site_head(ctx, view, "cf_scroller", "scroller"),
                         site_pairs(ctx, view, SITE_FACE_MONO, pane_words, pane_meanings,
                                    SITE_COUNT(pane_words), TERM_WIDTH),
                         site_head(ctx, view, "cf_list", "list-arguments"),
                         site_pairs(ctx, view, SITE_FACE_MONO, list_words, list_meanings,
                                    SITE_COUNT(list_words), TERM_WIDTH),
                     },
                     4u);

    const cf_node blocks[] = {
        site_p(
            ctx, view,
            "Both widgets keep the distance they have walked under their own name rather than in "
            "a box, so the answer survives a rebuild, a resize and a change of page. Which of the "
            "two a page wants is one question: whether the content is fixed and merely too tall, "
            "in which case a scroller holds it, or too many of one thing to declare, in which "
            "case a list builds only the ones the window can show."),
        viewport,
        list,
        arguments,
    };

    return site_page(ctx, view, "Scrolling", "scrolling",
                     "Walks content past the edge of a box: a viewport that clips whatever it "
                     "holds, and a list that declares only the rows it shows.",
                     blocks, SITE_COUNT(blocks));
}
