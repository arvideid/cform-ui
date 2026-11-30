/*
 * How the project ships: what a version number promises, what CI answers before a tag
 * becomes an archive, and what the archive holds.
 *
 * The numbers are the part worth being careful about. A version and an ABI live in
 * headers, so this page builds its own panel out of the macros rather than typing them
 * again: a figure written in two files is a figure that can be one release out of step,
 * and this page's subject is that it cannot.
 */
#include "pages.h"

/* Included for the macros the panel below is spelled out of. */
#include "cf/backend.h"
#include "cf/version.h"

/* Expand before quoting: `#x` on a macro name prints the name, not the number. */
#define CF_SITE_QUOTE(x) CF_SITE_QUOTE_EXPANDED(x)
#define CF_SITE_QUOTE_EXPANDED(x) #x

static const char *const numbers[] = {
    "/* include/cf/version.h - written once, read by everything else */",
    "#define CF_VERSION_MAJOR " CF_SITE_QUOTE(CF_VERSION_MAJOR),
    "#define CF_VERSION_MINOR " CF_SITE_QUOTE(CF_VERSION_MINOR),
    "#define CF_VERSION_PATCH " CF_SITE_QUOTE(CF_VERSION_PATCH),
    "#define CF_VERSION_STRING \"" CF_VERSION_STRING "\"",
    "",
    "/* include/cf/backend.h - the number a driver and a build agree on */",
    "#define CF_BACKEND_ABI_VERSION " CF_SITE_QUOTE(CF_BACKEND_ABI_VERSION),
};

/* The bump, what it says about your source, and what you owe. */
static const char *const bumps[] = {"MAJOR", "MINOR", "PATCH"};
static const char *const bump_promises[] = {
    "Your source needs editing, and the notes name every edit. A symbol goes away or is renamed, "
    "a signature or a field order changes, an enum member's number moves, or a default changes in "
    "a way a page cannot override. Only a person cuts one.",
    "Nothing was taken away, only appended: new functions, new optional cf_backend slots at the "
    "tail of the struct, new enum members at the end of their enum. Code written against the "
    "release before compiles and runs unchanged against the one after - and unchanged is the "
    "whole contract.",
    ("Fixes only. No new public symbol, and no change a person would notice in a screenshot. A "
     "fix that would change what a screen looks like is a MINOR or it waits."),
};

/* Every gate, and the sentence it refuses. */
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
    "written down.",
    "python3 tools/check_docs.py: a sentence names a slot count or an ABI number the header "
    "disagrees with, a link lands nowhere, a header is named by no page, a route is spelled "
    "differently in its two homes, or a page states a value tokens.h was meant to own.",
    "cmake --preset dev, cmake --build --preset dev, ctest --preset dev: anything, including a "
    "page of this site that renders no heading.",
    "The sanitize job runs ASan and UBSan over the whole suite: a frame that wrote outside the "
    "arena it was handed.",
    "The package job installs the tree into a prefix and builds an outside program against it: a "
    "build that works here but does not answer find_package from a prefix it was never "
    "configured with.",
    "./build/dev/bin/yoga_cases: a layout answer moved away from the reference implementation, or "
    "a category fell under its floor.",
    "The build job archives bench-<os>-<type>.log. Never red: a number that got worse is a "
    "judgement, and one that got better by an implausible margin is usually a measurement that "
    "stopped measuring.",
    "python3 tools/check_reachability.py prints what it finds and exits zero today. It becomes a "
    "gate one release after it lands.",
};

/* The steps a release takes, in order. */
static const char *const steps[] = {
    "1  cut a branch off a green main:  git switch -c chore/release-0.2.0",
    "2  state the number in include/cf/version.h - the three macros and the string, in",
    "   one commit. Nothing else carries the version, so a commit that edits two of",
    "   the three has found a bug rather than a step.",
    "3  refresh the records: build, test and install the release configuration, then",
    "   python3 tools/api_surface.py -o tests/api/0.2.0.txt and commit what it printed.",
    "4  open the pull request and let the gates answer. The API-surface comparison is",
    "   the interesting step: it says whether the number in step 2 is the number the",
    "   diff earns. Merge by rebase.",
    "5  tag main:  git tag -a v0.2.0 -m \"cform-ui 0.2.0\" && git push origin v0.2.0.",
    "   Annotated, and on main - a tag on an unmerged commit makes a release nobody can",
    "   build from the repository's own history.",
    "6  watch the workflow, then check what it published: the archives, the amalgamated",
    "   header, the notes, this site. Delete the branch - a release branch that survives",
    "   becomes somewhere fixes go instead of main.",
};

static const char *const artefacts[] = {
    "cform-ui-<ver>-<os>.tar.gz", "cf_layout-<ver>.h", "site.html, gallery.html", "releases.json",
    "the source tarball",
};

static const char *const artefact_means[] = {
    "cmake --install of a Release build on Linux, Windows and macOS: the library as an installed "
    "package, for find_package or pkg-config.",
    "cf_amalgamate: one header, no include path, no archive - the layout engine as a file.",
    "the web preset, one Emscripten compile: this site and the live playground.",
    "tools/release_notes.py over every tag: the list of releases the site publishes, and anything "
    "outside the repository that wants the same data.",
    "GitHub's own /archive/<tag>.tar.gz, for anyone building from source.",
};

cf_node site_page_releases(cf_ctx *ctx, const site_view *view) {
    const cf_node numbers_section = site_section(
        ctx, view, "Two numbers move", "two-numbers",
        (cf_node[]){
            site_p(ctx, view,
                   "One is the version of the C API: written once in include/cf/version.h and "
                   "read from there by CMake, by the package files and by cf_version_string(). "
                   "The other is the backend ABI in include/cf/backend.h - the number a driver "
                   "and a build agree on before either touches a screen. If you call the library "
                   "you care about the first. If you write a backend you care about both."),
            site_panel(ctx, view, numbers, SITE_COUNT(numbers)),
            site_p(ctx, view,
                   "The ABI moves when the cf_backend struct moves or the command and event "
                   "layouts move. It does not move when a function is added to cf_widget.h, and "
                   "it is not a re-encoding of the library version. A driver states the number it "
                   "was built against and cf_app_run refuses the pair before frame one when "
                   "either disagrees - no version table, no negotiation, no partially working "
                   "driver."),
        },
        3u);

    const cf_node promise = site_section(
        ctx, view, "What a version promises", "promise",
        (cf_node[]){
            site_p(ctx, view,
                   "cform-ui ships as source and static archives, so the promise is about your "
                   "source and your rebuild: within one MAJOR, code that compiled and ran "
                   "against one release compiles and runs the same way against a later MINOR or "
                   "PATCH, with nothing for you to edit."),
            site_pairs(ctx, view, bumps, bump_promises, SITE_COUNT(bumps), TERM_WIDTH),
            site_note(ctx, view,
                      "That is deliberately not a claim that an archive built by one compiler "
                      "links against headers installed by another. Static archives carry a "
                      "compiler's and a C runtime's assumptions, and a library that promised "
                      "otherwise would be promising something no toolchain keeps."),
        },
        3u);

    const cf_node before = site_section(
        ctx, view, "Until 1.0, the MINOR is where breaks live", "pre-one",
        (cf_node[]){
            site_p(ctx, view,
                   "While the major is zero, 0.2.0 to 0.3.0 may remove or rename something and "
                   "0.2.0 to 0.2.1 may not. That is not a licence to break casually: every break "
                   "goes in the notes with the call-site edit that migrates it, and the installed "
                   "package answers find_package with SameMinorVersion so an install of 0.2 never "
                   "claims to satisfy a request for 0.9. 1.0 is a list rather than a date - the "
                   "API holding for a full MINOR without a break someone found by building real "
                   "software on it, a published conformance floor, and an honest-limits list "
                   "short enough to read."),
        },
        1u);

    const cf_node gate_table = site_section(
        ctx, view, "What CI answers on the way", "gates",
        (cf_node[]){
            site_p(ctx, view,
                   "Every one of these runs on every push and every one runs on your machine "
                   "before the pull request. A gate nobody can run locally is a gate that gets "
                   "argued with, and every message is written to say what to do next."),
            site_pairs(ctx, view, gates, gate_runs, SITE_COUNT(gates), TERM_WIDTH),
        },
        2u);

    const cf_node procedure = site_section(
        ctx, view, "From a tag to an archive", "procedure",
        (cf_node[]){
            site_p(ctx, view,
                   "Two things make this short. The version lives in one header, so there is no "
                   "list of places to edit it; and the commits are Conventional, so the notes "
                   "write themselves from the log rather than from someone's memory of the "
                   "sprint."),
            site_panel(ctx, view, steps, SITE_COUNT(steps)),
            site_pairs(ctx, view, artefacts, artefact_means, SITE_COUNT(artefacts), TERM_WIDTH),
            site_aside(ctx, view,
                       "A published tag is never deleted or moved: a ref that changes under a "
                       "fetch is a supply chain break. A bad release is superseded by the next "
                       "one and marked on its release page."),
        },
        4u);

    const cf_node blocks[] = {
        numbers_section,
        promise,
        before,
        gate_table,
        procedure,
        site_strip(
            ctx,
            (cf_node[]){site_link(ctx, view, "to-release", "The releases", SITE_RELEASES),
                        site_link(ctx, view, "to-workflow", ".github/workflows/", SITE_REPO)},
            2u),
    };

    return site_page(ctx, view, "Releases", "releases",
                     "What a version number promises you and your compiler, the checks that "
                     "refuse a bump a diff has not earned, and what a tag turns into.",
                     blocks, SITE_COUNT(blocks));
}
