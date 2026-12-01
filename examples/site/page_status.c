/*
 * Where the library stands for someone about to build on it.
 *
 * Nothing here is a number a command does not print: the conformance tier, the bench rigs
 * and the widgets themselves are what the sentences describe, so a page that disagreed with
 * the suite is the bug this file exists to avoid. Scores are recorded at a version, which is
 * what lets a reader tell an old number from a wrong one.
 *
 * The contributor's view - which tier covers what, how a release is cut, what each gate
 * refuses - is not here. It lives beside the code it runs against.
 */
#include "pages.h"

/* Included so the score line names the version this page was built from rather than one
 * someone remembered to edit here as well. */
#include "cf/version.h"

/* The tier's own arithmetic, read off what its program prints. */
static const char *const score[] = {
    "fixtures run              522",
    "agreeing                  510",
    "misses, named in the file 12",
    ("recorded at               " CF_VERSION_STRING ", MSYS2 UCRT64 GCC"),
};

/* What a person using the widgets notices, in two columns: the box it shows up in and
 * what is wrong with it. A wall of prose is how these get read past. */
static const char *const edges[] = {
    "screen reader", "checkbox", "caret",     "field",        "long values",
    "tall glyphs",   "images",   "scrollbar", "state blocks",
};
static const char *const edge_means[] = {
    "the page says what every box is - a role, a name, a value, a state - but nothing carries "
    "that to Narrator, VoiceOver or AT-SPI yet, so a person on a screen reader hears nothing. "
    "This is the gap that matters most and the one that needs the most work.",
    "on and off read as two greys with no tick in either one, which is also the reading a person "
    "who cannot tell the two apart gets",
    "the bar in a text field does not blink, so where you are typing is harder to find at a "
    "glance",
    "double-click selects no word and triple-click no line, so taking a value apart is one "
    "keystroke at a time",
    "a field can undo only a limited number of whole saves, so a very long value may not walk "
    "back to the start of it",
    "a line is as tall as its first font says it is, so a fallback glyph taller than the latin "
    "face can be cut by a row the layout swears fits",
    "loading a picture means a BMP file; anything else is yours to decode and hand over as pixels",
    "a scrolling pane has no thumb to grab: it walks with the wheel, the arrow and page keys and "
    "the middle button",
    "a state block that grows answers a new pointer, so keep the name and ask again rather than "
    "caching the address",
};

/* What text still cannot do, named rather than described. None of it is faked by a style
 * field that would be ignored. */
static const char *const gaps[] = {
    "right-to-left", "shaping",        "typography", "letter boundaries",
    "wrapping",      "word detection", "fonts",
};
static const char *const gap_means[] = {
    "there is none, and no bidirectional ordering. The `direction` field of a style is the flexbox "
    "axis, not the text's.",
    "nothing for Arabic, Devanagari or Thai, where one letter is not one glyph",
    "no justification, no ligatures, no letter-spacing, no line-height as a style and no variable "
    "fonts",
    "an accent written onto a letter steps and deletes with the letter, but a Korean syllable "
    "spelled from separate parts can still come apart in more than one step",
    "a run too long for its box can break in the middle of one of those letters and leave a mark "
    "on the row above the letter it belongs to",
    "a word means a run of ASCII letters and digits, so a word key stops at an accented letter "
    "instead of crossing it, and reads a run of non-latin characters as one word however long it "
    "is",
    "a font has to be a file on disk rather than bytes in memory, and a stack of them is tried in "
    "order instead of chosen per script",
};

cf_node site_page_status(cf_ctx *ctx, const site_view *view) {
    const cf_node layout = site_section(
        ctx, view, "Is the layout right", "conformance",
        (cf_node[]){
            site_p(ctx, view,
                   "The engine implements the CSS flexbox specification, and it is scored against "
                   "somebody else's answer rather than its own. The cases come from Facebook's "
                   "Yoga, the layout engine React Native uses, and the boxes it expects were "
                   "measured in a real browser. Those expected boxes are translated into rows of "
                   "this library's own style and committed as ordinary C data, so nothing reads "
                   "Yoga or a browser while the tests run."),
            site_panel(ctx, view, score, SITE_COUNT(score)),
            site_p(ctx, view,
                   "Almost every miss is the same story. A browser snapped each edge to a whole "
                   "pixel before writing the number down, and the engine here returns exact "
                   "fractions and leaves rounding to whoever draws, because rounding is a "
                   "rendering decision rather than a layout one. A box 33.333 wide starting at "
                   "33.333 ends at 66.666, and snapping both edges gives it 33 to 67 - so the "
                   "grade fails on a box that is right."),
            site_aside(ctx, view,
                       "Anyone can run the same scoring: check the repository out and run ctest -R "
                       "yoga. It prints a line per category, and the cases it expects to miss are "
                       "named in the corpus file - so a fix that breaks another case, and a case "
                       "that quietly starts passing, both fail the run."),
        },
        4u);

    const cf_node speed = site_section(
        ctx, view, "Is it fast enough", "speed",
        (cf_node[]){
            site_p(
                ctx, view,
                "The target is ten thousand boxes laid out inside two milliseconds in a release "
                "build, and a screen that has not changed laying out nothing, emitting nothing "
                "and allocating nothing. The second half is what the recorded copy of every page "
                "on this site proves on every run. The first is not met for a deeply nested "
                "tree and is close for a flat one, and the published figures name the machine "
                "each came from - an absolute timing moves with the hardware and is only worth "
                "reading as a ratio."),
            site_link(ctx, view, "to-bench", "docs/bench.md", SITE_BLOB "docs/bench.md"),
        },
        2u);

    const cf_node checked = site_section(
        ctx, view, "How much of this is checked", "checked",
        (cf_node[]){
            site_p(ctx, view,
                   "Every push runs the whole suite without a display: a check per "
                   "layer, the layout corpus above, a recorded copy of what each page "
                   "of this site draws, and the timing rigs. On top of that come a "
                   "sanitiser pass, a build that installs the library and then "
                   "compiles a separate program against what landed in the prefix, and "
                   "the WebAssembly build of this site and of the gallery."),
            site_aside(ctx, view,
                       "What no automated check can see is on screen: which cursor "
                       "shape arrives, whether a phone raises a keyboard, where a "
                       "platform stands its candidate list, and what a screen reader "
                       "says out loud. Those need a person, which is why an issue "
                       "describing something that looks wrong is more use than a "
                       "pull request fixing it."),
        },
        2u);

    const cf_node rough = site_section(
        ctx, view, "What you will notice", "rough-edges",
        (cf_node[]){
            site_p(ctx, view,
                   "Everything below is a limit rather than a bug: the widget works, and this is "
                   "what it does not do yet."),
            site_pairs(ctx, view, SITE_FACE_PROSE, edges, edge_means, SITE_COUNT(edges),
                       TERM_WIDTH),
        },
        2u);

    const cf_node text = site_section(
        ctx, view, "What text still cannot do", "text",
        (cf_node[]){
            site_pairs(ctx, view, SITE_FACE_PROSE, gaps, gap_means, SITE_COUNT(gaps), WORD_WIDTH),
        },
        1u);

    const cf_node blocks[] = {
        layout,
        speed,
        checked,
        rough,
        text,
        site_strip(
            ctx,
            (cf_node[]){
                site_link(ctx, view, "to-issues", "Report what looks wrong", SITE_REPO "/issues"),
                site_link(ctx, view, "to-gallery", "The gallery in a tab", SITE_GALLERY)},
            2u),
    };

    return site_page(ctx, view, "Status", "status",
                     "How the layout is scored, what runs on every push, and the limits a person "
                     "using it will actually meet.",
                     blocks, SITE_COUNT(blocks));
}
