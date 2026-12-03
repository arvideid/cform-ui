/*
 * Label: one line of text, and the mark that says the rest did not fit.
 *
 * The box below is the widget: the run is longer than the width it is given, so what
 * arrives is the part that fit and an ellipsis. Widening the window takes words back
 * out of the mark, which is the whole argument for declaring a run instead of drawing
 * one - a picture of the sentence would have to be redrawn by someone.
 */
#include "pages.h"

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

    const cf_node blocks[] = {
        site_preview(ctx, view, (cf_node[]){label_demo(ctx, view)}, 1u),
        site_panel(ctx, view, shown, SITE_COUNT(shown)),
        usage,
        site_section(ctx, view, "Arguments", "arguments",
                     (cf_node[]){site_pairs(ctx, view, SITE_FACE_MONO, words, meanings,
                                            SITE_COUNT(words), TERM_WIDTH)},
                     1u),
    };

    return site_page(ctx, view, "Label", "label",
                     "Displays a single line of text, closed with an ellipsis when the box "
                     "cannot hold it.",
                     blocks, SITE_COUNT(blocks));
}
