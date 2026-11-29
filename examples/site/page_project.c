/*
 * The three pages about the project rather than the library.
 *
 * Each carries its own policy in its own words, because the repository holds no
 * copy of this prose to point at: the site is where a versioning promise, a
 * release procedure and a set of principles are written down. What a page states
 * is the rule; what a script enforces of it is named beside it, and the file that
 * enforces it is linked rather than paraphrased.
 *
 * The numbers are the part worth being careful about. A version, an ABI and a
 * conformance score all live in headers and in generated baselines, so a page
 * that quotes one is a page `tools/check_docs.py` reads and refuses when the
 * header disagrees.
 */
#include "pages.h"

/* The two headers whose numbers the versioning page quotes, included for the
 * macros rather than for a declaration: the panel below is built out of them. */
#include "cf/backend.h"
#include "cf/version.h"

/* The bump, what it says, and what a caller owes. */
static const char *const bumps[] = {"MAJOR", "MINOR", "PATCH"};
static const char *const bump_promises[] = {
    "Your source will need editing, and the release notes name every edit. It happens when a "
    "public symbol is removed or renamed, when a signature or a struct's field order changes, "
    "when an enum member's number changes, when the meaning of a command in the paint stream "
    "changes, or when a default in cf_theme_default() changes in a way a page cannot override. "
    "The first three are mechanical and CI reads them off a header diff; the last two are "
    "judgement, which is why a MAJOR is cut by a person.",
    "Nothing was taken away. Only appends: new functions, new optional cf_backend slots at the "
    "tail of the struct, new enum members at the end of their enum, new fields on a struct a "
    "caller reads. Code written against 0.2.0 compiles and runs unchanged against 0.3.0, and "
    "the word unchanged is the whole contract.",
    /* One element, held in parentheses: a compiler reading a wrapped literal whose second
     * half opens a new sentence suspects a comma lost between two array entries. */
    ("Fixes only. No new public symbol and no change in behaviour a person would notice in a "
     "screenshot. If a fix would change what a screen looks like, it is a MINOR or it waits."),
};

/* The version, as the header states it.
 *
 * Spelled out of the macros rather than typed out again: a number written in two
 * files is a number that can be one release out of step, and this page's subject
 * is that it cannot. The argument is expanded before it is quoted, which is what
 * the second name is for. */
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

static const char *const enforced[] = {
    "One version, one place",      "The surface only appended",  "Enum numbers frozen",
    "A moved ABI is written down", "The package keeps its word",
};

static const char *const enforced_by[] = {
    "cmake -P cmake/cform_version.cmake --check refuses a CMakeLists.txt holding a literal "
    "version, or a CF_VERSION_STRING that disagrees with the macros beside it.",
    "python3 tools/check_api.py refuses a removal, a rename or a signature change that the "
    "version in include/cf/version.h does not cover, against the newest committed baseline in "
    "tests/api/ the stated version does not exceed.",
    "The same script refuses a member whose number moved, at any bump level, because the number "
    "is the ABI: no version bump buys a renumbering back.",
    "The same script refuses CF_BACKEND_ABI_VERSION changing while the page about writing a "
    "backend names nothing about what the number added.",
    "The package job refuses an installed package that answers a version request it should have "
    "refused - which is why the config uses SameMinorVersion while the major is zero.",
};

/* The six steps, in the order a release takes them. */
static const char *const steps[] = {
    "1  cut a branch off a green main:  git switch -c chore/release-0.2.0",
    "2  state the number in include/cf/version.h - the three macros and the string, in",
    "   one commit. Nothing else carries the version, so a commit that edits two of",
    "   the three has found a bug rather than a step.",
    "3  refresh the records: build and test the release configuration, install it, then",
    "   python3 tools/api_surface.py -o tests/api/0.2.0.txt and re-record the",
    "   numbers with the commit they were taken at.",
    "4  open the pull request and let the gates answer. The API-surface comparison is",
    "   the interesting step: it says whether the number in step 2 is the number the",
    "   diff earns. Merge by rebase.",
    "5  tag main:  git tag -a v0.2.0 -m \"cform-ui 0.2.0\" && git push origin v0.2.0.",
    "   Annotated, and on main - a tag on an unmerged commit makes a release nobody can",
    "   build from the repository's own history.",
    "6  watch the workflow, then check what it published: the three archives, the",
    "   amalgamated header, the notes, the site at its Pages address. Delete the branch -",
    "   a release branch that survives becomes somewhere fixes go instead of main.",
};

static const char *const artefacts[] = {
    "cform-ui-<ver>-<os>.tar.gz", "cf_layout-<ver>.h", "site.html, gallery.html", "releases.json",
    "the source tarball",
};

static const char *const artefact_means[] = {
    "cmake --install of a Release build on Linux, Windows and macOS: a project that takes the "
    "library as an installed package through find_package or pkg-config.",
    "cf_amalgamate: one header, no include path, no archive - the layout engine as a file.",
    "the web preset, one Emscripten compile: this site and the live playground.",
    "tools/release_notes.py over every tag: the list of releases the site publishes, and "
    "anything outside the repository that wants the same data.",
    "GitHub's own /archive/<tag>.tar.gz, for anyone building from source. Not rebuilt here, "
    "because a second tarball would differ only in what it chose to leave out.",
};

/* The same commands the workflow runs, from a checkout, before anyone tags. */
static const char *const dry_run[] = {
    "cmake -DCFORM_EXPECTED_VERSION=0.2.0 -P cmake/cform_version.cmake --check",
    "python3 tools/check_api.py --baseline tests/api/0.1.0.txt",
    "python3 tools/release_notes.py --tag v0.2.0 --range origin/main.. \\",
    "    --notes /tmp/release.md --index /tmp/releases.json",
    "cmake --build --preset web --target cf_amalgamate",
};

/* Every rule that has a machine behind it, and the machine. */
static const char *const checked_by[] = {
    "layer graph, allocation, sentinel comments      tools/check_includes.py",
    "every public name reachable                     tools/check_reachability.py",
    "API diff matches the version                    tools/check_api.py",
    "the version is one number in three places       cmake/cform_version.cmake --check",
    "the prose agrees with the headers               tools/check_docs.py",
    "the site carries no borrowed colour             tools/check_docs.py, over examples/site/",
    "a page renders at every width                   tests/unit/site_headless.c",
    "the gallery still draws what it drew            tests/golden/, tests/unit/gallery_headless.c",
    "a host with its own loop gets the same stream   tests/unit/host_loop.c",
    "flexbox is right, not approximately right       tests/conformance/yoga_cases.c",
};

/* The ten rules, in the order the code meets them. */
static const char *const rules[] = {
    "The layer graph is a link graph",        "Describe the frame, do not manage it",
    "No markup language, no stylesheet",      "A frame that saw nothing moves costs nothing",
    "Points above the backend, pixels below", "Allocation lives in one layer",
    "Lean, and comments that say why",        "Every public name has a caller",
    "A break is a decision, not an accident", "The tests are the specification",
};

static const char *const rule_buys[] = {
    "Each layer is its own CMake target and may link only what its row allows, so cf_layout "
    "compiles and passes conformance with nothing else linked. Checked by "
    "tools/check_includes.py, which reads the half a compiler cannot: a public header may not "
    "include a layer its target does not link.",
    "build returns a value, keeps nothing and is thrown away at the end of the frame. Identity "
    "is a name rather than an address, so a click count and the keyboard's place survive a "
    "rebuild. Checked by tests/unit/node_rebuild.c, which drives random declarations through "
    "one context.",
    "There is no parser, no template syntax, no selector engine, no cascade and no code "
    "generation step. A screen is a C function and a rule block is a struct, which is what "
    "makes the whole thing readable without a reference for the language you would have to "
    "learn first.",
    "The idle test lives in cf_app_run rather than in the pipeline: unchanged description and "
    "no event means the pipeline is not called at all. Checked by tests/unit/app_run.c and by "
    "the bench rig, which reports the idle case beside the animated one.",
    "Every length a caller writes and every rectangle a test asserts is a logical point; the "
    "backend is handed points plus a scale. Checked by the golden tier, whose stored streams are "
    "point-valued and therefore identical on a 1x and a 2x display.",
    "Nothing outside src/base calls malloc, calloc, realloc or free. A frame takes bytes from "
    "the arena and forgets them at the end of the frame. Checked by tools/check_includes.py, "
    "with one named exception: bytes the platform allocated and documents itself as freeing.",
    "No templates, no reflection, no generated code, no dependency inside the engine. Each "
    "layer is small enough to finish reading in one sitting. Checked by review, which is the "
    "honest answer, plus the two gates above that stop growth becoming structure.",
    "A symbol the shipped code never calls is an interface nobody has tested. Checked by "
    "tools/check_reachability.py, which reports for one release before it turns red.",
    "Enum values are appended or nothing changes; the backend struct grows at its tail or the "
    "ABI number moves; a removal waits for a MAJOR. Checked by tools/api_surface.py and "
    "tools/check_api.py, which name the smallest bump a diff could ship under.",
    "The engine is testable without a window, so the interesting behaviour is checked by running "
    "it rather than by looking: unit cases, the Yoga corpus, golden command streams and the bench "
    "rigs, all four on every push, on three operating systems.",
};

cf_node site_page_versioning(cf_ctx *ctx, const site_view *view) {
    const cf_node two_numbers = site_section(
        ctx, view, "Two numbers move", "two-numbers",
        (cf_node[]){
            site_p(ctx, view,
                   "One is the version of the C API, written once in include/cf/version.h and "
                   "read from there by CMake, by the package files and by cf_version_string(). "
                   "The other is the backend ABI version, in include/cf/backend.h: the number a "
                   "device driver and a build of the library agree on before either touches a "
                   "screen. A caller of the library cares about the first. Whoever writes a "
                   "backend cares about both."),
            site_panel(ctx, view, numbers, SITE_COUNT(numbers)),
        },
        2u);

    const cf_node promise = site_section(
        ctx, view, "What is promised", "promise",
        (cf_node[]){
            site_p(ctx, view,
                   "cform-ui ships as source and static archives. You compile it into your "
                   "program, so the promise a version makes is about your source and your "
                   "rebuild: within one MAJOR, code that compiled and ran against one release "
                   "compiles and runs the same way against a later MINOR or PATCH of the same "
                   "MAJOR, with nothing for you to edit."),
            site_note(ctx, view,
                      "That is deliberately not a claim that libcf_app.a built by one compiler "
                      "links against headers installed by another. Static archives carry a "
                      "compiler's and a C runtime's assumptions, and a library that promised "
                      "otherwise would be promising something no toolchain keeps. If you "
                      "distribute prebuilt binaries of your own, you rebuild them against the "
                      "version you ship, the same way this project rebuilds its own."),
            site_p(ctx, view,
                   "The promise is checkable at all because there is nothing to hold: everything "
                   "above the backend speaks logical points, every type a caller can name is "
                   "either a plain struct or an opaque handle, and there is no hidden state, no "
                   "constructor that runs before main and no allocation crossing a CRT "
                   "boundary."),
        },
        3u);

    const cf_node levels =
        site_section(ctx, view, "What each bump says", "bumps",
                     (cf_node[]){
                         site_pairs(ctx, view, bumps, bump_promises, SITE_COUNT(bumps), TERM_WIDTH),
                     },
                     1u);

    const cf_node before = site_section(
        ctx, view, "Before 1.0", "pre-one",
        (cf_node[]){
            site_p(ctx, view,
                   "While the major number is zero, a MINOR bump is where a break is allowed to "
                   "live: 0.2.0 to 0.3.0 may remove, rename or reorder something, and 0.2.0 to "
                   "0.2.1 may not. That is not a licence to break casually. Every break goes in "
                   "the release notes with the call-site edit that migrates it, and the page "
                   "about releases is the checklist that makes sure the notes get written. It is "
                   "also why the installed package answers find_package with SameMinorVersion "
                   "while the major is zero: an install of 0.2 must not answer a request that "
                   "asked for 0.9."),
        },
        1u);

    const cf_node axis = site_section(
        ctx, view, "The backend ABI is a second axis", "second-axis",
        (cf_node[]){
            site_p(ctx, view,
                   "CF_BACKEND_ABI_VERSION is 12. It moves when the cf_backend struct moves or "
                   "the command and event layouts move - the things a compiled driver and the "
                   "engine must agree on byte for byte. It does not move when a function is "
                   "added to cf_widget.h, and it is not a re-encoding of the library version."),
            site_p(ctx, view,
                   "A backend is not asked to be compatible with a range of library versions. It "
                   "states the number it was built against and the size of its struct, and "
                   "cf_app_run refuses the pair before frame one when either disagrees. That "
                   "check is the whole compatibility policy at the backend boundary: no version "
                   "table, no negotiation, no partially working driver. A driver built against a "
                   "number this library no longer accepts is a rebuild, and it fails loudly "
                   "rather than drawing the wrong thing."),
            site_aside(ctx, view,
                       "The table of what each number added lives on the page about writing a "
                       "backend, which is also where the eleven slots and their ownership rules "
                       "are stated."),
        },
        3u);

    const cf_node deprecation = site_section(
        ctx, view, "Deprecation", "deprecation",
        (cf_node[]){
            site_p(ctx, view,
                   "CF_DEPRECATED in include/cf/base.h marks a public symbol that is on its way "
                   "out, with a message naming what to call instead. A deprecated symbol stays "
                   "for one full MAJOR: it keeps working, it keeps being tested, and it warns. "
                   "Removal happens at a MAJOR and is listed in that release's notes. Nothing is "
                   "deprecated in 0.2.0."),
            site_aside(ctx, view,
                       "CF_PX carries the mark in spirit rather than in source. CF_PT is the "
                       "spelling that says what the number is, and CF_PX builds the identical "
                       "tagged length so existing source keeps compiling. It gets marked when "
                       "the call sites in this repository are moved over, and removed at 1.0."),
        },
        2u);

    const cf_node ci = site_section(
        ctx, view, "What CI enforces", "ci",
        (cf_node[]){
            site_pairs(ctx, view, enforced, enforced_by, SITE_COUNT(enforced), TERM_WIDTH),
            site_aside(ctx, view,
                       "The baselines in tests/api/ are generated text, reviewed as data the way "
                       "tests/golden/snapshots is. A baseline that was not regenerated for the "
                       "release it names is a gate pointed at the wrong year - which is why the "
                       "file is named for a version rather than for a date."),
        },
        2u);

    const cf_node gate_for_one = site_section(
        ctx, view, "The gate for 1.0", "one-oh",
        (cf_node[]){
            site_p(ctx, view,
                   "1.0 is a list, not a date. The API surface has held for one full MINOR with "
                   "no break found by someone building real software on it. cf_ctx is opaque to "
                   "a caller, so a widget reaches the engine through the functions it is given "
                   "rather than through a struct layout. The backend ABI has held across one "
                   "release without a driver needing a rebuild for a reason the notes could not "
                   "name. A conformance floor is published and CI refuses a release under it, "
                   "per category rather than in aggregate. And the honest-limits list in the "
                   "README has shrunk to things a user can work around rather than things a user "
                   "must route around. Until then the major stays zero, which is the honest way "
                   "to say the MINOR is where the breaking changes still live."),
        },
        1u);

    const cf_node blocks[] = {
        two_numbers, promise, levels, before, axis, deprecation, ci, gate_for_one,
    };

    return site_page(ctx, view, SITE_GROUP_PROJECT, "Versioning", "versioning",
                     "Source and rebuild compatibility inside a major, an ABI number that moves "
                     "on its own axis, and the five checks that refuse a bump the diff has not "
                     "earned.",
                     blocks, SITE_COUNT(blocks));
}

cf_node site_page_releases(cf_ctx *ctx, const site_view *view) {
    const cf_node settings = site_section(
        ctx, view, "Once, in the repository settings", "step-zero",
        (cf_node[]){
            site_p(
                ctx, view,
                "Two settings live outside the files and no workflow can change either: Pages "
                "has to say that Actions builds the site - Settings, Pages, Source, GitHub "
                "Actions - and the github-pages environment has to take the ref the deploy "
                "arrives on. A tag is refused, so the deploy is its own workflow on the default "
                "branch while the release run still builds and checks the bundle from the tagged "
                "tree. A refused deployment leaves no log at all: no steps, one annotation "
                "naming the protection rules. The release run therefore states what the "
                "repository says about Pages from a job the environment cannot refuse."),
        },
        1u);

    const cf_node procedure = site_section(
        ctx, view, "The release", "procedure",
        (cf_node[]){
            site_p(ctx, view,
                   "Two things make this short. The version lives in one header, so there is no "
                   "list of places to edit it; and the commits are Conventional, so the notes "
                   "write themselves from the log rather than from someone's memory of the "
                   "sprint."),
            site_panel(ctx, view, steps, SITE_COUNT(steps)),
            site_aside(ctx, view,
                       "A release branch is not a place to fix a broken build. Green means the "
                       "CI run on main's tip passed, and the branch exists to write down a "
                       "number."),
        },
        3u);

    const cf_node contains = site_section(
        ctx, view, "What a release contains", "artefacts",
        (cf_node[]){
            site_pairs(ctx, view, artefacts, artefact_means, SITE_COUNT(artefacts), TERM_WIDTH),
            site_note(ctx, view,
                      "There are no prebuilt compiler-specific binaries beyond those archives, "
                      "and that is deliberate. A .lib shipped for one MSVC minor is a promise "
                      "about a toolchain this repository does not choose, and static archives "
                      "carry a C runtime's assumptions with them. Shipping binaries would imply a "
                      "stronger promise than the versioning page makes and no toolchain keeps."),
        },
        2u);

    const cf_node record = site_section(
        ctx, view, "What a release does not contain", "no-changelog",
        (cf_node[]){
            site_p(ctx, view,
                   "No CHANGELOG file. The tags and the commit messages between them are the "
                   "record, and a committed rendering of them is build output that rots the "
                   "first time someone amends a message. tools/release_notes.py regenerates the "
                   "body for any tag, at any time, from what the repository already holds - which "
                   "is also what publishes the list of releases this site links to."),
        },
        1u);

    const cf_node windows = site_section(
        ctx, view, "Support windows", "support",
        (cf_node[]){
            site_p(ctx, view,
                   "Pre-1.0 there is one line: main. Fixes land there and go out with the next "
                   "0.MINOR or 0.PATCH. Nothing is backported, because nothing is old enough to "
                   "have anyone on it, and a branch only the maintainer remembers is a branch "
                   "only the maintainer tests. Post-1.0 the latest MAJOR.MINOR gets fixes and the "
                   "previous MINOR stays open until the next one ships. An LTS line opens when a "
                   "named adopter needs one and says what they would run on it, not on a "
                   "calendar."),
        },
        1u);

    const cf_node yank = site_section(
        ctx, view, "A bad release is superseded, not deleted", "yanking",
        (cf_node[]){
            site_p(ctx, view,
                   "A published tag is never deleted or moved. A ref that changes under a git "
                   "fetch is a supply chain break, and an adopter who pinned it deserves to find "
                   "out another way: cut the next release, and mark the bad one on its release "
                   "page with what not to use and which version to take instead. If the break is "
                   "security-relevant the disclosure path is the private one on the maintenance "
                   "page, and the fix still ships as an ordinary release with the version that "
                   "says how much it cost."),
        },
        1u);

    const cf_node pre = site_section(
        ctx, view, "Prereleases", "prereleases",
        (cf_node[]){
            site_p(ctx, view,
                   "A tag with a suffix - v0.3.0-rc1 - publishes a GitHub prerelease and does not "
                   "deploy the site. Everything else is the same run: the gates, the archives, "
                   "the notes. The suffix is what makes an rc not a version anyone depends on, "
                   "and include/cf/version.h still states three plain numbers, so an adopter who "
                   "builds the candidate and one who builds the final get the same "
                   "cf_version_string(). Do not put the suffix in the header: a library reporting "
                   "0.3.0-rc1 and a package saying 0.3.0 are two numbers, and this repository "
                   "keeps one. An rc earns its final tag by passing the checks the release branch "
                   "passed. It is a dress rehearsal, not a channel."),
        },
        1u);

    const cf_node dry = site_section(
        ctx, view, "Trying the pieces before the tag", "dry-run",
        (cf_node[]){
            site_p(ctx, view, "Every step of the workflow is a command that runs from a checkout."),
            site_panel(ctx, view, dry_run, SITE_COUNT(dry_run)),
            site_note(ctx, view,
                      "The --baseline is named there and left out everywhere else. Without it the "
                      "command reads the newest committed surface the header does not exceed, "
                      "which is the last release for ordinary work. In a release branch that has "
                      "already refreshed its own baseline, that answer is the branch measuring "
                      "itself, which proves nothing - so the release job names the tag that "
                      "shipped."),
        },
        3u);

    const cf_node blocks[] = {
        settings, procedure, contains, record, windows, yank, pre, dry,
    };

    return site_page(ctx, view, SITE_GROUP_PROJECT, "Releases", "releases",
                     "A tag is the whole of what a person does. Everything else - archives, "
                     "notes, this site - is a workflow that either passes the gates or refuses to "
                     "publish.",
                     blocks, SITE_COUNT(blocks));
}

cf_node site_page_principles(cf_ctx *ctx, const site_view *view) {
    const cf_node list = site_section(
        ctx, view, "The ten rules", "rules",
        (cf_node[]){
            site_p(ctx, view,
                   "The repository's front page keeps four goals and points here for the rules "
                   "behind them. This is the long form: the rule, what it buys, and the command "
                   "that refuses a change which breaks it. Each rule is written with the failure "
                   "it prevents, because a principle nobody can violate is a preference."),
            site_pairs(ctx, view, rules, rule_buys, SITE_COUNT(rules), TERM_WIDTH),
        },
        2u);

    const cf_node checked = site_section(
        ctx, view, "Where a rule is checked", "checked",
        (cf_node[]){
            site_panel(ctx, view, checked_by, SITE_COUNT(checked_by)),
            site_aside(ctx, view,
                       "Where a rule has no gate, the page says so. A rule kept by review is a "
                       "rule a pull request argues about, and pretending otherwise would be a "
                       "document that reads as more enforceable than the project is."),
        },
        2u);

    const cf_node blocks[] = {list, checked};

    return site_page(ctx, view, SITE_GROUP_PROJECT, "Principles", "principles",
                     "Why the layer graph is a link graph, why a frame is described rather than "
                     "managed, and what each of those choices buys somebody six months from "
                     "now.",
                     blocks, SITE_COUNT(blocks));
}
