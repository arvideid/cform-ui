/*
 * Scroller: a viewport that walks the boxes it holds.
 *
 * The pane below is taller than the column inside it, so the wheel moves the column rather
 * than the page. Where it stopped is kept under the scroller's name and survives every rebuild
 * after it - resize the window, go and come back - because the offset is never stored in the
 * box, only in the block the name opens.
 */
#include "pages.h"

#define SCROLL_KEY "cf/site/scroller"
#define SCROLL_ROWS 12u
#define LINE_BYTES 24u
#define CAPTION_BYTES 64u

static cf_node scroller_demo(cf_ctx *ctx, const site_view *view) {
    cf_node *rows = cf_frame_alloc(ctx, SCROLL_ROWS * sizeof *rows);
    char *caption = cf_frame_alloc(ctx, CAPTION_BYTES);

    if (rows == NULL || caption == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    for (uint32_t i = 0u; i < SCROLL_ROWS; ++i) {
        char *chars = cf_frame_alloc(ctx, LINE_BYTES);

        if (chars == NULL) {
            rows[i] = (cf_node){.style = cf_style_default()};
            continue;
        }

        snprintf(chars, LINE_BYTES, "line %u of %u", i + 1u, SCROLL_ROWS);
        rows[i] = site_text(ctx, view, SITE_FACE_PROSE, view->prose, chars);
    }

    cf_style sheet = cf_style_default();
    sheet.direction = CF_DIRECTION_COLUMN;
    sheet.row_gap = CF_PT(CHIP_GAP);
    sheet.width = CF_PT(PREVIEW_BOX_WIDTH);

    const cf_node content = cf_col(ctx, sheet, rows, SCROLL_ROWS);

    cf_node box = cf_scroller(ctx, SCROLL_KEY, &content, 1u);
    /* The caller sizes the box. A scroller left to hug its content has nothing past its own
     * edge to walk, and the range a notch is clamped against is then nothing. */
    box.style.width = CF_PT(PREVIEW_BOX_WIDTH);
    box.style.height = CF_PT(PREVIEW_BOX_HEIGHT);

    const cf_scroll *held = cf_scroll_of(ctx, cf_ctx_key(ctx, SCROLL_KEY));
    snprintf(caption, CAPTION_BYTES, "the column has walked %d points",
             (int)(held != NULL ? held->offset : 0.0f));

    cf_node line = site_text(ctx, view, SITE_FACE_PROSE, view->aside, caption);
    /* The line is given the pane's own measure: left to hug its run it would be wider than
     * the box above it, and a preview that outgrows a phone's column has nowhere to go. */
    line.style.width = CF_PT(PREVIEW_BOX_WIDTH);
    line.style.max_width = CF_AUTO;

    return cf_col(ctx,
                  (cf_style){.direction = CF_DIRECTION_COLUMN,
                             .row_gap = CF_PT(BLOCK_GAP),
                             .align_items = CF_ALIGN_START},
                  (cf_node[]){box, line}, 2u);
}

static const char *const shown[] = {
    "cf_node pane = cf_scroller(ctx, \"log\", &content, 1u);",
    "pane.style.width = CF_PT(320.0f);",
    "pane.style.height = CF_PT(180.0f);",
};

static const char *const read[] = {
    "/* the offset is the name's, so a handler or a test can read it back */",
    "cf_scroll *held = cf_scroll_of(ctx, cf_ctx_key(ctx, \"log\"));",
    "if (held != NULL && held->offset >= limit) {",
    "    held->offset = limit; /* or cf_scroll_clamp(offset, viewport, content) */",
    "}",
};

static const char *const words[] = {
    "ctx",
    "name",
    "children",
    "child_count",
};

static const char *const meanings[] = {
    "The context this frame is being declared into.",
    /* The parentheses say one row of the table: the two literals are one sentence split for
     * the column, and a comma between them would slide every meaning below its word. */
    ("The scroller's name, which is also the name its offset is kept under. Two scrollers "
     "sharing one name share one offset, and the second one starts where the first left it."),
    "The boxes that ride the content column - usually one column already stating its own gaps.",
    "How many boxes that array holds.",
};

cf_node site_page_scroller(cf_ctx *ctx, const site_view *view) {
    const cf_node usage = site_section(
        ctx, view, "Usage", "usage",
        (cf_node[]){
            site_p(ctx, view,
                   "A scroller is a box that clips and a name. The wheel it catches moves the "
                   "content against the viewport's own extent, and a notch that reaches the end "
                   "of the content is answered with nothing: the event goes on up to the page, "
                   "so a pane at the bottom of its list stops the document it sits in from "
                   "jumping under the same notch."),
            site_panel(ctx, view, read, SITE_COUNT(read)),
            site_aside(ctx, view,
                       "Pad the column the children ride in rather than the window. The walked "
                       "range is the content box against the viewport's, so padding on the "
                       "viewport is spent at the top of the document and lost at the bottom of "
                       "it."),
        },
        3u);

    const cf_node blocks[] = {
        site_preview(ctx, view, (cf_node[]){scroller_demo(ctx, view)}, 1u),
        site_panel(ctx, view, shown, SITE_COUNT(shown)),
        usage,
        site_section(ctx, view, "Arguments", "arguments",
                     (cf_node[]){site_pairs(ctx, view, SITE_FACE_MONO, words, meanings,
                                            SITE_COUNT(words), TERM_WIDTH)},
                     1u),
    };

    return site_page(ctx, view, "Scroller", "scroller",
                     "Displays a viewport that walks the boxes it holds and clips the ones it "
                     "cannot show.",
                     blocks, SITE_COUNT(blocks));
}
