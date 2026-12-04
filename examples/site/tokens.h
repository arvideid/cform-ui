#ifndef CF_EXAMPLES_SITE_TOKENS_H
#define CF_EXAMPLES_SITE_TOKENS_H

/*
 * The site's one table of values.
 *
 * Every other file in this directory says what a box is *for* - a panel, a rule,
 * a paragraph - and never how wide, how round or what colour. That is the whole
 * discipline the docs pages are held to by a CI gate rather than by review: a
 * page cannot keep the design system honest if a copied hex can land in it, and a
 * design system cannot be changed in one place if the number is stated in forty.
 *
 * Nothing here is mutable and nothing here is a global, because this header is
 * included by the driver and by every page the one program links, and a `static`
 * value in a header would be a private copy per unit that agrees only by
 * accident. The driver fills one `site_view` and hands a pointer to
 * it down, so a page reads the same table the masthead above it read.
 */

#include "cf/paint.h"
#include "cf/style.h"
#include "cf/text.h"

/*
 * The faces, named for the job rather than the size. Four, because a document has
 * four jobs to do with type: the heading of a section, the title of a page, prose at
 * the measure a reader sits at, and code in the one family that lines a column of
 * glyphs up.
 */
typedef enum site_face {
    SITE_FACE_PROSE,
    SITE_FACE_HEAD,
    SITE_FACE_TITLE,
    SITE_FACE_MONO,
    SITE_FACE_COUNT
} site_face;

/* Point sizes. The framework lays out in logical points, so a number here is the
 * size on any display and the backend's density does the rest. */
#define PROSE_POINT 16.0f
#define HEAD_POINT 20.0f
#define TITLE_POINT 34.0f
#define MONO_POINT 14.0f

/*
 * The document's geometry, in the shape the gallery uses: a list that stays beside the
 * window's edge and one scroller that carries the prose past it. The padding rides the
 * column rather than the viewport because a scroller's range is its content's height - a
 * viewport's padding is there at the top of the document and gone at the bottom of it.
 *
 * None of these is a suggestion a page may overrule: a second number for the same
 * edge is how a layout starts to disagree with itself.
 */
/*
 * The most a line of prose is ever given. Past this the page stops growing and the rest of
 * the window is left to the sides, because a reader who cannot track a line back to its
 * start cannot read it however wide the window is.
 */
#define DOC_MAX_WIDTH 1000.0f
#define DOC_PADDING 24.0f
/* One block of the document under the next, and one section under its heading. */
#define DOC_GAP 24.0f
#define BLOCK_GAP 12.0f
/*
 * The list of pages down the left of the document: the share of the line it asks for, the
 * measure it never passes, the way across to the prose, and one row under the next. The
 * shell's measure is the sum of the parts rather than a fourth number somebody has to keep
 * equal to them.
 */
#define SIDEBAR_WIDTH 220.0f
#define SIDEBAR_SHARE 32.0f
#define SIDEBAR_GAP 32.0f
#define SIDEBAR_ROW_GAP 4.0f
#define SHELL_WIDTH (SIDEBAR_WIDTH + SIDEBAR_GAP + DOC_MAX_WIDTH + 2.0f * DOC_PADDING)
/*
 * The bar across the top of the window, and how much of the page's own padding it
 * takes for itself. It is out of the document that walks, so the only length it needs
 * is its own air: the row inside it is as tall as the words in it, which on a phone
 * become two lines rather than getting cut.
 */
#define BAR_PAD 12.0f
/*
 * A press target that is a box rather than a line of prose: a row of the list
 * beside the document, the tab strip, the way to the page before this one. The edge
 * is stated on every box and given the hairline tone on the ones that are not chosen:
 * a reader can then see the shape they are meant to press without the resting row
 * competing with the one they are on, and the theme's focus mark has the same edge to
 * recolour when the keyboard arrives.
 */
#define CHIP_GAP 8.0f
#define CHIP_PADDING 10.0f
#define CHIP_EDGE 1.0f
#define PANEL_PADDING 16.0f
#define PANEL_LINE_GAP 2.0f
/* The padding of the well a note sits in. */
#define CARD_PADDING 16.0f
/* The first column of a word table: as wide as the longest word the table defines,
 * so every meaning starts on the same edge without a column count in the page. */
#define WORD_WIDTH 120.0f
/* The same column where the left side holds a symbol rather than a word. A name in
 * the API table is longer than any word in the glossary, and a table whose first
 * column wraps is a table that has stopped aligning anything. */
#define TERM_WIDTH 200.0f
/* The air inside one row of a table, above and below its words. The rule between two
 * rows falls between two of these, so the block needs no gap of its own and the line
 * sits as far from the words above it as from the words below. */
#define PAIR_ROW_PAD 10.0f
/*
 * The box a live component is shown in on a component page, and the size a box that has
 * no height of its own is given inside it. A scroller and a list refuse to be measured by
 * what they carry - that is what makes them walk rather than grow - so the page has to
 * state an extent, and the extent belongs here with every other number a page may not
 * invent. The width is what a phone's prose column leaves over; the height is four of the
 * list rows below, because a pane that cuts a row in half paints words the block under it
 * then has to share.
 */
#define PREVIEW_HEIGHT 200.0f
#define PREVIEW_BOX_WIDTH 160.0f
#define PREVIEW_BOX_HEIGHT 176.0f
/* The measure a pane that holds prose is given. At the width above every sentence wraps to a
 * dozen lines and the reader ends up scrolling the wrapping rather than the scroller, while a
 * paragraph is what tells a column of mixed blocks apart from a column of equal rows. Still
 * inside what a phone's document leaves over, so nothing runs off the narrow surface the headless
 * tier checks as well. */
#define PREVIEW_PANE_WIDTH 320.0f
/* One row of the list a component page runs: tall enough for a line of words in a card and the
 * air the card leaves the card under it, which is what makes a column of them read as rows rather
 * than as lines. The pane above holds four of them exactly, so the wheel's first notch starts a
 * row at the top rather than cutting one in half. */
#define PREVIEW_ROW_HEIGHT 44.0f
/* The air one row of that list leaves the row under it. It is taken out of the row's height rather
 * than added to it, because the list owns the arithmetic of which rows are on screen and pads the
 * box it was handed instead - a gap added on top would walk the offset past the rows it counted. */
#define ROW_GAP 8.0f
/*
 * How far one turn of the wheel walks the document. The scroller widget keeps its own
 * copy of this number; the bar above the pane has to repeat it because a notch that
 * lands on the bar is forwarded to the pane by hand rather than reaching it on the
 * way up. Two places spelling one distance is the exception this file usually refuses,
 * and the test that scrolls the page from both ends is what keeps them equal.
 */
#define SCROLL_NOTCH 96.0f

/*
 * The bound a tab block's caller cannot cross, stated here because it is a
 * property of the block rather than of the page using it: a page whose install
 * routes outnumber these tabs has stopped being an installation page. A panel of
 * code has no such bound - the rows it holds are allocated from the frame, so a
 * command list is as long as the commands are.
 */
#define SITE_TAB_COUNT 6u

/* The size a face is read at. One table, so the driver that opens the fonts and
 * the page that names the face cannot disagree about what title means. */
static inline float site_face_point(site_face face) {
    switch (face) {
    case SITE_FACE_PROSE:
        return PROSE_POINT;
    case SITE_FACE_HEAD:
        return HEAD_POINT;
    case SITE_FACE_TITLE:
        return TITLE_POINT;
    case SITE_FACE_MONO:
        return MONO_POINT;
    case SITE_FACE_COUNT:
        break;
    }

    return PROSE_POINT;
}

/* Which of the two files a face comes from: code in the monospaced one, every
 * piece of prose in the other. */
static inline bool site_face_mono(site_face face) {
    return face == SITE_FACE_MONO;
}

/* Box edges all the same, because a block that pads one side and not the other
 * has stated an alignment problem rather than solved one. */
static inline cf_box site_pad(float points) {
    return (cf_box){CF_PT(points), CF_PT(points), CF_PT(points), CF_PT(points)};
}

/*
 * The boxes and the tones a page paints with, under the words a page uses. A
 * field here is a theme slot renamed, and the two exceptions say so where they
 * stand.
 */
typedef struct site_view {
    /* Surfaces, each read from the theme's own box. */
    cf_style surface; /* the field behind the whole page */
    cf_style chrome;  /* a note, the well a chosen row wears */
    cf_style panel;   /* a code panel: the one box the theme has no slot for */

    /* Tones. */
    cf_color prose;     /* the ink a body of text reads in */
    cf_color aside;     /* secondary text: a caption, a row at rest */
    cf_color on_panel;  /* the tone code carries over the panel */
    cf_color on_accent; /* the tone a filled control's own words carry */

    /* The hairline a box that is not chosen still wears, and the tone a run the
     * reader has taken hold of is banded with. Both are stated as optional colours
     * rather than as tones because both come from a theme slot that may state
     * nothing: a box with no edge tone paints no edge, which is the right answer on
     * a theme that has no hairline, and not a black square. */
    cf_opt_color edge;
    cf_opt_color selection;

    /* Leaving the document. A page names an address and never a platform: the
     * driver decides whether this build has a browser to ask, and a build with
     * none either leaves the pointer unset or points it at the answer that does
     * nothing. Either way the page has said something true about the link and
     * nothing about the machine showing it. */
    void (*open_url)(const char *url);

    /* Handing the page's words to whoever can copy them. A drawing keeps no text,
     * so a browser has nothing to select and a reader cannot copy what they are
     * looking at; a press picks the block the reader meant and calls this with it.
     * Stated as a question the driver answers, because a build with nowhere to put
     * the run is not the page's problem - it is one more box with no way out. */
    bool (*offer_text)(const char *utf8);

    /* A picture a page can show, or nothing. cf_image paints a texture the backend issued,
     * and issuing one is the driver's act rather than a page's: a build with no device, or
     * one that uploaded nothing, leaves this NULL and the page says so instead of painting a
     * box over whatever the last run left in the slot. */
    const cf_image_content *image;

    /* The faces the driver opened, and the stacks that walk them. Filled by
     * site_view_bind; nobody else decides whether a stack has fonts. */
    cf_font fonts[SITE_FACE_COUNT];
    cf_text_stack faces[SITE_FACE_COUNT];
} site_view;

/*
 * Fills the boxes and the tones from the design system over the fonts the caller
 * opened - one per face, at `site_face_point`, because a font carries its size
 * and no layer above the backend resizes one. The handles are borrowed: whoever
 * opened them keeps them open for the run and closes them after it, and a face
 * whose font did not open simply walks no glyphs, which paints no text rather
 * than a wrong one.
 */
static inline void site_view_bind(site_view *view, const cf_font *fonts) {
    const cf_theme *theme = cf_theme_default();

    view->surface = theme->page;
    view->chrome = theme->bar;
    view->prose = theme->ink;
    view->aside = theme->muted;
    view->edge = theme->body.border_color;
    view->selection = theme->variants[CF_ROLE_FIELD].focused.selection;

    /*
     * A code panel is a dark box on a light page, and no slot of a theme answers
     * that: cf_theme carries the boxes a *control* paints - a field, a card, a
     * bar - and a code block is prose furniture, not a widget family. So the
     * panel takes the accent's own tone where the theme states one, which is
     * every box on the page that is already dark, and the neutral that tone is
     * made of where it does not. If wanting a panel becomes wanting a slot, the
     * slot is appended - a MINOR - and this is the only line that goes away.
     */
    view->panel = theme->body;
    view->panel.background = theme->variants[CF_ROLE_BUTTON].base.background.present
                                 ? theme->variants[CF_ROLE_BUTTON].base.background
                                 : (cf_opt_color){.present = true, .value = CF_COLOR(23, 23, 23)};
    view->panel.border = site_pad(0.0f);
    view->panel.border_color = view->panel.background;
    view->panel.padding = site_pad(PANEL_PADDING);
    view->panel.row_gap = CF_PT(PANEL_LINE_GAP);
    view->on_panel = theme->on_ink;
    view->on_accent = theme->on_ink;

    /* Nothing here has a device to ask for a texture; whoever has one says so after binding. */
    view->image = NULL;

    /* The stacks, one font each: a docs page has one family for prose and one for
     * code, so a run neither can draw is a font the fetch skipped rather than a
     * glyph the page wanted and did not have. */
    for (uint32_t i = 0u; i < SITE_FACE_COUNT; ++i) {
        view->fonts[i] = fonts[i];
        view->faces[i] = (cf_text_stack){.fonts = &view->fonts[i],
                                         .count = view->fonts[i].ops != NULL ? 1u : 0u};
    }
}

#endif
