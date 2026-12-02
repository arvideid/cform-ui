/*
 * Introduction: what the library is for, the shape of one frame, and which header holds
 * what.
 *
 * README makes the argument for the design and the component pages show the controls, so
 * this page carries only the model a reader needs before either makes sense: a frame is
 * described, matched against what the last one said, laid out and handed over as commands.
 * The header table is here because a reader who has that list can go and read the source,
 * which is the documentation this project keeps most carefully.
 */
#include "pages.h"

/* What a build writes, what the frame does with it, and what arrives at the screen - the
 * three steps in the order the code runs them. */
static const char *const described[] = {
    "static cf_node build(cf_ctx *ctx, void *user_data) {",
    "    const hello *const host = user_data;",
    "    const cf_node text = cf_label(ctx, cf_string_of(\"press me\"), &host->fonts,",
    "                                 host->theme->on_ink);",
    "    const cf_node button = cf_button(ctx, \"greet\", say_hello, NULL, &text, 1u);",
    "",
    "    return CF_COL(ctx, host->theme->page, button);",
    "}",
};

static const char *const matched[] = {
    "/* the tree the context keeps is the only one that survives a frame */",
    "cf_frame_run(&ctx, build, host, size, seconds, &commands);",
};

static const char *const painted[] = {
    "/* one line per thing the screen is told to do */",
    "fill 0.00 0.00 1440.00 900.00 #fafafaff radius=0.00",
    "fill 0.00 44.00 1440.00 36.00 #18181bff radius=6.00",
    "text 12.00 52.00 68.00 20.00 #fafafaff len=8 ellipsis=0 \"press me\"",
};

/* Every header a program can include, in the order the layers build on each other. */
static const char *const headers[] = {
    "cf/types.h",   "cf/base.h",  "cf/style.h",   "cf/layout.h", "cf/text.h",
    "cf/paint.h",   "cf/event.h", "cf/node.h",    "cf/build.h",  "cf/widget.h",
    "cf/backend.h", "cf/app.h",   "cf/version.h", "cf/cf.h",
};

static const char *const meanings[] = {
    "The scalars every layer reads: a length that can be automatic, a color that can be "
    "unset, an interned name.",
    "The arena a frame is cut from, the interner behind its names, the ids that address a "
    "node across rebuilds, and the log.",
    "The box a node carries: sizes, gaps, padding, borders, the flex and grid knobs.",
    "What a box asks for and what it gets - the measure contract and the solver that answers "
    "it.",
    "UTF-8 runs, the clusters a caret steps between, and the fonts a run is laid in.",
    "The command stream a frame ends as, and the texture an image box paints.",
    "What the pointer and the keyboard said, and how a handler says it stopped there.",
    "The declared node and its handlers, what the box means to a screen reader, and the state "
    "a page keeps between frames.",
    "CF_COL, CF_ROW and the rest of the shorthand for stating a box without filling the struct "
    "by hand.",
    "The controls this site has a page for: a label, a button, a switch, a field, a picture, a "
    "list, a scroller.",
    "The contract a platform fills: the functions one drawn frame runs through, and the number "
    "that says which contract it is.",
    "The run loop: the window, the events, the frames, and when to stop.",
    "What this build is and what its number promises code compiled against it.",
    "Every header at once, for a program that would rather not choose.",
};

cf_node site_page_introduction(cf_ctx *ctx, const site_view *view) {
    const cf_node opening = site_p(
        ctx, view,
        "cform is a UI framework in C17. A program keeps a tree of boxes, states what the tree "
        "should look like whenever it might have to change, and gets back a list of the drawing "
        "commands that make that true. There is no object to hold on to, no widget to update and "
        "nothing to tear down: the tree is kept by the framework, and the program's own part is "
        "one function that answers a declaration.");

    const cf_node steps =
        site_section(ctx, view, "How a frame comes about", "a-frame",
                     (cf_node[]){
                         site_p(ctx, view,
                                "Three things happen between a person letting go of a key and the "
                                "screen changing. Every page in this documentation is written "
                                "against that run, so it is worth seeing once before anything "
                                "else is."),
                         site_step(ctx, view, "01", "Describe", "describe",
                                   "A build function answers one cf_node: a box with a style, "
                                   "some children, and whatever it measures. The controls under "
                                   "Components are functions that fill that struct for you.",
                                   described, SITE_COUNT(described)),
                         site_step(ctx, view, "02", "Match", "match",
                                   "The declaration is walked against the tree the context kept "
                                   "from the last frame. A box with the same name is the same "
                                   "box, so its scroll offset, its place in the keyboard's ring "
                                   "and the bytes a person typed into it all survive. A box that "
                                   "is gone is retired, and one that is new takes a free slot.",
                                   matched, SITE_COUNT(matched)),
                         site_step(ctx, view, "03", "Lay and paint", "lay-and-paint",
                                   "The boxes that changed are measured and placed, and the walk "
                                   "over them emits fills, borders, text and clips. The list of "
                                   "commands goes to a backend, which is the only part of the "
                                   "program allowed to know what a screen is. A frame with "
                                   "nothing new in it lays out nothing and emits nothing.",
                                   painted, SITE_COUNT(painted)),
                     },
                     4u);

    const cf_node the_headers =
        site_section(ctx, view, "The headers", "headers",
                     (cf_node[]){
                         site_p(ctx, view,
                                "Each header is one layer, and a layer may read the ones under it "
                                "and nothing above: the engine is usable on its own, the widgets "
                                "need it, and the window needs both. Read the header you need and "
                                "ignore the rest."),
                         site_pairs(ctx, view, SITE_FACE_MONO, headers, meanings,
                                    SITE_COUNT(headers), TERM_WIDTH),
                     },
                     2u);

    const cf_node ways[] = {
        site_link(ctx, view, "to-readme", "What the library is and the quickstart",
                  SITE_BLOB "README.md"),
        site_link(ctx, view, "to-gallery", "Every control on one page", SITE_GALLERY),
        site_link(ctx, view, "to-site", "The source of this site", SITE_BLOB "examples/site/"),
    };

    const cf_node blocks[] = {
        opening,
        steps,
        the_headers,
        site_strip(ctx, ways, SITE_COUNT(ways)),
    };

    return site_page(ctx, view, "Introduction", "introduction",
                     "A C UI framework that declares a frame instead of managing widgets: you "
                     "say what the screen should hold, and the tree, the layout and the drawing "
                     "follow.",
                     blocks, SITE_COUNT(blocks));
}
