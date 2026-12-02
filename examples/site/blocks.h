#ifndef CF_EXAMPLES_SITE_BLOCKS_H
#define CF_EXAMPLES_SITE_BLOCKS_H

/*
 * The primitives every page is made of, each one a function that answers a
 * declaration.
 *
 * These are the only place a page's vocabulary is spelled: a heading,
 * a paragraph, a panel of code, a tabbed block, a nav row. A page says what a
 * thing *is* and never how it is drawn, because the drawing is what the design
 * system is allowed to change. Nothing here names a length, a tone or a radius -
 * they all come out of `site_view`, and that is the seam a gate checks.
 *
 * `static inline` rather than `static` because the driver and every page include
 * this file into one program: a plain static would be a private copy per unit and a
 * warning about the ones that unit does not call.
 */

#include <stdio.h>

#include "cf/build.h"
#include "cf/widget.h"

#include "tokens.h"

/* The band one run of these boxes can be wearing, which is stated here rather than by
 * the page that owns the words. */
#include "select.h"

/* How many rows an array of them holds. A page states its content and never counts
 * it by hand, because a hand-counted array is a block that renders one line short
 * the day somebody adds a line - and the line that goes missing is the last one,
 * which is the line a reader is least likely to notice is gone. */
#define SITE_COUNT(array) (uint32_t)(sizeof(array) / sizeof((array)[0]))

/* One run of text at one face in one tone, sized by what it holds. The bytes are
 * borrowed from the caller, which is a page stating a literal, so they outlive the
 * frame that declares them. */
static inline cf_node site_text(cf_ctx *ctx, const site_view *view, site_face face, cf_color ink,
                                const char *chars) {
    cf_text_content *content = cf_frame_alloc(ctx, sizeof *content);

    if (content == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    *content = (cf_text_content){.stack = view->faces[face], .text = cf_string_of(chars)};

    cf_style style = cf_style_default();
    style.color = (cf_opt_color){.present = true, .value = ink};
    /* Prose takes the width the column gives it and breaks as often as that
     * width asks; the measure, not a guess, sizes the box. */
    style.max_width = CF_PERCENT(100.0f);

    /* The words the reader is holding, banded under the glyphs by the same pair of
     * offsets a field's selection is drawn from. Stating them costs this box nothing it
     * was not already doing: the run, its length and where the lines fall are the same
     * answer the paint walk reaches for, and a run nobody chose keeps painting as a
     * label. */
    uint32_t from = 0u;
    uint32_t to = 0u;

    if (site_marks(ctx, chars, &from, &to)) {
        content->caret = (cf_opt_u32){.present = true, .value = from};
        content->mark = (cf_opt_u32){.present = true, .value = to};
        style.selection = view->selection;
    }

    /* The words are the box, so the box says them: a run that announced nothing would be
     * missing from the tree a screen reader walks, and from the answer to "what did this
     * press land in" - which is the same question in other words. */
    return (cf_node){.style = style,
                     .measure = cf_text_measure,
                     .measure_data = content,
                     .access = CF_ACCESS_LABEL};
}

/*
 * The page's title and a section's heading, each keyed by its own slug.
 *
 * The key does two jobs at once. It is what keeps the heading the same node across every rebuild,
 * and it is what a reader can name: an address ending in `#slug` is walked to that heading by
 * site_walk_to, which finds the box by the key and brings it into the pane the document scrolls
 * in. The rule copied out of the bar and the reach a program has are therefore the same one.
 */
static inline cf_node site_title(cf_ctx *ctx, const site_view *view, const char *chars,
                                 const char *slug) {
    cf_node title = site_text(ctx, view, SITE_FACE_TITLE, view->prose, chars);
    title.key = cf_ctx_key(ctx, slug);

    return title;
}

static inline cf_node site_head(cf_ctx *ctx, const site_view *view, const char *chars,
                                const char *slug) {
    cf_node head = site_text(ctx, view, SITE_FACE_HEAD, view->prose, chars);
    head.key = cf_ctx_key(ctx, slug);

    return head;
}

static inline cf_node site_p(cf_ctx *ctx, const site_view *view, const char *chars) {
    return site_text(ctx, view, SITE_FACE_PROSE, view->prose, chars);
}

static inline cf_node site_aside(cf_ctx *ctx, const site_view *view, const char *chars) {
    return site_text(ctx, view, SITE_FACE_PROSE, view->aside, chars);
}

/*
 * A panel of code: the box dark, the lines monospaced, one declaration per line so
 * the command stream carries each as its own text command. A line wider than the
 * panel breaks at its own spaces rather than closing with an ellipsis, because a
 * command a reader cannot finish is worse than one they have to follow a line down,
 * and the column already gives every line the measure the panel has.
 */
static inline cf_node site_panel(cf_ctx *ctx, const site_view *view, const char *const *lines,
                                 uint32_t count) {
    cf_style sheet = view->panel;
    sheet.direction = CF_DIRECTION_COLUMN;
    sheet.align_items = CF_ALIGN_START;
    sheet.width = CF_PERCENT(100.0f);

    if (count == 0u) {
        return cf_col(ctx, sheet, NULL, 0u);
    }

    /* The rows are the frame's own bytes rather than an array on the caller's
     * stack: a panel is as long as the command it shows, and the stack a browser
     * thread is given is not a budget a page should be sized against. The
     * container copies what it is handed, so nothing here outlives the
     * declaration it is building. */
    cf_node *rows = cf_frame_alloc(ctx, (size_t)count * sizeof *rows);

    if (rows == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    for (uint32_t i = 0u; i < count; ++i) {
        cf_node line = site_text(ctx, view, SITE_FACE_MONO, view->on_panel, lines[i]);
        /* The line takes the panel's whole width and breaks as often as that asks:
         * the prose rule again, in the other family. */
        line.style.width = CF_PERCENT(100.0f);
        line.style.max_width = CF_AUTO;
        rows[i] = line;
    }

    return cf_col(ctx, sheet, rows, count);
}

/* A note set off the prose: the same well a chosen row wears, so an aside reads as
 * furniture rather than as another paragraph. */
static inline cf_node site_note(cf_ctx *ctx, const site_view *view, const char *chars) {
    cf_style well = view->chrome;
    well.padding = site_pad(CARD_PADDING);
    well.direction = CF_DIRECTION_COLUMN;
    well.width = CF_PERCENT(100.0f);

    return cf_col(ctx, well, (cf_node[]){site_aside(ctx, view, chars)}, 1u);
}

/*
 * The box a working component sits in.
 *
 * The same rule a code panel follows - a hairline, the page's own field, nothing that
 * colours the component for it - and the thing inside it is the real widget rather than a
 * picture of one, so a reader can press it and see what the prose said they would. The air
 * is stated rather than taken from the control because two of the widgets documented here
 * are boxes that size themselves by what they carry: given no floor, a preview would be as
 * tall as a button and change height as the reader used it.
 */
static inline cf_node site_preview(cf_ctx *ctx, const site_view *view, const cf_node *items,
                                   uint32_t count) {
    cf_style box = cf_style_default();
    box.width = CF_PERCENT(100.0f);
    box.min_height = CF_PT(PREVIEW_HEIGHT);
    box.padding = site_pad(CARD_PADDING);
    box.border = site_pad(CHIP_EDGE);
    box.border_color = view->edge;
    box.radius = view->chrome.radius;
    box.column_gap = CF_PT(CHIP_GAP);
    box.row_gap = CF_PT(BLOCK_GAP);
    box.align_items = CF_ALIGN_CENTER;
    box.justify_content = CF_JUSTIFY_CENTER;
    box.wrap = CF_WRAP;

    return cf_row(ctx, box, items, count);
}

/*
 * One press target that is not a pill: a row of the list, a tab, a link out.
 *
 * The family it asks to be styled as is a list row, and that is the whole design
 * decision - the theme's list family is the one that hands out a hover well, the
 * focus mark that says where the keyboard stands, and nothing else. The resting box
 * therefore stays the page's own, and `active` says what sets this row apart: the
 * well a hovered row already wears, so the row the reader is on is filled and inked
 * and the rows beside it are a word and nothing more.
 *
 * An edge is stated on every box and given the hairline tone on the ones that are not
 * chosen, so the shape a reader is meant to press is visible without the resting row
 * wearing the fill the chosen one is. The active row goes back to no tone at all: its
 * well is the mark, and an edge the same colour as the fill under it would be a line
 * drawn for nobody. It is stated on all four sides at once because a box stroked on one
 * edge alone has three edges for the stroke to leak along.
 */
static inline cf_node site_row_of(cf_ctx *ctx, const site_view *view, const char *name,
                                  const cf_node *label, uint32_t label_count, bool active,
                                  bool stretch, cf_on_press on_press, void *user_data) {
    cf_node row = cf_button(ctx, name, on_press, user_data, label, label_count);

    /* The button family's resting box is the primary action's dark pill; a row in
     * a list is not that, so the family it belongs to is restated along with a
     * style of its own. */
    row.role = CF_ROLE_LIST;
    row.style = cf_style_default();
    row.style.column_gap = CF_PT(CHIP_GAP);
    row.style.align_items = CF_ALIGN_CENTER;
    row.style.padding = site_pad(CHIP_PADDING);
    row.style.border = site_pad(CHIP_EDGE);
    row.style.radius = view->chrome.radius;

    if (active) {
        row.style.background = view->chrome.background;
    } else {
        row.style.border_color = view->edge;
    }

    if (stretch) {
        row.style.width = CF_PERCENT(100.0f);
        row.style.align_items = CF_ALIGN_START;
    }

    return row;
}

/* The row above, with one word for its label - which is what a row of the list, a tab and
 * a link out are. */
static inline cf_node site_row_button(cf_ctx *ctx, const site_view *view, const char *name,
                                      const char *label, bool active, bool stretch,
                                      cf_on_press on_press, void *user_data) {
    const cf_node text =
        site_text(ctx, view, SITE_FACE_PROSE, active ? view->prose : view->aside, label);

    return site_row_of(ctx, view, name, &text, 1u, active, stretch, on_press, user_data);
}

/*
 * A word in the box a chip wears, with no press behind it.
 *
 * The shape of `site_row_of` without the button: same edge, same radius, same air. It exists
 * for the words a reader reads rather than clicks - the version the build was made from is a
 * fact about the page, and giving it a press would promise a place to go that the site has
 * decided not to have. Nothing here asks the theme for a family, so the box takes no part in
 * the keyboard's ring and announces no action to a screen reader.
 */
static inline cf_node site_chip(cf_ctx *ctx, const site_view *view, const char *label) {
    const cf_node text = site_text(ctx, view, SITE_FACE_PROSE, view->aside, label);

    cf_style box = cf_style_default();
    box.column_gap = CF_PT(CHIP_GAP);
    box.align_items = CF_ALIGN_CENTER;
    box.padding = site_pad(CHIP_PADDING);
    box.border = site_pad(CHIP_EDGE);
    box.border_color = view->edge;
    box.radius = view->chrome.radius;

    return cf_row(ctx, box, &text, 1u);
}

/*
 * A row whose press opens something that is not this page.
 *
 * The address travels with the button that names it, in the arena the dispatch
 * reads from, and so does the one function the driver allowed this build to have
 * for opening it. A page therefore says *where* a link goes and nothing about how
 * anything gets there - the shell hands the view its `open_url` or leaves it
 * unset, and a build with no browser shows the same link and follows it nowhere.
 *
 * The link is the word and the box around it. A drawn arrow would need a glyph
 * neither of the two faces here is obliged to carry, and a mark made of two
 * hairlines reads as a smudge at the size a label needs; a page that has to point
 * at its own links has not named them well enough.
 */
#define SITE_URL_BYTES 160
typedef struct site_address {
    char text[SITE_URL_BYTES];
    void (*open)(const char *url);
} site_address;

static inline void site_follow(cf_ctx *ctx, cf_id node, void *user_data) {
    const site_address *address = user_data;

    (void)ctx;
    (void)node;

    if (address != NULL && address->open != NULL) {
        address->open(address->text);
    }
}

static inline cf_node site_link(cf_ctx *ctx, const site_view *view, const char *name,
                                const char *label, const char *url) {
    site_address *address = cf_frame_alloc(ctx, sizeof *address);

    if (address == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    snprintf(address->text, sizeof address->text, "%s", url);
    address->open = view->open_url;

    const cf_node text = site_text(ctx, view, SITE_FACE_PROSE, view->aside, label);

    return site_row_of(ctx, view, name, &text, 1u, false, false, site_follow, address);
}

/* Which panel a tab block shows, kept between frames under the name the block
 * was declared with. */
typedef struct site_tab_pick {
    char name[40];
    uint32_t index;
} site_tab_pick;

static inline void site_pick_tab(cf_ctx *ctx, cf_id node, void *user_data) {
    const site_tab_pick *pick = user_data;
    uint32_t *chosen = cf_state(ctx, cf_ctx_key(ctx, pick->name), sizeof *chosen);

    (void)node;

    if (chosen != NULL) {
        *chosen = pick->index;
    }
}

/*
 * Tabs over panels: the labels in a row, the chosen panel under them.
 *
 * The choice lives in the keyed block the name opens, so a rebuild - a resize, a
 * click three columns away - keeps the tab the reader opened. A chosen tab is the
 * chip the reader is on, filled and inked exactly as a row of the list is: one rule for
 * "where you are", stated once in `site_row_of`.
 */
static inline cf_node site_tabs(cf_ctx *ctx, const site_view *view, const char *name,
                                const char *const *labels, uint32_t count, const cf_node *panels,
                                uint32_t panel_count) {
    uint32_t *chosen = cf_state(ctx, cf_ctx_key(ctx, name), sizeof *chosen);
    const uint32_t taken = count < SITE_TAB_COUNT ? count : SITE_TAB_COUNT;
    const uint32_t picked = chosen != NULL && *chosen < taken ? *chosen : 0u;
    cf_node tabs[SITE_TAB_COUNT];

    for (uint32_t i = 0u; i < taken; ++i) {
        /* The pick travels with the button that asks for it, in the arena that
         * holds the frame the dispatch reads it back from. */
        site_tab_pick *pick = cf_frame_alloc(ctx, sizeof *pick);

        if (pick == NULL) {
            tabs[i] = (cf_node){.style = cf_style_default()};
            continue;
        }

        snprintf(pick->name, sizeof pick->name, "%s", name);
        pick->index = i;

        cf_node tab = site_row_button(ctx, view, labels[i], labels[i], i == picked, false,
                                      site_pick_tab, pick);

        tabs[i] = tab;
    }

    cf_style strip = cf_style_default();
    strip.column_gap = CF_PT(CHIP_GAP);
    strip.align_items = CF_ALIGN_START;
    strip.wrap = CF_WRAP;

    const cf_node shown =
        picked < panel_count ? panels[picked] : (cf_node){.style = cf_style_default()};
    const cf_node children[] = {cf_row(ctx, strip, tabs, taken), shown};

    cf_style sheet = cf_style_default();
    sheet.direction = CF_DIRECTION_COLUMN;
    sheet.row_gap = CF_PT(DOC_GAP);
    sheet.width = CF_PERCENT(100.0f);
    sheet.align_items = CF_ALIGN_START;

    return cf_col(ctx, sheet, children, 2u);
}

/*
 * A heading and the blocks under it.
 *
 * The section is what a page is made of: one heading, keyed by its own slug so it
 * stays the same box across rebuilds, over the blocks it introduces. A page that
 * spaced its own blocks would be a page carrying a layout, so the column belongs
 * here and the page only hands the blocks over.
 */
static inline cf_node site_section(cf_ctx *ctx, const site_view *view, const char *heading,
                                   const char *slug, const cf_node *blocks, uint32_t count) {
    cf_node *rows = cf_frame_alloc(ctx, (size_t)(count + 1u) * sizeof *rows);

    if (rows == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    rows[0] = site_head(ctx, view, heading, slug);

    for (uint32_t i = 0u; i < count; ++i) {
        rows[i + 1u] = blocks[i];
    }

    cf_style sheet = cf_style_default();
    sheet.direction = CF_DIRECTION_COLUMN;
    sheet.row_gap = CF_PT(BLOCK_GAP);
    sheet.width = CF_PERCENT(100.0f);
    sheet.align_items = CF_ALIGN_START;

    return cf_col(ctx, sheet, rows, count + 1u);
}

/*
 * The whole page: the title a reader links to, one line saying what they will get,
 * and the sections under it.
 *
 * Every page starts the same way, which is the point - the shape of a document is
 * not something each author gets to decide, and the headless tier can therefore
 * hunt the same text in the same place on every route. There is no line over the
 * title: with one list of chapters, the page and the row that reached it already
 * agree on where it is.
 */
static inline cf_node site_page(cf_ctx *ctx, const site_view *view, const char *title,
                                const char *slug, const char *lede, const cf_node *blocks,
                                uint32_t count) {
    cf_style head = cf_style_default();
    head.direction = CF_DIRECTION_COLUMN;
    head.row_gap = CF_PT(BLOCK_GAP);
    head.width = CF_PERCENT(100.0f);
    head.align_items = CF_ALIGN_START;

    const cf_node opening =
        cf_col(ctx, head,
               (cf_node[]){site_title(ctx, view, title, slug), site_aside(ctx, view, lede)}, 2u);

    cf_node *rows = cf_frame_alloc(ctx, (size_t)(count + 1u) * sizeof *rows);

    if (rows == NULL) {
        return opening;
    }

    rows[0] = opening;

    for (uint32_t i = 0u; i < count; ++i) {
        rows[i + 1u] = blocks[i];
    }

    cf_style sheet = cf_style_default();
    sheet.direction = CF_DIRECTION_COLUMN;
    sheet.row_gap = CF_PT(DOC_GAP);
    sheet.width = CF_PERCENT(100.0f);
    sheet.align_items = CF_ALIGN_START;

    return cf_col(ctx, sheet, rows, count + 1u);
}

/* A strip of blocks side by side: two links under a card, the words beside a
 * number. Nothing in it is measured, because everything in it was already
 * declared by the block that owns its size. */
static inline cf_node site_strip(cf_ctx *ctx, const cf_node *items, uint32_t count) {
    cf_style row = cf_style_default();
    row.column_gap = CF_PT(CHIP_GAP);
    row.align_items = CF_ALIGN_CENTER;
    row.wrap = CF_WRAP;

    return cf_row(ctx, row, items, count);
}

/* One word and what it means, in the two columns a table of them needs: the word
 * holds the width the caller states so every meaning starts on the same edge. The
 * width is a parameter because two tables on this site hold different left columns
 * - a glossary of words and a list of symbols - and the number belongs to what is
 * being listed rather than to the block that lines it up.
 *
 * The face is a parameter for the same reason: a column of names the reader types
 * (`ctx`, `cf_frame_run`) is set in the family they would type it in, and a column of
 * sentences is not. A page says which of the two it is listing.
 *
 * The row is cut by a hairline rather than boxed: the rule between two rows is what
 * makes them a table instead of a list of indented paragraphs, and a box around the
 * whole block would put a frame around the page's own column. One edge is stated and
 * three left at nothing, which the backend draws as the one line - see the note on
 * uneven borders in `src/backend/sdl/gpu.c`.
 *
 * The meaning is given no minimum of its own. A meaning that carries a long name -
 * `tools/check_includes.py`, a header - has one piece no line break can take, and a row
 * that treats that piece as a floor holds the document column open to it: the page stops
 * shrinking because one table cell named a file, which is a sideways scrollbar on a
 * phone. The text walk breaks a run that fits no line where the line runs out, so the
 * name arrives over two lines rather than past the edge. */
static inline cf_node site_pair(cf_ctx *ctx, const site_view *view, site_face face,
                                const char *word, const char *meaning, float word_width) {
    cf_node term = site_text(ctx, view, face, view->prose, word);
    term.style.width = CF_PT(word_width);
    term.style.flex_shrink = 0.0f;

    cf_node aside = site_aside(ctx, view, meaning);
    aside.style.flex_grow = 1.0f;
    aside.style.min_width = CF_PT(0.0f);

    cf_style row = cf_style_default();
    row.column_gap = CF_PT(BLOCK_GAP);
    row.width = CF_PERCENT(100.0f);
    row.align_items = CF_ALIGN_START;
    row.padding.top = CF_PT(PAIR_ROW_PAD);
    row.padding.bottom = CF_PT(PAIR_ROW_PAD);
    row.border.bottom = CF_PT(CHIP_EDGE);
    row.border_color = view->edge;

    return cf_row(ctx, row, (cf_node[]){term, aside}, 2u);
}

/* The table, from an array of the pairs. The rows carry their own air, so the block
 * states no gap between them: a gap and a padding would both be counted, and the rule
 * would then sit closer to the words above it than to the words below. */
static inline cf_node site_pairs(cf_ctx *ctx, const site_view *view, site_face face,
                                 const char *const *words, const char *const *meanings,
                                 uint32_t count, float word_width) {
    cf_node *rows = cf_frame_alloc(ctx, (size_t)count * sizeof *rows);

    if (rows == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    for (uint32_t i = 0u; i < count; ++i) {
        rows[i] = site_pair(ctx, view, face, words[i], meanings[i], word_width);
    }

    cf_style sheet = cf_style_default();
    sheet.direction = CF_DIRECTION_COLUMN;
    sheet.width = CF_PERCENT(100.0f);

    return cf_col(ctx, sheet, rows, count);
}

/* A numbered step: the number in the code family, the word for what happens, the
 * prose that says it and the panel that shows it. Four of these are how a frame
 * gets explained, and the number belongs to the block rather than to the page
 * because a step with no number beside it is a paragraph. */
static inline cf_node site_step(cf_ctx *ctx, const site_view *view, const char *number,
                                const char *heading, const char *slug, const char *prose,
                                const char *const *lines, uint32_t line_count) {
    cf_node marker = site_text(ctx, view, SITE_FACE_MONO, view->aside, number);
    marker.style.flex_shrink = 0.0f;

    cf_style line = cf_style_default();
    line.column_gap = CF_PT(BLOCK_GAP);
    line.align_items = CF_ALIGN_CENTER;
    line.width = CF_PERCENT(100.0f);

    const cf_node titled =
        cf_row(ctx, line, (cf_node[]){marker, site_head(ctx, view, heading, slug)}, 2u);
    const cf_node body[] = {titled, site_aside(ctx, view, prose),
                            site_panel(ctx, view, lines, line_count)};

    cf_style sheet = cf_style_default();
    sheet.direction = CF_DIRECTION_COLUMN;
    sheet.row_gap = CF_PT(BLOCK_GAP);
    sheet.width = CF_PERCENT(100.0f);
    sheet.align_items = CF_ALIGN_START;

    return cf_col(ctx, sheet, body, 3u);
}

#endif
