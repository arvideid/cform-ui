/*
 * Label: one line of text, and the mark that says the rest did not fit.
 *
 * The box below is the widget: the run is longer than the width it is given, so what
 * arrives is the part that fit and an ellipsis. Widening the window takes words back
 * out of the mark, which is the whole argument for declaring a run instead of drawing
 * one - a picture of the sentence would have to be redrawn by someone.
 *
 * The page carries the row widgets too. A list is a run of labels built by index rather than
 * declared one by one, and a scroller is the window that clips such a run; neither is a second
 * way of drawing words, and a reader sees the difference between them in one pane rather than in
 * two pages that look alike.
 */
#include "pages.h"

#define LIST_KEY "cf/site/label/rows"
#define ROW_BYTES 32u

/* Twenty rows past a window four of them tall: enough that the wheel has somewhere to go and the
 * frame still builds a handful of them rather than the whole table. */
#define LIST_ROWS 20u

/* A label's bytes are borrowed, which is why a literal is the honest thing to hand it: the
 * text has to outlive the frame, and a string in the program's read-only data always does. */
static cf_node label_demo(cf_ctx *ctx, const site_view *view) {
    cf_node line = cf_label(ctx,
                            cf_string_of("A run that is longer than the measure it is set "
                                         "in, and so closes with a mark rather than a "
                                         "word."),
                            &view->faces[SITE_FACE_PROSE], view->prose);
    line.style.width = CF_PT(PREVIEW_BOX_WIDTH);

    return line;
}

static cf_node rows_empty(void) {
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
        return rows_empty();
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

static cf_node rows_demo(cf_ctx *ctx, const site_view *view) {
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

static const char *const shown[] = {
    "const cf_node line = cf_label(ctx, cf_string_of(\"a run longer than its box\"), &fonts,",
    "                              theme->ink);",
    "line.style.width = CF_PT(240.0f);",
    "/* the cap is the box's: the run is cut to what fits and the mark says the rest is left */",
};

static const char *const wrapped[] = {
    "/* a run that should break instead of closing is a box the build declares */",
    "cf_text_content *content = cf_frame_alloc(ctx, sizeof *content);",
    "*content = (cf_text_content){.stack = fonts, .text = cf_string_of(\"the paragraph\")};",
    "",
    "return (cf_node){.style = style, .measure = cf_text_measure, .measure_data = content,",
    "                 .access = CF_ACCESS_LABEL};",
};

static const char *const rows_shown[] = {
    "/* the builder is called for one index at a time, counted from the start of the list */",
    "static cf_node make_row(cf_ctx *ctx, uint32_t index, void *user_data) {",
    "    return cf_label(ctx, note_title(user_data, index), &fonts, ink);",
    "}",
    "",
    "/* viewport height, row height, how many rows there are, however few get declared */",
    "cf_node rows = cf_list(ctx, \"notes\", 176.0f, 44.0f, note_count, make_row, notes);",
};

static const char *const pane_shown[] = {
    "/* the same pane with its boxes stated up front, which is all a scroller is */",
    "cf_node pane = cf_scroller(ctx, \"log\", &content, 1u);",
    "pane.style.width = CF_PT(320.0f);",
    "pane.style.height = CF_PT(176.0f);",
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

static const char *const turning[] = {
    "/* the same box, with its lines beginning at the other edge */",
    "*content = (cf_text_content){.stack = fonts, .text = cf_string_of(translated),",
    "                             .direction = CF_TEXT_RTL};",
    "/* the bytes stay as they were written; the edge the ink is measured from is what moves */",
};

static const char *const words[] = {
    "ctx",
    "text",
    "stack",
    "color",
};

static const char *const meanings[] = {
    "The context this frame is being declared into.",
    "The run: the bytes and how long they are. They are borrowed, so they have to outlive the "
    "frame that declares the box - a literal or an arena block both do, a local array does not.",
    "The fonts a line is walked in, in the order they are asked. A stack with no fonts in it "
    "measures nothing and paints nothing.",
    "The tone the glyphs are drawn in. It is stated here rather than inherited because the label "
    "has no box of its own to inherit from.",
};

cf_node site_page_label(cf_ctx *ctx, const site_view *view) {
    const cf_node usage = site_section(
        ctx, view, "Usage", "usage",
        (cf_node[]){
            site_p(ctx, view,
                   "A label is a run, the fonts to walk it in and the tone to walk it in. It "
                   "takes one line and no more: the text is capped to the measure its box ends "
                   "up with, and whatever does not fit is closed with an ellipsis."),
            site_aside(ctx, view,
                       "The cap is what makes a label the wrong box for a paragraph. A run that "
                       "should break onto the next line instead of ending is declared as a text "
                       "box with no max_lines stated, which is what every block of prose on this "
                       "site is."),
            site_panel(ctx, view, wrapped, SITE_COUNT(wrapped)),
            site_p(
                ctx, view,
                "A text box states which edge its lines begin from. The direction moves the order "
                "a line's stretches are drawn in and the side the ink is measured from, and "
                "nothing else: the bytes stay in the order they were written, the widths stay what "
                "the measure paid, and an offset is still an offset into the same text - which is "
                "what lets a page turn its direction for a translation without the layout under it "
                "moving. Letters and digits that are written to the left stay readable in their "
                "own "
                "order inside a paragraph that travels the other way."),
            site_panel(ctx, view, turning, SITE_COUNT(turning)),
            site_p(ctx, view,
                   "A label is its own name to a screen reader, so a box that carries words "
                   "needs nothing else said about it. That is also why a control with no child "
                   "labels - a switch, a picture - is named by cf_node.name instead."),
        },
        6u);

    /*
     * Rows, since a row of a list is the thing this page is about: one line of text. The list is
     * the widget a page reaches for when there are too many of them to declare, and the scroller
     * is the same window for a column the page already holds.
     */
    const cf_node rows = site_section(
        ctx, view, "Rows", "rows",
        (cf_node[]){
            site_p(
                ctx, view,
                "A list is a row height, a count and a function that declares one row at one "
                "index. It works out which rows the window can show, asks for exactly those, and "
                "holds each to the height it was given - so twenty rows or twenty thousand cost "
                "the same frame, because a row off screen is not a node at all: no box to lay "
                "out, no run to measure, nothing for a bridge to be told about. The pane under is "
                "the builder's own work, and nothing about it says it was built by index."),
            site_preview(ctx, view, (cf_node[]){rows_demo(ctx, view)}, 1u),
            site_panel(ctx, view, rows_shown, SITE_COUNT(rows_shown)),
            site_p(
                ctx, view,
                "A scroller is that same viewport with the boxes handed to it instead of a "
                "factory. It clips at its own edge, the wheel walks the content against it, and "
                "none of what it holds has to be the size any other part is - which is the "
                "freedom the list above gives up. What the two share is the name: the distance "
                "walked is kept under it rather than in a box, so it survives a rebuild, a resize "
                "and a change of page."),
            site_panel(ctx, view, pane_shown, SITE_COUNT(pane_shown)),
        },
        5u);

    const cf_node arguments = site_section(
        ctx, view, "Arguments", "arguments",
        (cf_node[]){
            site_pairs(ctx, view, SITE_FACE_MONO, words, meanings, SITE_COUNT(words), TERM_WIDTH),
            site_head(ctx, view, "cf_scroller", "scroller-arguments"),
            site_pairs(ctx, view, SITE_FACE_MONO, pane_words, pane_meanings, SITE_COUNT(pane_words),
                       TERM_WIDTH),
            site_head(ctx, view, "cf_list", "list-arguments"),
            site_pairs(ctx, view, SITE_FACE_MONO, list_words, list_meanings, SITE_COUNT(list_words),
                       TERM_WIDTH),
        },
        5u);

    const cf_node blocks[] = {
        site_preview(ctx, view, (cf_node[]){label_demo(ctx, view)}, 1u),
        site_panel(ctx, view, shown, SITE_COUNT(shown)),
        usage,
        rows,
        arguments,
    };

    return site_page(ctx, view, "Label", "label",
                     "Displays a single line of text, closed with an ellipsis when the box "
                     "cannot hold it.",
                     blocks, SITE_COUNT(blocks));
}
