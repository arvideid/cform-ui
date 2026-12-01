/*
 * Getting a version of this library and knowing what its number promises.
 *
 * The version is read out of the headers rather than typed again: a number written in two
 * files is a number that can be one release out of step, and this page's subject is that it
 * cannot be. What the page leaves out is how a release is made - the steps, the checks and
 * the artefacts a deploy pushes - because that is a contributor's job and the workflow file
 * states it where it runs.
 */
#include "pages.h"

/* Included for the macros the panel below is spelled out of. */
#include "cf/backend.h"
#include "cf/version.h"

/* Expand before quoting: `#x` on a macro name prints the name, not the number. */
#define CF_SITE_QUOTE(x) CF_SITE_QUOTE_EXPANDED(x)
#define CF_SITE_QUOTE_EXPANDED(x) #x

static const char *const numbers[] = {
    "/* the version of the library, as the build was made from it */",
    "#define CF_VERSION_STRING \"" CF_VERSION_STRING "\"",
    "",
    "/* the number a window driver and a library build agree on */",
    /* Parenthesised: a stringified macro is a literal arriving from scratch space, and
     * a bare concatenation of two of them is what the compiler warns about. */
    ("#define CF_BACKEND_ABI_VERSION " CF_SITE_QUOTE(CF_BACKEND_ABI_VERSION)),
    "",
    "const char *cf_version_string(void);   /* the first, at run time */",
};

/* The bump, what it says about your source, and what you owe. */
static const char *const bumps[] = {"MAJOR", "MINOR", "PATCH"};
static const char *const bump_promises[] = {
    "Your source needs an edit, and the release notes name every one: a symbol goes away or is "
    "renamed, a signature or a field order changes, or a default changes in a way a page cannot "
    "override.",
    "Nothing was taken away, only added: new functions, new enum values at the end of their enum, "
    "new optional backend slots at the end of the struct. Code written against the release before "
    "compiles and runs unchanged against the one after - and unchanged is the whole promise.",
    ("Fixes only. No new public name, and nothing a person would notice in a screenshot. A fix "
     "that would change what a screen looks like is a MINOR or it waits."),
};

/* What you download, in the order a caller reaches for it. */
static const char *const artefacts[] = {
    "cform-ui-<ver>-<os>.tar.gz",
    "cf_layout-<ver>.h",
    "site.html, gallery.html",
    "the source tarball",
};
static const char *const artefact_means[] = {
    "the library installed into a prefix, per platform: the headers, the static archives, and the "
    "files find_package and pkg-config read. Unpack it, point CMake at it, link.",
    "the layout engine as one header - no include path, no archive, no widgets - for a program "
    "that only wants boxes measured.",
    "this site and the demo page compiled to WebAssembly, each one file, so a double-click opens "
    "it in a tab.",
    "what GitHub packs from the tag, for anyone building from source with their own settings.",
};

cf_node site_page_releases(cf_ctx *ctx, const site_view *view) {
    const cf_node numbers_section = site_section(
        ctx, view, "Two numbers, and you need one", "two-numbers",
        (cf_node[]){
            site_p(ctx, view,
                   "The version is the number in the release's name, the one this site's top bar "
                   "prints and cf_version_string() answers at run time. It is the number that "
                   "decides whether your program keeps compiling."),
            site_panel(ctx, view, numbers, SITE_COUNT(numbers)),
            site_p(ctx, view,
                   "The other one belongs to the seam between the library and whatever opens a "
                   "window. It only concerns you if you write that part yourself, and it moves on "
                   "its own schedule: adding a function to the library does not move it. A program "
                   "that starts with a driver built against a different number is refused before "
                   "the first frame rather than left to half work."),
        },
        3u);

    const cf_node promise = site_section(
        ctx, view, "What a bump means for your code", "promise",
        (cf_node[]){
            site_p(ctx, view,
                   "This library ships as source and static archives, so the promise is about your "
                   "source and your rebuild rather than about a binary you download and drop in: "
                   "within one major, a program that compiled and ran against one release compiles "
                   "and runs the same way against a later one, with nothing for you to edit."),
            site_pairs(ctx, view, SITE_FACE_MONO, bumps, bump_promises, SITE_COUNT(bumps),
                       TERM_WIDTH),
            site_note(
                ctx, view,
                "That is deliberately not a claim that an archive built by one compiler links "
                "into a program built by another. A static archive carries a compiler's and a "
                "C runtime's assumptions, and a library that promised otherwise would be "
                "promising something no toolchain keeps."),
        },
        3u);

    const cf_node before = site_section(
        ctx, view, "Until 1.0", "pre-one",
        (cf_node[]){
            site_p(ctx, view,
                   "While the major is zero, a minor bump - 0.2 to 0.3 - may rename or "
                   "remove something, and a patch bump may not. Every break ships with "
                   "the edit your call-site needs, listed in the notes for that "
                   "release, and the installed package answers find_package in such a "
                   "way that an install of 0.2 never claims to satisfy a request for "
                   "0.9."),
            site_aside(ctx, view,
                       "So: pin the version you build on, and read the notes when you "
                       "move it. 1.0 is a list rather than a date - the API holding "
                       "still for a full minor release while someone builds real "
                       "software on it."),
        },
        2u);

    const cf_node carrying =
        site_section(ctx, view, "What a release carries", "artefacts",
                     (cf_node[]){
                         site_pairs(ctx, view, SITE_FACE_MONO, artefacts, artefact_means,
                                    SITE_COUNT(artefacts), TERM_WIDTH),
                     },
                     1u);

    const cf_node blocks[] = {
        numbers_section,
        promise,
        before,
        carrying,
        site_strip(
            ctx,
            (cf_node[]){
                site_link(ctx, view, "to-release", "Every version, with its notes", SITE_RELEASES),
                site_link(ctx, view, "to-download", "Downloads on GitHub", SITE_REPO "/releases")},
            2u),
    };

    return site_page(ctx, view, "Releases", "releases",
                     "Where to get a version, what its number promises your source, and what the "
                     "archive holds.",
                     blocks, SITE_COUNT(blocks));
}
