/*
 * Where the project stands, and how it is kept.
 *
 * Two pages, one file, because both answer questions a reader asks about the
 * repository rather than about the code: what is proven and what is missing, and
 * which command says so. Nothing here is a number a script does not print - the
 * conformance tier, the bench rigs and every gate below run on each push, so a
 * page that stated a score the suite disagrees with is the bug this file exists
 * to avoid. The scores are recorded at a version, which is what lets a reader
 * tell an old number from a wrong one.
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

/* What a report needs to become work, and where the line is drawn. */
static const char *const labels[] = {
    "bug",
    "enhancement",
    "needs-repro",
    "good-first-issue",
};

static const char *const label_meanings[] = {
    "the library does not do what its documentation says - the only label that makes a fix "
    "urgent",
    "a thing that would be better. Deferred freely, and never a reason to break a caller",
    "an open question to the reporter. No work happens while it is set, and it closes on "
    "staleness rather than on judgement",
    "self-contained, and the comment says which test file the fix belongs in",
};

static const char *const gates[] = {
    "Format",      "Layer graph",         "Version consistency",
    "API surface", "Documentation drift", "Tests",
    "Sanitisers",  "Installed consumer",  "Conformance",
    "Benchmarks",  "Public reachability",
};

static const char *const gate_runs[] = {
    "clang-format --dry-run --Werror over the files you touched: the style in .clang-format is "
    "what has to have arrived.",
    "python3 tools/check_includes.py: a source or a public header may not include a layer it "
    "does not link, reach into src/ internals, or let a raw value do a sentinel's job.",
    "cmake -P cmake/cform_version.cmake --check: CMakeLists.txt and include/cf/version.h "
    "stating different numbers is a release that lies.",
    "python3 tools/check_api.py: the surface differs from the last release by more than the "
    "version allows, an enum member's number moved, or the backend ABI moved without being "
    "written down. --probe checks the classifier itself.",
    "python3 tools/check_docs.py: a sentence names a slot count or an ABI number the header "
    "disagrees with, a link lands nowhere, a header is named by no page, a route is spelled "
    "differently in its two homes, or a page states a value tokens.h was meant to own.",
    "cmake --preset dev, cmake --build --preset dev, ctest --preset dev: anything, including a "
    "page of this site that renders no heading.",
    "The sanitize job runs ASan and UBSan over the whole suite: a frame that wrote outside the "
    "arena it was handed.",
    "The package job installs the tree into a prefix and builds an outside program against it: "
    "a build that works here but does not answer find_package or pkg-config from a prefix it "
    "was never configured with.",
    "./build/dev/bin/yoga_cases: a layout answer moved away from the reference implementation, "
    "or a category fell under its floor.",
    "The build job archives bench-<os>-<type>.log. Never red: a number that got worse is a "
    "judgement, and a number that got better by an implausible margin is usually a measurement "
    "that stopped measuring.",
    "python3 tools/check_reachability.py prints what it finds and exits zero today. It becomes "
    "a gate one release after it lands - see below.",
};

cf_node site_page_status(cf_ctx *ctx, const site_view *view) {
    const cf_node conformance = site_section(
        ctx, view, "Does the layout match the real thing", "conformance",
        (cf_node[]){
            site_p(ctx, view,
                   "Conformance means agreeing with a specification as someone else implemented "
                   "it. Our own tests can only prove we match what we already believe, so the "
                   "same screens are run through Facebook Yoga - the layout engine React Native "
                   "uses - and the boxes it published are compared with the boxes cf_layout "
                   "produces. Yoga is MIT-licensed and checks in the output of rendering each of "
                   "its test screens in a real browser: the styles set on every node beside the "
                   "box the browser measured. Those recorded files are the answer key, "
                   "translated into cf_style rows by tools/gentest.py and committed as ordinary "
                   "C data, so nothing reads Yoga or a browser at test time."),
            site_panel(ctx, view, score, SITE_COUNT(score)),
            site_aside(ctx, view,
                       "The tier prints a per-suite table on every run, so ctest -R yoga is the "
                       "check and this page is only the record. ctest is the authority."),
            site_pairs(ctx, view, skipped, skip_reasons, SITE_COUNT(skipped), TERM_WIDTH),
        },
        4u);

    const cf_node rounding = site_section(
        ctx, view, "The twelve misses are one story", "rounding",
        (cf_node[]){
            site_p(ctx, view,
                   "Chrome snapped every edge to a whole screen pixel before recording it. "
                   "cf_layout returns exact fractions and leaves rounding to whoever draws, "
                   "because rounding is a rendering decision rather than a layout one. The test "
                   "allows half a pixel, which a correct box can exceed purely from rounding: a "
                   "box 33.333 wide starting at 33.333 ends at 66.666, and snapping both edges "
                   "gives 33 to 67 - a whole 34 wide, a pixel from the exact answer. So the "
                   "grade fails, not the maths. Ten of the twelve are Yoga's own rounding suite, "
                   "which is that divergence stated outright; the other two hit it the same way. "
                   "Twenty-two individual box assertions across twelve fixtures, every one off "
                   "by the grade rather than missing a rule, and it stays a published difference "
                   "until someone decides whether a layout engine owns pixel-snapping."),
            site_p(ctx, view,
                   "tests/conformance/yoga_cases.c names the twelve fixtures the corpus is known "
                   "not to match. A fixture outside the list that starts to miss fails ctest, "
                   "and one the list still carries that starts to pass fails too, so a fix can "
                   "no longer cancel a break. Beside the names the same program holds one floor "
                   "per category, which catches the corpus being re-sorted in a way one file's "
                   "diff would never show."),
            site_panel(ctx, view, floors, SITE_COUNT(floors)),
        },
        3u);

    const cf_node speed = site_section(
        ctx, view, "What the rigs measure", "benchmarks",
        (cf_node[]){
            site_p(ctx, view,
                   "Four rigs print numbers on every push: layout of a nested flex tree, "
                   "layout of a flat grid, node churn and the commands one frame emits. The "
                   "target is 10 000 boxes laid out inside two milliseconds in a release build, "
                   "and an idle frame that lays out nothing, emits nothing and allocates "
                   "nothing. The current numbers, the machine each one came from and what a "
                   "change to them means are in the one file the repository keeps for them."),
            site_link(ctx, view, "to-bench", "docs/bench.md", SITE_BLOB "docs/bench.md"),
        },
        2u);

    const cf_node blocking = site_section(
        ctx, view, "What stops this being an application", "blocking",
        (cf_node[]){
            site_p(ctx, view,
                   "One thing, and it is not in the drawing: there is no platform accessibility "
                   "bridge. The page already says what every box is - cf_semantic_visit answers "
                   "one typed row for each box that declared a role, and it is tested for ids "
                   "that hold across frames, whole UTF-8 names, values, selection and states - "
                   "but nothing carries that to Narrator, VoiceOver or AT-SPI, so a person on a "
                   "screen reader still hears nothing. What is left is one OS-side tree walker "
                   "per platform with its own event queue, which needs a desktop a human "
                   "qualifies and therefore a plan before code."),
        },
        1u);

    const cf_node edges = site_section(
        ctx, view, "Rough edges that will bite a user", "rough-edges",
        (cf_node[]){
            site_p(ctx, view,
                   "A checkbox says on and off in tone alone, with no tick and no mark a reader "
                   "who cannot tell two greys apart could read. A field's own walk of its value "
                   "keeps a fixed count of rows, so a caret cannot be pointed past them. Undo "
                   "holds whole images of the buffer - sixteen inside four KiB - so a long value "
                   "walks back through fewer steps. A state block that grows hands back a new "
                   "pointer, and a host that cached the old one is the hazard the API warns "
                   "about. A caret is a solid bar that does not blink, because blinking wants a "
                   "frame every half second and the idle frame is the number the bench rig "
                   "prints. Double-click selects no word and triple-click no line. Image loading "
                   "is BMP. A line is as tall as its first font says, so a fallback glyph taller "
                   "than the latin face is cut by a row the layout swears fits. A box inside a "
                   "row that was squeezed narrower keeps the height it measured at the wider "
                   "width, because measuring a whole subtree twice costs the layout more than "
                   "the answer is worth; a page's own text is measured again and does not "
                   "overlap, and the wrapper case waits for a measure cache."),
            site_aside(ctx, view,
                       "Six of these are things no headless tier can see: which cursor shape "
                       "arrives, whether a keyboard rises, where the platform stands its "
                       "candidate list, what a border covers on the raster, device-loss "
                       "recovery, and a screen reader's account of the page. Each is a window a "
                       "person qualifies, and each is named in the gallery chapter that shows "
                       "it."),
        },
        2u);

    const cf_node text_gap = site_section(
        ctx, view, "Text is the largest known gap", "text",
        (cf_node[]){
            site_p(ctx, view,
                   "None of what is left here is close, and none of it is faked by a field that "
                   "pretends to take it: the style struct has no slot that would be ignored. "
                   "There is no right-to-left or bidirectional layout - cf_style.direction is "
                   "the flexbox axis, not the text's. There is no shaping for Arabic, Devanagari "
                   "or Thai, where one codepoint is not one glyph. There is no justification, no "
                   "ligature, no letter-spacing, no line-height as a style and no variable "
                   "fonts. Grapheme boundaries are a subset of UAX #29: the editor steps and "
                   "deletes whole characters, but a Hangul syllable spelled with separate jamo "
                   "still comes apart in more than one step. Wrapping does not use those "
                   "boundaries, so a run too long for its box can break at a scalar and leave a "
                   "mark on the row above its letter. The word key names a run by its leading "
                   "byte, so anything above ASCII is neither blank nor letter. Fonts come from "
                   "disk, not memory, and a stack is tried in order rather than chosen per "
                   "script."),
        },
        1u);

    const cf_node ways_out[] = {
        site_link(ctx, view, "to-corpus", "The ported corpus",
                  SITE_BLOB "tests/conformance/yoga_cases.c"),
        site_link(ctx, view, "to-semantic", "cf_semantic_visit", SITE_BLOB "include/cf/node.h"),
    };

    const cf_node blocks[] = {
        conformance,
        blocking,
        text_gap,
        edges,
        speed,
        rounding,
        site_strip(ctx, ways_out, SITE_COUNT(ways_out)),
    };

    return site_page(ctx, view, SITE_GROUP_PROJECT, "Status", "status",
                     "What four headless tiers prove, what they do not, and the one gap that "
                     "stops this being an application for somebody who cannot see the screen.",
                     blocks, SITE_COUNT(blocks));
}

cf_node site_page_maintenance(cf_ctx *ctx, const site_view *view) {
    const cf_node gate_table = site_section(
        ctx, view, "The gates, and what each one refuses", "gates",
        (cf_node[]){
            site_p(ctx, view,
                   "Everything below runs on every push and everything below is runnable on "
                   "your own machine before the pull request. A gate that cannot be run locally "
                   "is a gate that will be argued with. Every one of them has been broken on "
                   "purpose and watched fail once, because a gate nobody has seen fail is a gate "
                   "nobody can trust - and each message is written to say what to do next."),
            site_pairs(ctx, view, gates, gate_runs, SITE_COUNT(gates), TERM_WIDTH),
        },
        2u);

    const cf_node argued = site_section(
        ctx, view, "Two gates worth arguing for", "why-gates",
        (cf_node[]){
            site_p(ctx, view,
                   "Documentation drift. This repository shipped a README naming a count the "
                   "header disagreed with, twice, in two files. A document that drifts is worse "
                   "than a missing one, because it is read as fact by the person it misleads - so "
                   "the counts are not written down a second time, and where a sentence has to "
                   "state one, tools/check_docs.py reads the header and refuses the sentence."),
            site_p(ctx, view,
                   "Style discipline on this site. tokens.h is the only file allowed to name a "
                   "tone, a length or a radius, and a copied hex is the most likely edit a "
                   "well-meaning contributor makes. Once one is in, the rule is a suggestion."),
        },
        2u);

    const cf_node triage = site_section(
        ctx, view, "Triage", "triage",
        (cf_node[]){
            site_p(ctx, view,
                   "A report is worth the maintainer's time in proportion to how reproducible it "
                   "is, so the rules turn a report into something reproducible rather than making "
                   "it fast. A headless failure gets a regression test before a fix: reproduce it "
                   "in tests/unit/ against the recorder or the golden tier, watch the new test "
                   "fail, and only then change the library. A fix written against a bug nobody "
                   "can re-fail gets reverted by the next refactor."),
            site_p(ctx, view,
                   "A rendering complaint needs a named device and a screenshot in the issue - "
                   "not in the repository, because a committed binary is forever and the evidence "
                   "is worth one conversation. Fix against the golden command stream. A layout "
                   "disagreement with another engine is a conformance question: check the corpus "
                   "first, and a difference this page already records is documented behaviour "
                   "whose fix is the documentation. An API that is awkward to call is a design "
                   "conversation rather than a patch."),
            site_pairs(ctx, view, labels, label_meanings, SITE_COUNT(labels), TERM_WIDTH),
        },
        3u);

    const cf_node authority = site_section(
        ctx, view, "Who may publish", "authority",
        (cf_node[]){
            site_p(ctx, view,
                   "A tag is cut by exactly one person: the maintainer named in the repository. "
                   "Not because the mechanics are dangerous - git tag and git push are two "
                   "commands - but because a tag makes a promise on behalf of everyone who uses "
                   "the library, and two people who can cut one are two people who can disagree "
                   "about what it promises. Nothing gets pushed from inside a feature branch's "
                   "work: the branch is reviewed, rebased, merged with --ff-only, and the tag "
                   "lands on main afterwards."),
        },
        1u);

    const cf_node security = site_section(
        ctx, view, "Reporting a problem privately", "security",
        (cf_node[]){
            site_p(ctx, view,
                   "A security problem is not filed as an issue. GitHub's Report a vulnerability "
                   "form, on the repository's Security tab, reaches the maintainer without "
                   "telling anyone else. Ask for the affected version and the platform, and "
                   "expect an answer within a week. No embargo is promised and none is refused: "
                   "the maintainer agrees one with the reporter. The fix ships as an ordinary "
                   "release with an ordinary number - a fix that adds a symbol is a MINOR, one "
                   "that only changes behaviour is a PATCH, one that has to break a caller is a "
                   "MAJOR - because a reporter deserves a fast answer and adopters deserve an "
                   "honest version."),
        },
        1u);

    const cf_node deps = site_section(
        ctx, view, "Dependencies", "dependencies",
        (cf_node[]){
            site_p(ctx, view,
                   "A dependency is added when it removes more code than it imports. Not when it "
                   "is popular and not when it saves an afternoon: the arithmetic includes the "
                   "years of carrying it, the pins that go stale, the toolchain matrix it drags "
                   "in and the license. That bar is why the tree has two - SDL3 for the window, "
                   "SDL3_ttf for the faces. Layout is not a dependency because the conformance "
                   "corpus tests against the reference implementation rather than linking it, and "
                   "the amalgamated header exists so a caller can take one file instead of a "
                   "build system."),
            site_aside(ctx, view,
                       ".github/workflows/deps.yml reports the gap between a pin and what "
                       "upstream published, weekly, and is never allowed to fail: a scheduled job "
                       "that goes red at three in the morning teaches nobody anything except to "
                       "disable it."),
        },
        2u);

    const cf_node not_here = site_section(
        ctx, view, "What is deliberately not here", "not-here",
        (cf_node[]){
            site_p(ctx, view,
                   "No CHANGELOG file, because the tags and the commit messages between them are "
                   "the source and a committed rendering of them is committed build output. No "
                   "CONTRIBUTING file, because this page and the CI that enforces it are the "
                   "rules. No SECURITY file, because the paragraph above is the whole policy and "
                   "a file is one more thing to keep from drifting. No roadmap file, because a "
                   "wish list needs a different owner than the person who has to answer issues "
                   "about it."),
            site_note(ctx, view,
                      "Where a rule has a gate beside it, the gate is the rule and this page is "
                      "the commentary. Where it does not, it is judgement, and a pull request is "
                      "where it gets argued."),
        },
        2u);

    const cf_node blocks[] = {
        gate_table, argued, triage, authority, security, deps, not_here,
    };

    return site_page(ctx, view, SITE_GROUP_PROJECT, "Maintenance", "maintenance",
                     "Twelve commands that answer on every push, how a report becomes work, and "
                     "who is allowed to make a promise on everyone's behalf.",
                     blocks, SITE_COUNT(blocks));
}
