#ifndef CF_EXAMPLES_SITE_SELECT_H
#define CF_EXAMPLES_SITE_SELECT_H

/*
 * Taking hold of the words on the page.
 *
 * A canvas paints words and keeps none of them, so a browser has nothing to select: no
 * highlight, no Ctrl+C, no find-in-page. The site answers the way a browser would if it
 * could see these runs - it works out which run the hand closed on, where in it the point
 * stands, and bands the bytes between the two - so a reader sees what they are holding and
 * the platform is given the same bytes.
 *
 * A drag is not obliged to stop at the run it started in, and a reader who pulls from a heading
 * down into the paragraph under it means both. The page's runs have an order - the semantic walk's,
 * which is the reading order the page was built in - so a span is measured between two places in it
 * and every run between them is banded whole. A rectangle that merely overlaps says otherwise.
 *
 * Which run a press meant is a question about this document, so it is answered here.
 * Whether a build can hand the bytes to anything is a question about the platform, so it
 * goes through the two doors the driver chose: the clipboard pair, which a build with a
 * desktop has, and the browser's own editable box, which a build without one answers false
 * to. Either can be missing and the selection still shows.
 *
 * The band is painted by the text itself rather than by a shape laid over it: the framework
 * already draws a selection under the glyphs for a field, and a page that drew its own
 * rectangle would have to know where every line of a paragraph ends - which is the text
 * layer's answer and not the page's.
 *
 * `static inline` and in a header because two translation units build this document and
 * must build the same one.
 */

#include <string.h>

#include "cf/event.h"
#include "cf/node.h"
#include "cf/text.h"

#include "tokens.h"

/* The block a press leaves behind, under this one key. */
#define SITE_WORDS_KEY "cf/site/words"

/* How many bytes of a run are kept to identify it, and how many are handed to the platform
 * when the reader lets go. One is a guard against a recycled address and the other a
 * buffer on a stack: a span longer than the second is offered up to its last whole
 * character, which is more words than anyone drags. */
#define SITE_STAMP_BYTES 32u
#define SITE_OFFER_BYTES 1024u

/* How many lines of one run a drag is measured across. The prose of this site breaks into
 * far fewer at any width a window can be, and a run longer than the table is placed by the
 * lines it filled rather than by the ones past them. */
#define SITE_ROWS 64u

/* How many runs one span bands. A drag covering more is cut at the end the hand has not reached
 * yet, which is what the next move would add. */
#define SITE_SPAN_RUNS 32u

/* No run of the page, for a walk that looked for one and did not find it. */
#define SITE_NO_RUN 0xFFFFFFFFu

/*
 * One run a span covers, and the part of it that is covered.
 *
 * `chars` is how a box is found again: `site_text` asks with the bytes it was declared with
 * and is told which of them to band. Only the two ends of a span are cut; the middle is whole.
 */
typedef struct site_band {
    const char *chars;
    uint32_t length;
    uint32_t from;
    uint32_t to;
} site_band;

/*
 * What a press chose, kept whole in one block.
 *
 * The run the hand closed on is named by the address its bytes stood at, the length they run
 * to and the first bytes themselves. An address is all a rebuild has to offer - a text box is
 * cut from the frame's own arena, so the box one frame declared is gone before the next can
 * point at it - and the pair after it is what stops a recycled address from naming a different
 * sentence. Two paragraphs spelled identically are one run to this record, which is the
 * cost of naming words by what they say rather than by a key each of them would have to
 * carry on a page that declares a thousand boxes.
 */
typedef struct site_words {
    cf_ctx *ctx;           /* the frame's owner, handed over once per build */
    const site_view *view; /* the tones and the two doors to the platform */
    const char *run;       /* the bytes the run the press closed on was declared with */
    uint32_t length;
    char stamp[SITE_STAMP_BYTES];
    uint32_t from; /* where in that run the hand came down, and never moves from */
    /* Every run the span covers, in reading order: one band is a drag inside the run it started
     * in, more is one that crossed into the blocks around it. */
    site_band bands[SITE_SPAN_RUNS];
    uint32_t count;
    bool held; /* a hand is on the page and has not let go */
} site_words;

/* The block, or NULL for a frame that cannot grow the store. A frame that cannot get it
 * paints no band and offers nothing, which is what a page out of room does to everything
 * else it declares. */
static inline site_words *site_words_of(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, SITE_WORDS_KEY), sizeof(site_words));
}

/*
 * Whether the box a build is declaring is in the span, and which bytes of it are.
 *
 * The guard before the loop is the anchor's own: the runs were banded off the frame that last
 * measured them, so if the pressed sentence no longer stands where it was taken from, the page
 * under the span is not the page the hand closed on.
 */
static inline bool site_marks(cf_ctx *ctx, const char *chars, uint32_t *from, uint32_t *to) {
    const site_words *const words = site_words_of(ctx);
    const uint32_t kept =
        words != NULL && words->length < SITE_STAMP_BYTES ? words->length : SITE_STAMP_BYTES;

    if (words == NULL || words->count == 0u || words->run == NULL ||
        memcmp(words->stamp, words->run, kept) != 0) {
        return false;
    }

    for (uint32_t i = 0u; i < words->count; ++i) {
        const site_band *const band = &words->bands[i];

        if (chars == band->chars && strlen(chars) == band->length) {
            *from = band->from;
            *to = band->to;

            return *from != *to;
        }
    }

    return false;
}

/*
 * The text a box laid, for a box a reader could take words from - and NULL for one they cannot.
 *
 * A group, a panel and a control's own box lay no text of their own. A field's words are left
 * out on purpose: they are what the reader typed rather than what the page says.
 */
static inline const cf_text_content *site_laid(cf_ctx *ctx, const cf_semantic *node) {
    if (node->value.length == 0u || (node->actions & (uint32_t)CF_SEMANTIC_SET_VALUE) != 0u) {
        return NULL;
    }

    const cf_tree *tree = cf_frame_tree(ctx);

    if (tree == NULL || tree->measures == NULL || tree->measure_data == NULL ||
        node->slot >= tree->node_count || tree->measures[node->slot] != cf_text_measure) {
        return NULL;
    }

    return tree->measure_data[node->slot];
}

/*
 * Where the two ends of a span stand, counted in the order the page reads its runs.
 *
 * The semantic walk visits children after their parent, so the last run holding the point is the
 * one under the pointer rather than the column around it. A run's place in the count is what makes
 * two of them one selection: everything between the ends is in it whether the pointer passed over
 * it or not, which is what reading order means.
 */
typedef struct site_hold {
    cf_ctx *ctx;
    const site_words *words; /* so the run the press closed on can be found again */
    cf_point at;
    const cf_text_content *content; /* the text under the point, and where in its bytes it is */
    uint32_t offset;
    uint32_t runs;   /* how many runs the walk has passed */
    uint32_t focus;  /* which one of them the point stands in */
    uint32_t anchor; /* and which one the press closed on */
    bool on_control;
} site_hold;

/* Whether the run the walk reached is the sentence the hand closed on: how far its bytes run and
 * the first of them again, which is all a rebuild keeps of a run. */
static inline bool site_is_pressed(const site_words *words, cf_string text) {
    const uint32_t kept = words->length < SITE_STAMP_BYTES ? words->length : SITE_STAMP_BYTES;

    return text.length == words->length && memcmp(words->stamp, text.chars, kept) == 0;
}

static inline void site_hold_visit(const cf_semantic *node, void *user_data) {
    site_hold *const hold = user_data;
    const bool under = node->rect.x <= hold->at.x && hold->at.x < node->rect.x + node->rect.width &&
                       node->rect.y <= hold->at.y && hold->at.y < node->rect.y + node->rect.height;

    /* A press on a row of the list lands on a control, and the words of a control are the control's
     * - the reader pressed to do a thing, not to take it. The box carrying the handler is the
     * button around the words, so the test is made for every box holding the point. */
    if (under && (node->actions &
                  ((uint32_t)CF_SEMANTIC_ACTIVATE | (uint32_t)CF_SEMANTIC_SET_VALUE)) != 0u) {
        hold->on_control = true;
    }

    const cf_text_content *const content = site_laid(hold->ctx, node);

    if (content == NULL) {
        return;
    }

    /* Every run the page reads, in order: the two ends of a span are places in this count. */
    const uint32_t index = hold->runs++;

    if (site_is_pressed(hold->words, content->text)) {
        hold->anchor = index;
    }

    if (!under || content->stack.count == 0u || content->stack.fonts == NULL ||
        content->stack.fonts[0].ops == NULL) {
        return;
    }

    const cf_rect *box = cf_frame_rect(hold->ctx, node->slot);

    if (box == NULL) {
        return;
    }

    const float line_height =
        content->stack.fonts[0].ops->metrics(content->stack.fonts[0].handle).line_height;

    /* A run of this site states no padding and no border, so the box the frame laid is the
     * measure the lines were walked in and the edge the first glyph stands on. */
    const float wrap = box->width;
    cf_text_line lines[SITE_ROWS];
    const uint32_t walked = cf_text_lines(content, wrap, lines, SITE_ROWS);
    const uint32_t count = walked < SITE_ROWS ? walked : SITE_ROWS;

    if (count == 0u || line_height <= 0.0f || wrap <= 0.0f) {
        return;
    }

    uint32_t row = (uint32_t)((hold->at.y - box->y) / line_height);

    if (row >= count) {
        row = count - 1u;
    }

    hold->content = content;
    hold->offset = cf_text_offset_at(content, &lines[row], hold->at.x - box->x);
    hold->focus = index;
}

/* The run the point closed on, if the page has one to give. */
static inline bool site_grab(site_words *words, cf_point at) {
    site_hold hold = {.ctx = words->ctx,
                      .words = words,
                      .at = at,
                      .content = NULL,
                      .offset = 0u,
                      .runs = 0u,
                      .focus = SITE_NO_RUN,
                      .anchor = SITE_NO_RUN};

    cf_semantic_visit(words->ctx, site_hold_visit, &hold);

    words->held = false;
    words->count = 0u;
    words->run = NULL;
    words->length = 0u;
    words->from = 0u;

    /* A press that found no run - on the field behind the prose, or on a control - drops the band
     * the way a click in an empty margin does. */
    if (hold.content == NULL || hold.on_control) {
        return false;
    }

    words->run = hold.content->text.chars;
    words->length = hold.content->text.length;
    words->from = hold.offset;
    memcpy(words->stamp, words->run,
           words->length < SITE_STAMP_BYTES ? words->length : SITE_STAMP_BYTES);
    words->held = true;

    /* Closing on a run has taken no words yet, so the span the press leaves is the run it closed
     * on, empty. The drag is what fills it. */
    words->bands[0] = (site_band){words->run, words->length, hold.offset, hold.offset};
    words->count = 1u;

    return true;
}

/*
 * The runs between the two ends of a span, written down.
 *
 * The page is walked a second time to band what the first walk only counted, because the order has
 * to be walked again to be cut. Only the covered runs are stored, so the record is a table of a
 * span rather than a table of the document.
 */
typedef struct site_fill {
    cf_ctx *ctx;
    uint32_t anchor; /* the run the press closed on, and the byte the hand came down on in it */
    uint32_t anchor_at;
    uint32_t focus; /* the run the hand has reached, and the byte it stands on in it */
    uint32_t focus_at;
    uint32_t runs;
    site_words *words;
} site_fill;

static inline void site_fill_visit(const cf_semantic *node, void *user_data) {
    site_fill *const fill = user_data;
    const cf_text_content *const content = site_laid(fill->ctx, node);

    if (content == NULL) {
        return;
    }

    const uint32_t index = fill->runs++;
    const uint32_t low = fill->anchor < fill->focus ? fill->anchor : fill->focus;
    const uint32_t high = fill->anchor < fill->focus ? fill->focus : fill->anchor;

    if (index < low || index > high || fill->words->count >= SITE_SPAN_RUNS) {
        return;
    }

    /* Whichever way the hand travelled, the run the press closed on is covered from where it came
     * down and the run the hand reached is covered up to where it stands. Any other run in between
     * is covered whole. */
    uint32_t from = index == fill->anchor ? fill->anchor_at : 0u;
    uint32_t to = index == fill->focus ? fill->focus_at : content->text.length;

    /* And where both ends are the same run, the band is the bytes between them, whichever of the
     * two the hand got to first. */
    if (from > to) {
        const uint32_t swap = from;
        from = to;
        to = swap;
    }

    fill->words->bands[fill->words->count] =
        (site_band){content->text.chars, content->text.length, from, to};
    fill->words->count++;
}

/*
 * Extending the span to where the hand has got to, across whatever the page has in between.
 *
 * A point standing in nothing - over the gap between two blocks, past the edge of the pane -
 * leaves the span where it was, the way a hand that travels out of the words it started in does.
 */
static inline void site_extend(site_words *words, cf_point at) {
    site_hold hold = {.ctx = words->ctx,
                      .words = words,
                      .at = at,
                      .content = NULL,
                      .offset = 0u,
                      .runs = 0u,
                      .focus = SITE_NO_RUN,
                      .anchor = SITE_NO_RUN};

    cf_semantic_visit(words->ctx, site_hold_visit, &hold);

    /* The run the press closed on has to still be on the page: a route that changed under the hand
     * put its sentences elsewhere. */
    if (hold.content == NULL || hold.anchor == SITE_NO_RUN) {
        return;
    }

    site_fill fill = {.ctx = words->ctx,
                      .anchor = hold.anchor,
                      .anchor_at = words->from,
                      .focus = hold.focus,
                      .focus_at = hold.offset,
                      .runs = 0u,
                      .words = words};

    words->count = 0u;
    cf_semantic_visit(words->ctx, site_fill_visit, &fill);

    /* The band belongs to the frames ahead, and a hand that stops moving over a page that has to
     * follow it is a page the shell's idle rule cannot see: only the ask puts a frame on screen. */
    cf_request_frame(words->ctx);
}

/*
 * The bytes the span covers, as the two doors want them.
 *
 * Both are handed the same joined run, the blocks between the ends put a newline apart: a reader
 * who dragged a heading and the paragraph under it wants the two lines they were, not one word
 * where a sentence ended. The clipboard copies what it is given into a block of its own, so a
 * buffer on the way out is safe to hand over, and the browser's box gets the same bytes terminated
 * and ending at a whole character - half a scalar arrives as a replacement glyph nobody wrote.
 *
 * A press that never dragged has nothing between its ends, which is not a thing to copy: the
 * desktop is given nothing and the browser is offered the whole run.
 */
static inline void site_offer(const site_words *words) {
    const cf_clipboard *const clipboard = cf_clipboard_of(words->ctx);

    if ((clipboard == NULL || clipboard->write == NULL) && words->view->offer_text == NULL) {
        return;
    }

    char joined[SITE_OFFER_BYTES];
    uint32_t taken = 0u;

    for (uint32_t i = 0u; i < words->count && taken < SITE_OFFER_BYTES - 1u; ++i) {
        const site_band *const band = &words->bands[i];
        const uint32_t covered = band->to - band->from;

        if (covered == 0u) {
            continue;
        }

        if (taken != 0u) {
            joined[taken++] = '\n';
        }

        const uint32_t room = SITE_OFFER_BYTES - 1u - taken;
        const uint32_t bytes = covered < room ? covered : room;

        memcpy(joined + taken, band->chars + band->from, bytes);
        taken += bytes;
    }

    while (taken > 0u && ((unsigned char)joined[taken - 1u] & 0xC0u) == 0x80u) {
        --taken;
    }

    if (taken == 0u) {
        if (words->view->offer_text != NULL && words->run != NULL) {
            words->view->offer_text(words->run);
        }

        return;
    }

    joined[taken] = '\0';

    if (clipboard != NULL && clipboard->write != NULL) {
        clipboard->write(clipboard->user_data, (cf_string){joined, taken});
    }

    if (words->view->offer_text != NULL) {
        words->view->offer_text(joined);
    }
}

/*
 * The one pointer handler the prose is held by.
 *
 * Only the left button closes on words: a middle press is the pane's glide and a right one
 * is nobody's, and taking either would leave the page under the hand stuck. A move and a
 * release name no button at all, so both are read from the session the press opened.
 *
 * The hand is held without stopping the press, so the page still hears it; and a press that
 * found no run holds nothing, which is what lets a button under the pointer still get the
 * release that clicks it.
 */
static inline void site_words_press(cf_event *event, void *user_data) {
    site_words *const words = user_data;

    if (words == NULL || words->ctx == NULL || words->view == NULL) {
        return;
    }

    switch (event->type) {
    case CF_EVENT_POINTER_DOWN:
        if (event->button == (uint32_t)CF_POINTER_BUTTON_LEFT &&
            site_grab(words, event->position)) {
            cf_capture(event);
        }

        return;

    case CF_EVENT_POINTER_MOVE:
        if (words->held) {
            site_extend(words, event->position);
        }

        return;

    case CF_EVENT_POINTER_UP:
    case CF_EVENT_POINTER_CANCEL:
        if (!words->held) {
            return;
        }

        words->held = false;
        site_offer(words);

        return;

    default:
        return;
    }
}

#endif
