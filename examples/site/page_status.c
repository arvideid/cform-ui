/*
 * Where the project stands.
 *
 * Nothing here is a number a script does not print: the conformance tier, the bench rigs
 * and every gate run on each push, so a page that stated a score the suite disagrees with
 * is the bug this file exists to avoid. The scores are recorded at a version, which is
 * what lets a reader tell an old number from a wrong one.
 */
#include "pages.h"

/* The tier's own arithmetic, transcribed from what `yoga_cases` prints. */
static const char *const score[] = {
    "Yoga's suite            543 fixtures",
    "portable into cf_style  522",
    "matching                510  (98% of what could be ported, 94% of the suite)",
    "recorded at             0.2.1, commit 5b58864, MSYS2 UCRT64 GCC",
};

static const char *const skipped[] = {"12 fixtures", "9 fixtures"};
static const char *const skip_reasons[] = {
    "need a measure callback, so the answer depends on real font metrics. That belongs to a "
    "text-backend test rather than to this tier.",
    "need display: contents, which cf_style has no field for. Both are counted rather than "
    "quietly dropped, so the denominator stays the whole suite.",
};

static const char *const floors[] = {
    "aligncontent   64 of 64",
    "boxsizing      46 of 46",
    "rounding        3 of 13",
};

/* Each rough edge, in the two columns a list of them needs: the box it shows up in and
 * what is wrong with it. A wall of prose is how these get read past. */
static const char *const edges[] = {"checkbox", "caret",  "field", "undo",
                                    "text",     "images", "state", "scroller"};
static const char *const edge_means[] = {
    "on and off read in tone alone, with no tick - and no mark a reader who cannot tell two "
    "greys apart could read",
    "a solid bar that does not blink, because blinking wants a frame every half second and the "
    "idle frame is the number the bench rig prints",
    "its own walk of the value keeps a fixed count of rows, so a caret cannot be pointed past "
    "them; double-click selects no word and triple-click no line",
    "whole images of the buffer, sixteen inside four KiB, so a long value walks back through "
    "fewer steps",
    "a line is as tall as its first font says, so a fallback glyph taller than the latin face "
    "is cut by a row the layout swears fits",
    "loading is BMP",
    "a block that grows hands back a new pointer, and a host that cached the old one is the "
    "hazard the API warns about",
    "no thumb to grab: a build declares its boxes before anything has been measured, so the "
    "widget cannot know how tall its own viewport is, and the page is walked by wheel, keys "
    "and the middle button until a measure lands after layout",
};

/* What text still cannot do, named rather than described: each of these is a chapter of
 * its own to write, and none of them is faked by a style field that would be ignored. */
static const char *const gaps[] = {"direction", "shaping",     "fine typeset", "boundaries",
                                   "wrapping",  "word breaks", "fonts"};
static const char *const gap_means[] = {
    "no right-to-left and no bidirectional text - cf_style.direction is the flexbox axis, not "
    "the text's",
    "nothing for Arabic, Devanagari or Thai, where one codepoint is not one glyph",
    "no justification, no ligature, no letter-spacing, no line-height as a style and no "
    "variable fonts",
    "graphemes are a subset of UAX #29: the editor steps and deletes whole characters, but a "
    "Hangul syllable spelled with separate jamo still comes apart in more than one step",
    "does not use those boundaries, so a run too long for its box can break at a scalar and "
    "leave a mark on the row above its letter",
    "the cluster key names a run by its leading byte, so anything above ASCII is neither blank "
    "nor letter",
    "come from disk, not memory, and a stack is tried in order rather than chosen per script",
};

cf_node site_page_status(cf_ctx *ctx, const site_view *view) {
    const cf_node conformance = site_section(
        ctx, view, "Does the layout match the real thing", "conformance",
        (cf_node[]){
            site_p(ctx, view,
                   "Our own tests can only prove we match what we already believe. So the same "
                   "screens are run against Facebook Yoga - the layout engine React Native uses "
                   "- which checks in the boxes a real browser measured for each of its test "
                   "screens. Those recorded boxes are the answer key, translated into cf_style "
                   "rows by tools/gentest.py and committed as ordinary C data, so nothing reads "
                   "Yoga or a browser at test time."),
            site_panel(ctx, view, score, SITE_COUNT(score)),
            site_aside(ctx, view,
                       "The tier prints a per-suite table on every run, so ctest -R yoga is the "
                       "check and this page is only the record."),
            site_pairs(ctx, view, skipped, skip_reasons, SITE_COUNT(skipped), TERM_WIDTH),
        },
        4u);

    const cf_node rounding = site_section(
        ctx, view, "The misses are one story", "rounding",
        (cf_node[]){
            site_p(ctx, view,
                   "The browser snapped every edge to a whole screen pixel before recording it. "
                   "cf_layout returns exact fractions and leaves rounding to whoever draws, "
                   "because rounding is a rendering decision rather than a layout one. The test "
                   "allows half a pixel, which a correct box can exceed purely from rounding: a "
                   "box 33.333 wide starting at 33.333 ends at 66.666, and snapping both edges "
                   "gives 33 to 67 - a whole 34 wide. So the grade fails, not the maths. It "
                   "stays a published difference until someone decides whether a layout engine "
                   "owns pixel-snapping."),
            site_p(ctx, view,
                   "tests/conformance/yoga_cases.c names the fixtures the corpus is known not to "
                   "match. One outside the list that starts to miss fails ctest, and one the "
                   "list still carries that starts to pass fails too, so a fix can no longer "
                   "cancel a break. Beside the names the same program holds one floor per "
                   "category."),
            site_panel(ctx, view, floors, SITE_COUNT(floors)),
        },
        3u);

    const cf_node speed = site_section(
        ctx, view, "What the rigs measure", "benchmarks",
        (cf_node[]){
            site_p(ctx, view,
                   "Four rigs print numbers on every push: layout of a nested flex tree, layout "
                   "of a flat grid, node churn and the commands one frame emits. The target is "
                   "10 000 boxes inside two milliseconds in a release build, and an idle frame "
                   "that lays out nothing, emits nothing and allocates nothing. The current "
                   "numbers and the machine each came from live beside the rig that prints them."),
            site_link(ctx, view, "to-bench", "docs/bench.md", SITE_BLOB "docs/bench.md"),
        },
        2u);

    const cf_node blocking = site_section(
        ctx, view, "What stops this being an application", "blocking",
        (cf_node[]){
            site_p(ctx, view,
                   "One thing, and it is not in the drawing: there is no platform accessibility "
                   "bridge. The page already says what every box is - cf_semantic_visit answers "
                   "one typed row for each box that declared a role, tested for ids that hold "
                   "across frames, whole UTF-8 names, values, selection and states - but nothing "
                   "carries that to Narrator, VoiceOver or AT-SPI, so a person on a screen reader "
                   "still hears nothing. What is left is one OS-side tree walker per platform, "
                   "which needs a desktop a human qualifies and therefore a plan before code."),
        },
        1u);

    const cf_node text_gap =
        site_section(ctx, view, "What text still cannot do", "text",
                     (cf_node[]){
                         site_pairs(ctx, view, gaps, gap_means, SITE_COUNT(gaps), WORD_WIDTH),
                     },
                     1u);

    const cf_node rough = site_section(
        ctx, view, "Rough edges that will bite a user", "rough-edges",
        (cf_node[]){
            site_pairs(ctx, view, edges, edge_means, SITE_COUNT(edges), TERM_WIDTH),
            site_aside(ctx, view,
                       "Several of the things a person notices are ones no headless tier can see: "
                       "which cursor shape arrives, whether a keyboard rises, where the platform "
                       "stands its candidate list, what a border covers on the raster, "
                       "device-loss recovery, and a screen reader's account of the page. Each is "
                       "a window a human qualifies."),
        },
        2u);

    const cf_node blocks[] = {
        conformance,
        rounding,
        speed,
        blocking,
        text_gap,
        rough,
        site_strip(ctx,
                   (cf_node[]){site_link(ctx, view, "to-corpus", "The ported corpus",
                                         SITE_BLOB "tests/conformance/yoga_cases.c"),
                               site_link(ctx, view, "to-semantic", "cf_semantic_visit",
                                         SITE_BLOB "include/cf/node.h")},
                   2u),
    };

    return site_page(ctx, view, "Status", "status",
                     "What four headless tiers prove, what they cannot see, and the one gap that "
                     "stops this being an application for somebody who cannot see the screen.",
                     blocks, SITE_COUNT(blocks));
}
