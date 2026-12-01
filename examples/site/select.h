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

/* How many bytes of a run are kept to identify it, and how many are handed to the browser
 * when the reader lets go. One is a guard against a recycled address and the other a
 * buffer on a stack: a paragraph longer than the second is offered up to its last whole
 * character, which is more words than anyone drags. */
#define SITE_STAMP_BYTES 32u
#define SITE_OFFER_BYTES 1024u

/* How many lines of one run a drag is measured across. The prose of this site breaks into
 * far fewer at any width a window can be, and a run longer than the table is placed by the
 * lines it filled rather than by the ones past them. */
#define SITE_ROWS 64u

/*
 * What a press chose, kept whole in one block.
 *
 * The run is named by the address its bytes stood at, the length they run to and the first
 * bytes themselves. An address is all a rebuild has to offer - a text box is cut from the
 * frame's own arena, so the box one frame declared is gone before the next can point at
 * it - and the pair after it is what stops a recycled address from naming a different
 * sentence. Two paragraphs spelled identically are one run to this record, which is the
 * cost of naming words by what they say rather than by a key each of them would have to
 * carry on a page that declares a thousand boxes.
 */
typedef struct site_words {
    cf_ctx *ctx;           /* the frame's owner, handed over once per build */
    const site_view *view; /* the tones and the two doors to the platform */
    const char *run;       /* the bytes the chosen run was declared with */
    uint32_t length;
    char stamp[SITE_STAMP_BYTES];
    uint32_t from;
    uint32_t to;
    bool held; /* a hand is on the page and has not let go */
} site_words;

/* The block, or NULL for a frame that cannot grow the store. A frame that cannot get it
 * paints no band and offers nothing, which is what a page out of room does to everything
 * else it declares. */
static inline site_words *site_words_of(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, SITE_WORDS_KEY), sizeof(site_words));
}

/*
 * Whether the run declared with these bytes is the one being held, and which offsets of it
 * are. `site_text` asks for every box it declares, so the answer has to be cheap when it is
 * no: three comparisons before a run is dismissed.
 */
static inline bool site_marks(cf_ctx *ctx, const char *chars, uint32_t *from, uint32_t *to) {
    const site_words *const words = site_words_of(ctx);

    if (words == NULL || words->run == NULL || chars != words->run ||
        strlen(chars) != words->length ||
        memcmp(words->stamp, chars,
               words->length < SITE_STAMP_BYTES ? words->length : SITE_STAMP_BYTES) != 0) {
        return false;
    }

    *from = words->from < words->to ? words->from : words->to;
    *to = words->from < words->to ? words->to : words->from;

    return *from != *to;
}

/*
 * The run a point stands in, the box it was laid in, and where in the bytes the point is.
 *
 * The walk is the semantic tree's, for the one thing the frame's arrays cannot answer on
 * their own: which box the reader meant. A press on a row of the list lands on a control,
 * and the words of a control are the control's - the reader pressed to do a thing, not to
 * take it - so `on_control` says to leave the run alone. The walk visits children after
 * their parent, so the last labelled run holding the point is the one under the pointer
 * rather than the column around it, and its slot is this frame's, which is the handle the
 * measured text is reached by.
 */
typedef struct site_run {
    cf_ctx *ctx;
    cf_point at;
    const cf_text_content *content;
    uint32_t offset;
    bool on_control;
} site_run;

static inline void site_run_hold(const cf_semantic *node, void *user_data) {
    site_run *const run = user_data;

    if (!(node->rect.x <= run->at.x && run->at.x < node->rect.x + node->rect.width &&
          node->rect.y <= run->at.y && run->at.y < node->rect.y + node->rect.height)) {
        return;
    }

    if ((node->actions & ((uint32_t)CF_SEMANTIC_ACTIVATE | (uint32_t)CF_SEMANTIC_SET_VALUE)) !=
        0u) {
        run->on_control = true;
    }

    if (node->value.length == 0u) {
        return;
    }

    const cf_tree *tree = cf_frame_tree(run->ctx);
    const cf_rect *box = cf_frame_rect(run->ctx, node->slot);

    if (tree == NULL || tree->measures == NULL || tree->measure_data == NULL ||
        node->slot >= tree->node_count || tree->measures[node->slot] != cf_text_measure ||
        box == NULL) {
        return;
    }

    const cf_text_content *content = tree->measure_data[node->slot];

    if (content == NULL || content->stack.count == 0u || content->stack.fonts == NULL ||
        content->stack.fonts[0].ops == NULL) {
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

    uint32_t row = (uint32_t)((run->at.y - box->y) / line_height);

    if (row >= count) {
        row = count - 1u;
    }

    run->content = content;
    run->offset = cf_text_offset_at(content, &lines[row], run->at.x - box->x);
}

/* The run the point closed on, if the page has one to give. */
static inline bool site_grab(site_words *words, cf_point at) {
    site_run run = {.ctx = words->ctx, .at = at, .content = NULL, .offset = 0u};

    cf_semantic_visit(words->ctx, site_run_hold, &run);

    words->held = false;
    words->run = NULL;
    words->length = 0u;

    /* A press that found no run - on the field behind the prose, or on a control - drops
     * the band the way a click in an empty margin does. */
    if (run.content == NULL || run.on_control) {
        return false;
    }

    words->run = run.content->text.chars;
    words->length = run.content->text.length;
    words->from = run.offset;
    words->to = run.offset;
    memcpy(words->stamp, run.content->text.chars,
           words->length < SITE_STAMP_BYTES ? words->length : SITE_STAMP_BYTES);
    words->held = true;

    return true;
}

/*
 * Extending the band to where the hand has got to, inside the run it closed on.
 *
 * Crossing into the next paragraph would need a record of two runs and the space between
 * them, which is more document than a reader drags across; a hand that travels out of the
 * run it started leaves the band where it was rather than following into nothing.
 */
static inline void site_extend(site_words *words, cf_point at) {
    site_run run = {.ctx = words->ctx, .at = at, .content = NULL, .offset = 0u};

    cf_semantic_visit(words->ctx, site_run_hold, &run);

    if (run.content == NULL || run.content->text.chars != words->run ||
        run.content->text.length != words->length) {
        return;
    }

    words->to = run.offset;

    /* The band belongs to the frames ahead, and a hand that stops moving over a page that
     * has to follow it is a page the shell's idle rule cannot see: only the ask puts a
     * frame on screen. */
    cf_request_frame(words->ctx);
}

/*
 * The bytes the drag covers, as the two doors want them.
 *
 * The clipboard takes a run with a length, so the exact selection reaches the desktop from
 * the run's own buffer with nothing copied. The browser's box takes a terminated string, so
 * the same bytes are cut into a buffer on the way, ending at a whole character: half a
 * scalar arrives as a replacement glyph nobody wrote. A press that never dragged offers the
 * whole run, which is what made a paragraph copyable before there was a band to aim with.
 */
static inline void site_offer(const site_words *words) {
    const uint32_t from = words->from < words->to ? words->from : words->to;
    const uint32_t to = words->from < words->to ? words->to : words->from;
    const uint32_t length = to - from;
    const cf_clipboard *clipboard = cf_clipboard_of(words->ctx);

    if (length != 0u && clipboard != NULL && clipboard->write != NULL) {
        clipboard->write(clipboard->user_data, (cf_string){words->run + from, length});
    }

    if (words->view->offer_text == NULL) {
        return;
    }

    if (length == 0u) {
        words->view->offer_text(words->run);

        return;
    }

    char offered[SITE_OFFER_BYTES];
    uint32_t taken = length < SITE_OFFER_BYTES - 1u ? length : SITE_OFFER_BYTES - 1u;

    memcpy(offered, words->run + from, taken);

    while (taken > 0u && ((unsigned char)offered[taken - 1u] & 0xC0u) == 0x80u) {
        --taken;
    }

    offered[taken] = '\0';
    words->view->offer_text(offered);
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
