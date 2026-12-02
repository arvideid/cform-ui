#ifndef CF_EXAMPLES_SITE_DOCUMENT_H
#define CF_EXAMPLES_SITE_DOCUMENT_H

/*
 * The document every page is drawn in: the site's name across the top, the chapters down the
 * left, and the prose the address names.
 *
 * One viewport holds the prose and the list, because a document is a column a reader moves
 * down rather than a frame of panels a reader steers between. Two panes cost three things: an
 * edge every pane has to agree about, a wheel notch that has to guess which pane the reader
 * meant - and a notch that guesses wrong scrolls nothing at all - and a viewport whose role
 * gets traded away for a colour, which is the role that lets a Tab the reader has not
 * finished bring the control it reached on screen.
 *
 * The name across the top is not part of that column. A bar inside the document walks away
 * with it, and a bar painted over the top of it hides the words under it - there is no
 * stacking order above the order blocks are declared in, and text over text is what a page
 * gets if it tries. Standing the bar outside the pane costs one box, and the pane starts
 * below it: what the reader is given below the bar is the document, and none of it is ever
 * covered.
 *
 * The list stands beside the prose and not in a row of chips above it because a list of
 * words a reader chooses between lines up, and the same words in a line make a crowd. The
 * list is the navigation table with a heading over each group: nine pages are two kinds of
 * thing to read, and a reader looking for one control should not have to walk the prose
 * about the library to find it.
 *
 * The list keeps its place while the prose walks past it. There is no `sticky` to ask the
 * engine for, and a frame being declared has no measurements of its own to read - only the
 * offset the wheel left behind - so the list is moved back down by exactly that offset while
 * the scroller moves the whole page up by it. The two cancel, the list stands still against
 * the window, and the one viewport the document is built on stays the only thing that moves.
 * That works because the row never breaks: a list beside the prose can slide down past it,
 * and a list above the prose would be slid down over it. The share below is what keeps the
 * first true in a window as narrow as a phone, where the columns have to be thin rather than
 * stacked.
 *
 * `static inline` rather than `static`, and in a header rather than in the driver,
 * because two translation units build this and must build the same one: the program that
 * opens the window, and the headless tier that measures what ships instead of a hand-made
 * copy of it.
 */

#include <stdio.h>

#include "cf/version.h"

#include "nav.h"

/* The longest a pager's words can be: the two ends of the site name a page beside
 * them, and a row of the table is what the table has already agreed to hold. */
#define SITE_STEP_BYTES 96u

/* The key the document's own scroller is declared under, and the one the state is walked by. */
#define SITE_PAGE_KEY "page"

/*
 * The pages to choose from, down the left of the document.
 *
 * The whole table is the list, in the order a reader wants it, with one heading printed
 * before the first row of each group and which one is showing asked of the table rather
 * than repeated here.
 *
 * The list keeps its measure and the prose gives up its own: a column that shrank beside a
 * paragraph would be a table of contents with words on two lines each. The measure is capped
 * by a share of the line rather than by the window, so a phone gets a narrow list and most of
 * its line back instead of a wide list and a column too thin to read.
 *
 * Following the scroll is a counter-translation rather than a second pane. The scroller moves
 * its whole wrapper up by the offset it holds; moving just this column back down by the same
 * amount leaves it exactly where it stood at the top of the document, which is what `sticky`
 * asks for and all the engine has to build it with. A relative inset moves the box and never
 * the space its parent reserved for it, so the page cannot grow taller because the list slid
 * down it.
 */
static inline cf_node site_sidebar(cf_ctx *ctx, const site_view *view, const site_entry *current,
                                   cf_on_press go_to) {
    /* A heading is printed only where the group changes, so the most the list can carry is
     * one before every row. The slots come from the frame rather than the stack for the same
     * reason a panel's rows do: the block is as long as the table is. */
    cf_node *items = cf_frame_alloc(ctx, (size_t)(2u * SITE_NAV_COUNT) * sizeof *items);

    if (items == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    uint32_t count = 0u;
    const char *group = NULL;

    for (uint32_t i = 0u; i < SITE_NAV_COUNT; ++i) {
        const site_entry *entry = site_entry_at(i);

        if (entry->group != NULL && (group == NULL || strcmp(group, entry->group) != 0)) {
            group = entry->group;

            cf_node heading = site_text(ctx, view, SITE_FACE_PROSE, view->aside, group);
            heading.style.padding.top = CF_PT(SIDEBAR_ROW_GAP);
            items[count++] = heading;
        }

        items[count++] = site_row_button(ctx, view, entry->route, entry->label, entry == current,
                                         true, go_to, (void *)entry);
    }

    cf_style rail = cf_style_default();
    rail.direction = CF_DIRECTION_COLUMN;
    rail.row_gap = CF_PT(SIDEBAR_ROW_GAP);
    rail.width = CF_PERCENT(SIDEBAR_SHARE);
    rail.max_width = CF_PT(SIDEBAR_WIDTH);
    rail.flex_shrink = 0.0f;
    rail.align_items = CF_ALIGN_STRETCH;

    cf_node nav = cf_col(ctx, rail, items, count);
    /* Read after the row is built, and asked of the same keyed block the scroller keeps its
     * offset in: the wheel writes it between frames, and this is the only frame that can use
     * it. A resting page has nothing to undo. */
    const cf_scroll *held = cf_scroll_of(ctx, cf_ctx_key(ctx, SITE_PAGE_KEY));

    if (held != NULL && held->offset > 0.0f) {
        nav.style.position = CF_POSITION_RELATIVE;
        nav.style.inset.top = CF_PX(held->offset);
    }

    return nav;
}

/*
 * Going where the address says.
 *
 * Every section heading on a page is keyed by its own slug, so an address ending in `#slug` names
 * a box this document already holds. Reaching it is the same move a wheel notch and the Tab key
 * make, asked of the box the key finds: the frame that measures the page is the one that brings
 * the heading in, and the frame after shows it, so the ask is what calls for that second frame.
 *
 * Once per address, and only once: a reader who wheels away from a section has to be allowed to
 * stay there, so the name last walked to is kept in the page's own state and an address still
 * naming it asks for nothing. A fragment naming a box the page has never held is given up on the
 * same terms - the first frame of a run declares its headings after it can find them, so a box
 * that is missing while the document itself is missing is retried, and one missing from a page
 * that is standing is a section this site does not have.
 */
static inline void site_walk_to(cf_ctx *ctx, const char *address) {
    char slug[SITE_SLUG_BYTES];
    cf_name *walked = cf_state(ctx, cf_ctx_key(ctx, "cf/site/section"), sizeof *walked);

    if (walked == NULL) {
        return;
    }

    if (!site_section_of(address, slug, sizeof slug)) {
        *walked = CF_NO_NAME;

        return;
    }

    const cf_name section = cf_ctx_key(ctx, slug);

    if (section == *walked) {
        return;
    }

    if (cf_reveal(ctx, cf_slot_named(ctx, section))) {
        *walked = section;

        return;
    }

    if (cf_slot_named(ctx, cf_ctx_key(ctx, SITE_PAGE_KEY)) == CF_NO_LINK) {
        cf_request_frame(ctx);
    } else {
        *walked = section;
    }
}

/*
 * A wheel notch that lands on the bar.
 *
 * The bar is out of the document that walks, so no scroller is above it in the tree and a
 * notch spent here would scroll nothing - the one thing a reader standing at the top of a
 * page cannot tell apart from a page that will not move. The site has one pane and it is
 * named by its key, so the notch is spent the way the pane spends its own: the same
 * distance, the same clamp, and the two boxes the last frame measured rather than a guess.
 */
static inline void site_bar_wheel(cf_event *event, void *user_data) {
    cf_ctx *ctx = user_data;

    if (event->type != CF_EVENT_SCROLL || ctx == NULL) {
        return;
    }

    const cf_name page = cf_ctx_key(ctx, SITE_PAGE_KEY);
    const uint32_t pane = cf_slot_named(ctx, page);
    cf_scroll *held = cf_scroll_of(ctx, page);
    const cf_rect *viewport = pane != CF_NO_LINK ? cf_frame_rect(ctx, pane) : NULL;
    const cf_tree *tree = cf_frame_tree(ctx);
    const uint32_t sheet = tree != NULL && pane != CF_NO_LINK
                               ? tree->child_slots[tree->child_start[pane]]
                               : CF_NO_LINK;
    const cf_rect *content = sheet != CF_NO_LINK ? cf_frame_rect(ctx, sheet) : NULL;

    if (held == NULL || viewport == NULL || content == NULL) {
        return;
    }

    const float walked = cf_scroll_clamp(held->offset + event->wheel.y * SCROLL_NOTCH,
                                         viewport->height, content->height);

    if (walked != held->offset) {
        held->offset = walked;
        cf_stop(event);
    }
}

/*
 * The top of the document: what the site is, what the build was made from, and where
 * the source lives.
 *
 * The version is a chip and not a link. The number is the header's own, so it says something
 * true about the window the reader is looking at - which is the whole of what it is for. A
 * press that changed the page to a list of versions was a press that left the page the reader
 * was reading, and the versions they want are the deployed ones rather than the ones this
 * binary knows about: the Installation chapter links to that list, where a reader goes on
 * purpose rather than by losing their place. The way out of the document stays the source.
 *
 * Both ends wrap, because this is the one row on the page that cannot be given more
 * room by asking for a wider window: a phone gets the source under the name rather than
 * a word cut off past the edge.
 */
static inline cf_node site_masthead(cf_ctx *ctx, const site_view *view) {
    cf_style pair = cf_style_default();
    pair.column_gap = CF_PT(CHIP_GAP);
    pair.row_gap = CF_PT(CHIP_GAP);
    pair.align_items = CF_ALIGN_CENTER;
    pair.wrap = CF_WRAP;

    cf_style line = cf_style_default();
    line.width = CF_PERCENT(100.0f);
    line.column_gap = CF_PT(CHIP_GAP);
    line.row_gap = CF_PT(CHIP_GAP);
    line.align_items = CF_ALIGN_CENTER;
    line.justify_content = CF_JUSTIFY_SPACE_BETWEEN;
    line.wrap = CF_WRAP;

    const cf_node leading[] = {
        site_text(ctx, view, SITE_FACE_HEAD, view->prose, "cform"),
        site_chip(ctx, view, "v" CF_VERSION_STRING),
    };

    return cf_row(ctx, line,
                  (cf_node[]){cf_row(ctx, pair, leading, SITE_COUNT(leading)),
                              site_link(ctx, view, "github", "GitHub", SITE_REPO)},
                  2u);
}

/*
 * The bar the masthead stands in, across the top of the window and outside the pane.
 *
 * It wears the page's own tone so the hairline under it is the only line between the site's
 * name and its prose, and it refuses to shrink so a short window takes the pane down with it
 * rather than cutting the row.
 *
 * The page's padding belongs inside the cap rather than on the strip. The two boxes have to be
 * built the same way for their words to start on the same edge: the document caps its sheet at
 * `SHELL_WIDTH` and then pads inside that, so a bar that padded the strip and capped what was
 * left reached the same centring with a measure `2 * DOC_PADDING` narrower - and stood its name
 * a page-padding to the left of the list under it in every window wide enough to hit the cap.
 */
static inline cf_node site_bar(cf_ctx *ctx, const site_view *view) {
    cf_style strip = cf_style_default();
    strip.width = CF_PERCENT(100.0f);
    strip.flex_shrink = 0.0f;
    strip.background = view->surface.background;
    strip.border.bottom = CF_PT(CHIP_EDGE);
    strip.border_color = view->edge;
    strip.padding.top = CF_PT(BAR_PAD);
    strip.padding.bottom = CF_PT(BAR_PAD);

    cf_style cap = cf_style_default();
    cap.width = CF_PERCENT(100.0f);
    cap.max_width = CF_PT(SHELL_WIDTH);
    cap.padding.left = CF_PT(DOC_PADDING);
    cap.padding.right = CF_PT(DOC_PADDING);
    cap.margin.left = CF_AUTO;
    cap.margin.right = CF_AUTO;

    cf_node bar = cf_col(
        ctx, strip, (cf_node[]){cf_col(ctx, cap, (cf_node[]){site_masthead(ctx, view)}, 1u)}, 1u);
    bar.handlers.pointer = site_bar_wheel;
    bar.handlers.pointer_data = ctx;

    return bar;
}

/*
 * One end of the pager, in words.
 *
 * "previous: Installation" is what the box says and what a reader who never sees the
 * drawing hears. An arrow would be shorter, and it would be a glyph neither of the two
 * faces here is obliged to carry and a label no semantic tree can name.
 */
static inline cf_node site_pager_step(cf_ctx *ctx, const site_view *view, const char *word,
                                      const site_entry *entry, cf_on_press go_to) {
    char *label = cf_frame_alloc(ctx, SITE_STEP_BYTES);

    if (label == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    snprintf(label, SITE_STEP_BYTES, "%s: %s", word, entry->label);

    return site_row_button(ctx, view, word, label, false, false, go_to, (void *)entry);
}

/* The two pages beside this one, at the two ends of the line the document ends on. */
static inline cf_node site_pager(cf_ctx *ctx, const site_view *view, const site_entry *entry,
                                 cf_on_press go_to) {
    const uint32_t at = site_index_of(entry);
    cf_node steps[2];
    uint32_t count = 0u;

    if (at > 0u) {
        steps[count++] = site_pager_step(ctx, view, "previous", site_entry_at(at - 1u), go_to);
    }

    if (at + 1u < SITE_NAV_COUNT) {
        steps[count++] = site_pager_step(ctx, view, "next", site_entry_at(at + 1u), go_to);
    }

    cf_style sheet = cf_style_default();
    sheet.column_gap = CF_PT(CHIP_GAP);
    sheet.row_gap = CF_PT(CHIP_GAP);
    sheet.width = CF_PERCENT(100.0f);
    sheet.align_items = CF_ALIGN_CENTER;
    sheet.wrap = CF_WRAP;
    /* Both ends of the document keep their own end of the line; with one there is
     * nothing to space between, and pushing it to a corner would be the layout
     * inventing a distance no block asked for. */
    sheet.justify_content = count == 2u ? CF_JUSTIFY_SPACE_BETWEEN : CF_JUSTIFY_START;

    return cf_row(ctx, sheet, steps, count);
}

/*
 * The whole frame: a bar across the top, and one viewport under it that walks the document.
 *
 * The prose has a measure and a cap rather than filling the line, because a line a reader
 * cannot track back along is not what a wide tab asked for. The pair of columns never breaks
 * into two lines, which is what lets the list be translated with the scroll: beside a column
 * it can keep up with, above one it would paint over the paragraphs.
 *
 * The scroller keeps the role the widget asked for. The role is what lets a Tab the
 * reader has not finished scroll the page to whatever it moved focus onto - a control
 * below the fold is reachable but invisible without it - and the theme's scroll family
 * states a resting box and no marks for the pointer's states, so restating the style
 * whole takes the page's tone and leaves nothing to paint over it.
 *
 * What is restated over it is a height of nothing that grows into whatever the bar leaves,
 * rather than the whole of the line it used to be given. Stated as a full height, the pane
 * would be as tall as the window and the bottom of it - and the last rows of the document -
 * would sit past the edge of the screen under a bar nobody told it about.
 *
 * `address` is the whole of what the bar says, fragment included: an address naming one of the
 * page's sections is walked to it here, so a link copied out of the bar lands on the heading it
 * was cut from rather than at the top of the page.
 */
static inline cf_node site_document(cf_ctx *ctx, const site_view *view, const site_entry *current,
                                    cf_node page, cf_on_press go_to, const char *address) {
    cf_style prose = cf_style_default();
    prose.direction = CF_DIRECTION_COLUMN;
    prose.row_gap = CF_PT(DOC_GAP);
    /* The rest of the line, which is what the column was always going to be given: the list
     * takes its share first and refuses to shrink, so what is left over is the prose's. */
    prose.width = CF_PERCENT(100.0f);
    /* And no further than the width a line of words should run past. A column fixed at a
     * measure on a wide screen is the gap a reader asks about: the window was not narrow,
     * the page simply never claimed what it was given. */
    prose.max_width = CF_PT(DOC_MAX_WIDTH);
    /* Stated as zero rather than left automatic: an item with no declared minimum cannot be
     * shrunk below the widest piece of content it holds, and a page's widest piece is a file
     * name in a table that no line break can split. Left automatic, one such name keeps the
     * column at its own width in a window narrower than that name, which is the sideways
     * scroll a phone reader gets. With a floor of zero the column takes the room the window
     * has and the text inside it breaks. */
    prose.min_width = CF_PT(0.0f);
    prose.align_items = CF_ALIGN_STRETCH;

    /* The words a hand may close on: the frame to walk and the platform to ask, both of
     * which outlive the frame that declares them because the store owns the block and the
     * driver owns the view. */
    site_words *const words = site_words_of(ctx);

    if (words != NULL) {
        words->ctx = ctx;
        words->view = view;
    }

    cf_node body = cf_col(ctx, prose, (cf_node[]){page, site_pager(ctx, view, current, go_to)}, 2u);
    /* Beside the prose rather than over the whole document: a press on the list is a
     * press meant for the list, and the rail is where the controls live. */
    body.handlers.pointer = site_words_press;
    body.handlers.pointer_data = words;

    cf_style pair = cf_style_default();
    pair.direction = CF_DIRECTION_ROW;
    pair.column_gap = CF_PT(SIDEBAR_GAP);
    pair.width = CF_PERCENT(100.0f);
    pair.align_items = CF_ALIGN_START;

    cf_style sheet = cf_style_default();
    sheet.direction = CF_DIRECTION_COLUMN;
    sheet.row_gap = CF_PT(DOC_GAP);
    sheet.width = CF_PERCENT(100.0f);
    sheet.max_width = CF_PT(SHELL_WIDTH);
    sheet.padding = site_pad(DOC_PADDING);
    /* No air above the first heading: the bar has already given the document its own, and a
     * second padding on the sheet is a gap between the two that nobody asked for. */
    sheet.padding.top = CF_PT(0.0f);
    /* Centred by auto margins rather than by the viewport's alignment. The scroller's
     * content wrapper hugs what it carries, so a document that is aligned inside it is
     * as wide as its own widest fixed measure - 1300 points on a 420-point phone - and
     * centring that walks the page off the left edge. An auto margin claims only what is
     * left over, which is nothing until the window is wider than the cap: the page runs
     * edge to edge in every window it fits, and only centres in a really wide one. */
    sheet.margin.left = CF_AUTO;
    sheet.margin.right = CF_AUTO;

    cf_node prose_and_rail =
        cf_row(ctx, pair, (cf_node[]){site_sidebar(ctx, view, current, go_to), body}, 2u);

    const cf_node document = cf_col(ctx, sheet, &prose_and_rail, 1u);

    /* Restated whole, the way a scroller's viewport is always restated: the widget asked
     * for the clip and the direction, and a style handed back over it keeps the wheel
     * handler it installed on the node. */
    cf_node pane = cf_scroller(ctx, SITE_PAGE_KEY, &document, 1u);
    pane.style = view->surface;
    pane.style.width = CF_PERCENT(100.0f);
    /* Nothing of its own, and every point the bar leaves: see the note above the pair. A
     * floor of zero goes with it, because a box with no stated minimum refuses to shrink
     * below the document it shows, which is the whole height of a page. */
    pane.style.height = CF_PT(0.0f);
    pane.style.min_height = CF_PT(0.0f);
    pane.style.flex_grow = 1.0f;
    pane.style.direction = CF_DIRECTION_COLUMN;
    /* Stretched, not centred: this wrapper is the measure the document is capped against,
     * and a wrapper that hugs a fixed measure instead of taking the window's width is a
     * page that overflows it. The document centres itself inside the wrapper, by the auto
     * margin above. */
    pane.style.align_items = CF_ALIGN_STRETCH;
    pane.style.clips_content = true;

    cf_style shell = view->surface;
    shell.width = CF_PERCENT(100.0f);
    shell.height = CF_PERCENT(100.0f);
    shell.direction = CF_DIRECTION_COLUMN;
    shell.align_items = CF_ALIGN_STRETCH;

    /* After the blocks are handed over, because the ask is about where the reader wants to be
     * rather than about what the page is: nothing declared here depends on it. */
    site_walk_to(ctx, address);

    return cf_col(ctx, shell, (cf_node[]){site_bar(ctx, view), pane}, 2u);
}

#endif
