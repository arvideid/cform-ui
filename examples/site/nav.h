#ifndef CF_EXAMPLES_SITE_NAV_H
#define CF_EXAMPLES_SITE_NAV_H

/*
 * The site's whole structure, as data.
 *
 * One row per page: the words the row reads, the route that reaches it, the line that
 * says what is in it, the group it belongs under and the function that declares it. The
 * list down the left of every page, the address bar and the headless tier all read this one
 * table, so a page the site holds cannot be missing from the tests and a page that is not in
 * the table cannot be reached at all.
 *
 * The order is the reading order: what the library is, how to put it in a build, then one
 * page per component, each reachable on its own. The pager walks the same line the reader
 * does, so the table is the red thread rather than a catalogue someone files pages into.
 *
 * Included by the driver and by the headless tier only - never by a page, which has no
 * business knowing the pages beside it - so the table is compiled once per program and there
 * is nothing here for a second translation unit to disagree with.
 */

#include <string.h>

#include "pages.h"

/* The page's whole route, and the address-bar text it arrives as. Kept in one
 * place because the shell writes what a press is matched against, and a route
 * spelled twice is two routes. */
#define SITE_PREFIX "/docs/"

/* How long the part of an address naming a section can be and still be copied out whole. The
 * longest slug the pages spell is a dozen-odd characters, so a fragment longer than this names
 * nothing the site holds. */
#define SITE_SLUG_BYTES 64u

/* One page: what the row says, where it lives, what it holds, who declares it, and which
 * heading of the list it sits under. The group comes last because it describes the list
 * rather than the page: a row that states none is a row shown with no heading over it. */
typedef struct site_entry {
    const char *label;
    const char *route;
    const char *description;
    cf_node (*page)(cf_ctx *ctx, const site_view *view);
    const char *group;
} site_entry;

/*
 * The table. Every row is a page rather than a pointer to one, because the list,
 * the keyboard, the pager and the headless tier all want the same thing: the page
 * an address reaches, in the order the document walks it.
 */
static const site_entry site_nav[] = {
    {"Introduction", SITE_PREFIX "introduction",
     "What the library is for, how a frame comes about, and where each header fits.",
     site_page_introduction, "Get started"},
    {"Installation", SITE_PREFIX "installation",
     "Three ways to take cform into a build, and the whole program any one of them runs.",
     site_page_installation, "Get started"},
    {"Button", SITE_PREFIX "button", "A control that does one thing when it is pressed.",
     site_page_button, "Components"},
    {"Label", SITE_PREFIX "label", "One line of text, at one size in one tone.", site_page_label,
     "Components"},
    {"Checkbox", SITE_PREFIX "checkbox",
     "A box that is on or off, with the answer kept in a bit "
     "the build owns.",
     site_page_checkbox, "Components"},
    {"Radio", SITE_PREFIX "radio", "One answer held by a group of options, walked by the arrows.",
     site_page_radio, "Components"},
    {"Slider", SITE_PREFIX "slider", "A number between two ends, kept in a float the build owns.",
     site_page_slider, "Components"},
    {"Progress", SITE_PREFIX "progress",
     "How far a piece of work has got, kept in a float the page moves.", site_page_progress,
     "Components"},
    {"Field", SITE_PREFIX "field", "A box whose bytes a person types, edits and copies.",
     site_page_field, "Components"},
    {"Image", SITE_PREFIX "image",
     "A texture the backend uploaded, drawn into a box the layout "
     "placed.",
     site_page_image, "Components"},
    {"List", SITE_PREFIX "list",
     "A run of rows of one height, with only the visible ones "
     "declared.",
     site_page_list, "Components"},
    {"Scroller", SITE_PREFIX "scroller", "A viewport that walks the boxes it holds.",
     site_page_scroller, "Components"},
};

#define SITE_NAV_COUNT (uint32_t)(sizeof site_nav / sizeof site_nav[0])

/* One row by position, which is what the keyboard walk, the pager and the test
 * sweep all need and what no route has to know. */
static inline const site_entry *site_entry_at(uint32_t index) {
    return index < SITE_NAV_COUNT ? &site_nav[index] : NULL;
}

/*
 * Where a row sits in the table - the position the pager walks to reach the page
 * before this one and the page after it. Every lookup here answers a pointer into
 * the table, so identity is the comparison, and SITE_NAV_COUNT is the answer for a
 * row the table does not hold: one past the end, which no walk can land on.
 */
static inline uint32_t site_index_of(const site_entry *entry) {
    for (uint32_t i = 0u; i < SITE_NAV_COUNT; ++i) {
        if (&site_nav[i] == entry) {
            return i;
        }
    }

    return SITE_NAV_COUNT;
}

/*
 * The row a route names, or NULL for an address this site does not hold. Which page the reader
 * is on is decided up to the `#` that starts a section: a fragment says where in the page to
 * land, not which page the address is for, and a reader who pastes a link with one still gets
 * the page it was cut from.
 */
static inline const site_entry *site_entry_for_route(const char *route) {
    if (route == NULL) {
        return NULL;
    }

    for (uint32_t i = 0u; i < SITE_NAV_COUNT; ++i) {
        const size_t length = strlen(site_nav[i].route);

        if (strncmp(site_nav[i].route, route, length) == 0 &&
            (route[length] == '\0' || route[length] == '#')) {
            return &site_nav[i];
        }
    }

    return NULL;
}

/*
 * The section an address names, copied out in the words it spells it with - a slug is interned
 * by whoever reaches for it, and the address itself belongs to the shell. Answers false for an
 * address with no fragment, an empty one, and one too long to be a slug this site could hold.
 */
static inline bool site_section_of(const char *address, char *out, size_t cap) {
    const char *mark = address != NULL ? strchr(address, '#') : NULL;

    if (mark == NULL || mark[1] == '\0') {
        return false;
    }

    ++mark;

    const size_t length = strlen(mark);

    if (length >= cap) {
        return false;
    }

    memcpy(out, mark, length + 1u);

    return true;
}

/*
 * The row to show for an address bar that named nothing: the first page of the
 * table. This is the whole of what a build with no browser does - a native window
 * reads no hash, gets a route of nothing, and lands on the page a reader who ran
 * the program by hand would want first. Keeping the answer in the table rather
 * than in the shell is what lets the headless tier prove it without a platform.
 */
static inline const site_entry *site_entry_or_first(const char *route) {
    const site_entry *entry = site_entry_for_route(route);

    return entry != NULL ? entry : &site_nav[0];
}

#endif
