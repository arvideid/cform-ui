/*
 * Concepts: how a page is written, in the words a caller ends up typing.
 *
 * The README points here rather than keeping a second list of the same words, because a
 * definition written in two places is two definitions and only one of them gets edited.
 * What the page is a transcription of is the headers and the three example programs: a
 * rule stated here that the code does not keep is the bug this file exists to avoid.
 *
 * Deliberately absent: the words a contributor needs and a caller never types - which
 * tier covers what, how a score is recorded, what a struct's slot count is. Those live
 * beside the code they describe, and a page about using a library is not where they help.
 */
#include "pages.h"

/* Two reflexes to put down before the first page makes sense. */
static const char *const habits[] = {"You don't keep the widget", "Identity is a name"};
static const char *const habit_means[] = {
    "There is no button to hold on to and repaint. Your build function answers what the screen "
    "should look like right now, cform compares that answer with the previous one, and what "
    "differs is what changes. Updating the screen means returning different nodes.",
    "A node is rebuilt every frame as a plain value, so what makes this frame's button the same "
    "button as last frame's is the string you gave it. Hover, keyboard focus, a scroll offset, a "
    "caret and anything you stored under a name all ride on that string.",
};

/* The words a caller meets in their own file, and nothing else. */
static const char *const words[] = {
    "node", "ctx", "style", "name", "state", "frame", "point", "theme", "role", "backend",
};
static const char *const meanings[] = {
    "One box on the screen - a card, a button, a line of text. A value you build rather than an "
    "object you own, addressed by an integer so a handle that went out of date reads as nothing "
    "instead of as somebody else's box.",
    "The context. Everything a frame is allowed to keep sits behind this one pointer, and it is "
    "the only thing handed to your build function.",
    "The fields that say how a box looks and packs: width, padding, gap, radius, background. The "
    "same vocabulary CSS uses, stated as a struct instead of a string parsed at load time.",
    "The string you give a widget or a block of state so the next frame finds the same one. Every "
    "widget builder takes one as its second argument.",
    "Bytes kept between frames under a name: a counter, a filter, a chosen index. Your node is "
    "rebuilt each frame, so anything that has to survive lives here instead.",
    "One pass of describe, measure, paint and draw. A screen that has not changed runs none, "
    "which is why a window nobody is touching costs nothing.",
    "The unit a style is stated in. On a plain display one point is one pixel; on a dense one the "
    "backend draws several for the same number, and nothing above the backend does that "
    "multiplication.",
    "One table of resting styles per widget family, so a control's hover, press, focus and "
    "disabled looks come from the design system rather than from the call site.",
    "What a box says it is - button, list, text field - which is how a theme knows which rules to "
    "apply to it and how an assistive reader can walk the page.",
    "The part that knows about windows, GPUs and pixels. You name one in the config; every number "
    "you write stays in points.",
};

/* The four steps, each with the part a caller writes or reads. */
static const char *const describe[] = {
    "/* Called whenever the screen needs to be known again. */",
    "static cf_node build(cf_ctx *ctx, void *user_data) {",
    "    const app *const me = user_data;   /* whatever the run keeps */",
    "",
    "    const cf_node title = cf_label(ctx, cf_string_of(\"Notes\"), &me->fonts,",
    "                                   me->theme->on_ink);",
    "    const cf_node pane = cf_scroller(ctx, \"list\", rows, row_count);",
    "",
    "    return CF_COL(ctx, me->theme->page, title, pane);",
    "}",
};

static const char *const measure[] = {
    "/* the frame lays the tree; you read the answer */",
    "cf_frame_layout(ctx, offer, origin);",
    "",
    "const cf_rect *box = cf_frame_rect(ctx, slot);",
    "",
    "/* NULL before anything has been laid, and for a box this frame",
    "   never declared, so a stale number reads as no box. */",
};

static const char *const emit[] = {
    "cf_paint(scratch, tree, rects, root, viewport, &list);",
    "",
    "/* Fills, borders, text and images, back to front, each one",
    "   carrying the box it may not be seen outside. That clip is",
    "   why a scrolled list stays in its window with no coordinate",
    "   transformed anywhere in your code. */",
};

static const char *const draw[] = {
    "backend.submit(user_data, list.commands, list.count);",
    "",
    "/* A backend turns the list onto a surface, reports clicks and",
    "   keystrokes back, answers how big the surface is and puts the",
    "   cursor under the box the frame asked for. */",
};

/* The rules a first page trips over. Each one has a symptom worth naming. */
static const char *const rules[] = {
    "A frame owns its own bytes",
    "Keep the number, not the address",
    "Copy a child list",
    "Ask for the next frame",
};
static const char *const rule_means[] = {
    "Everything a frame built - nodes, styles, the strings in them - comes from memory that is "
    "emptied when the next frame begins. A string you hand in therefore only has to stay alive "
    "until then, which is why a literal or your own buffer is fine and a pointer into a frame is "
    "not.",
    "`cf_frame_rect` answers a rect the frame owns. Copy the measurement out before the next build "
    "rather than holding the pointer, which the frame moves.",
    "The tree is read after your build function returns, so a child list built on the stack of "
    "that function has to be copied into the frame: `cf_children(ctx, list, count)` does it, and "
    "`CF_COL` and `CF_ROW` already call it. A bare `node.children = local_array` compiles, works "
    "in a debug build, and reads freed memory in an optimised one.",
    "Nothing runs when nothing moved, so a page whose own state is mid-motion - a tween, a timer, "
    "a row fading out - has to say so with `cf_request_frame`. Read the interval back with "
    "`cf_frame_seconds` and multiply by it, and the motion runs the same speed on any display.",
};

cf_node site_page_concepts(cf_ctx *ctx, const site_view *view) {
    const cf_node steps[] = {
        site_step(ctx, view, "01", "Describe", "describe",
                  "Your build function answers the whole page as nested calls: each box carrying "
                  "a cf_style and the boxes inside it. It runs whenever the screen needs to be "
                  "known again, and it is allowed to read anything you keep and to change nothing "
                  "in the tree it is describing.",
                  describe, SITE_COUNT(describe)),
        site_step(ctx, view, "02", "Measure", "measure",
                  "Layout turns the declaration into one position and size per box: flexbox as "
                  "the specification defines it, a useful subset of grid, and a question asked of "
                  "the measurer for anything only the content can size - text, an image.",
                  measure, SITE_COUNT(measure)),
        site_step(ctx, view, "03", "Emit", "emit",
                  "The paint walk writes a list of shapes in the order they cover each other. That "
                  "list is the whole agreement between your page and a device, and it is what a "
                  "test reads back instead of a screenshot.",
                  emit, SITE_COUNT(emit)),
        site_step(ctx, view, "04", "Draw", "draw",
                  "A backend puts the list on a real surface and reports what the person did next. "
                  "One over SDL3 ships here, and a headless recorder stands in for it in the "
                  "tests, so a frame can be checked without a display.",
                  draw, SITE_COUNT(draw)),
    };

    const cf_node reading[] = {
        site_link(ctx, view, "to-examples", "The example programs", SITE_BLOB "examples/"),
        site_link(ctx, view, "to-quickstart", "The README quickstart", SITE_BLOB "README.md"),
    };

    const cf_node blocks[] = {
        site_section(ctx, view, "Two things to unlearn", "habits",
                     (cf_node[]){
                         site_p(ctx, view,
                                "Most of this is the box model you already know under other "
                                "spellings. Two ideas are different, and they account for most of "
                                "what surprises a first page."),
                         site_pairs(ctx, view, SITE_FACE_PROSE, habits, habit_means,
                                    SITE_COUNT(habits), TERM_WIDTH),
                     },
                     2u),
        site_section(ctx, view, "Words you meet in your code", "words",
                     (cf_node[]){
                         site_p(ctx, view,
                                "Ten of them cover what a page is written with. Names follow the "
                                "code: functions and types are lowercase behind a `cf_` prefix, "
                                "macros and enum values are uppercase behind the same one, and no "
                                "type carries a `_t` ending."),
                         site_pairs(ctx, view, SITE_FACE_MONO, words, meanings, SITE_COUNT(words),
                                    WORD_WIDTH),
                     },
                     2u),
        site_section(
            ctx, view, "What happens in a frame", "a-frame",
            (cf_node[]){
                site_p(ctx, view,
                       "Four things happen between one screen and the next. You write the first "
                       "one; the rest run for you, and any of them can be called on its own by a "
                       "program that already has a loop or a renderer of its own."),
                steps[0],
                steps[1],
                steps[2],
                steps[3],
                site_note(ctx, view,
                          "The shell asks for a frame only when something moved: an event arrived, "
                          "the surface changed size, or a page said out loud that its own state is "
                          "mid-motion."),
            },
            6u),
        site_section(ctx, view, "Rules that will bite", "rules",
                     (cf_node[]){
                         site_p(ctx, view,
                                "Four rules about how long things live and how motion is driven. "
                                "Each is cheap to follow and unpleasant to debug from the other "
                                "side of a window."),
                         site_pairs(ctx, view, SITE_FACE_PROSE, rules, rule_means,
                                    SITE_COUNT(rules), TERM_WIDTH),
                     },
                     2u),
        site_strip(ctx, reading, SITE_COUNT(reading)),
    };

    return site_page(ctx, view, "Concepts", "concepts",
                     "How a page is written: what you describe, what survives between frames, and "
                     "the four things that happen in between.",
                     blocks, SITE_COUNT(blocks));
}
