#ifndef CF_TEXT_H
#define CF_TEXT_H

#include "cf/base.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * U+2026 closes a capped walk's last line: a fixed codepoint keeps the
 * ellipsis a property of the layer instead of a string every caller carries.
 */
#define CF_ELLIPSIS 0x2026u

/* The vertical rhythm of a walk's lines: one line advances by line_height,
 * so n remaining lines want n times it. */
typedef struct cf_text_metrics {
    float line_height;
} cf_text_metrics;

/*
 * What a walk reads a font through. Measuring never rasterizes: the pen
 * distance per glyph, the line rhythm and whether a codepoint can be drawn
 * at all are the whole contract, so a headless test answers through the
 * same table a real font backend does.
 */
typedef struct cf_text_ops {
    cf_text_metrics (*metrics)(void *font);
    /* The pen distance drawing `codepoint` after `previous` moves by,
     * kerning included. A run's first codepoint arrives with previous 0,
     * and so does the first glyph after a font switch or a line break. */
    float (*advance)(void *font, uint32_t codepoint, uint32_t previous);
    /* False when this font cannot draw the codepoint. */
    bool (*has_glyph)(void *font, uint32_t codepoint);
} cf_text_ops;

/*
 * One face a walk measures with: the metrics the host opened, and the table to read them through.
 * The host owns the face and decides when it goes; a walk borrows it for the call and keeps no copy
 * of its own. A renderer that defers its drawing is the one caller that has to hold on - it retains
 * the face until the frame it drew into has been submitted, which is the rule cf_font_sdl_close in
 * "cf/backend.h" is written against. A cf_font with no table answers nothing, so a page naming one
 * shows blanks rather than reading through bytes that are no longer a face.
 */
typedef struct cf_font {
    void *handle;
    const cf_text_ops *ops;
} cf_font;

/*
 * The fonts one walk reads through, primary first, borrowed rather than owned for as long as any
 * page measured through them may be measured again. Where a face cannot draw a character the next
 * one that can takes all of it - the letter together with the marks written on it, the joined
 * family, the two indicator letters that make a flag - because a face that drew only half of one
 * would place its marks where no mark belongs. Only a stack that holds no face able to cover the
 * whole character falls back to the face its base needs, so a rare mark may go uninked while the
 * letter under it stays readable. Kerning holds inside a run and gives way only where the switch
 * splits a pair.
 */
typedef struct cf_text_stack {
    const cf_font *fonts;
    uint32_t count;
} cf_text_stack;

/*
 * Which way a walk's paragraph travels. A form that shows text written to the left leaves the
 * field at its zero - the direction every walk laid before this enum existed - and a page that
 * shows Arabic or Hebrew sets the other one so its lines begin at the right edge and the Latin
 * or digits inside them stay readable in their own order.
 */
typedef enum cf_text_direction { CF_TEXT_LTR, CF_TEXT_RTL } cf_text_direction;

/*
 * The text a node measures: measure_data points at one of these when the
 * node's measure slot is cf_text_measure. A line breaks at a space, after
 * a hyphen or an east-asian glyph, and where the text itself forces one;
 * the spaces a break leaves at a line's edges are trimmed, not counted.
 * A cut is never made inside a character, so a letter keeps the marks written on it and a joined
 * family keeps its joiner - the boundaries cf_text_next_cluster names are the ones the walk uses.
 */
typedef struct cf_text_content {
    cf_text_stack stack;
    cf_string text;
    cf_opt_u32 max_lines; /* absent: as many lines as the text breaks into */
    bool ellipsis;        /* a capped walk closes its last line with U+2026 */
    /*
     * The byte offset a caret stands at, and the offset a selection runs back
     * to: both are the editor's state, and a box that paints text for something
     * other than an editor leaves them absent. A caret the text does not hold is
     * clamped to its end. The band is the pair, in whichever order they came:
     * `mark` equal to `caret` selects nothing and lays no band down.
     */
    cf_opt_u32 caret;
    cf_opt_u32 mark;
    /*
     * The run an input method is still deciding, as offsets into the text above: the
     * pair the paint draws under, with a tone of its own (cf_style.marked) because a
     * reader needs to see that these bytes are not settled yet. A box with nothing
     * composing leaves them absent and lays nothing. The run is part of the text the
     * frame lays - it takes room, it breaks lines, the walk slides to hold the caret
     * after it - and the editor holding it decides what an offset of its value means,
     * which is why the value a build reads does not carry these bytes.
     */
    cf_opt_u32 marked_from;
    cf_opt_u32 marked_to;
    /*
     * Only the text's own breaks end a line: nothing wraps, so a walk too wide
     * for its box reports the width it wants rather than the lines it would fit.
     * An editor needs the one behavior and a paragraph the other.
     */
    bool nowrap;
    /*
     * The direction the paragraph travels in. It moves the order a line's runs are
     * drawn in and the edge a line's ink begins from, and nothing else: the bytes
     * stay in the order they were written, the widths stay the widths the measure
     * paid for, and an offset is still an offset into the same text. That is what
     * lets a translated page flip its direction without the layout under it moving.
     */
    cf_text_direction direction;
} cf_text_content;

/*
 * The measure slot's text implementation. Min content is the widest run
 * between break opportunities - and, for a walk that refuses to wrap, the
 * whole of its widest line, since nothing bounds it tighter than itself;
 * max content is the widest line the text's own breaks leave; a definite
 * offered width wraps the text into the lines that fit it, capped by
 * max_lines and closed with the ellipsis when the content says so. The
 * answer's height counts the lines that remain, at the primary font's
 * line_height.
 */
cf_size cf_text_measure(void *content, cf_available available, cf_intrinsic kind);

/*
 * One line a walk laid: the line's own bytes inside the content's text, the
 * width its glyphs measure, and whether the walk closed it with the
 * ellipsis. The bytes borrow the content's, so they live as long as the
 * content's text does.
 */
typedef struct cf_text_line {
    cf_string text;
    float width;
    bool ellipsis;
} cf_text_line;

/*
 * The lines a definite width wraps the content into - the same walk
 * cf_text_measure answers from, so paint places exactly what measure
 * counted. Lines fill `out` up to `capacity`; the count returned is how
 * many the walk laid out altogether, so a caller that sized its buffer
 * from the measure's height can trust the count over the fill.
 */
uint32_t cf_text_lines(const cf_text_content *content, float max_width, cf_text_line *out,
                       uint32_t capacity);

/*
 * A stretch of a laid line that one font draws in one direction: its bytes, the pen distance
 * from the line's left edge where they stand, the width they measure, and the font that measured
 * them. The bytes point inside the line, so they live as long as the line's do.
 */
typedef struct cf_text_run {
    cf_font font;
    cf_string text;
    float x;
    float width;
    /* True of the stretch that closes a capped walk. The sign is not in the text, so a run
     * that carries nothing else arrives with no bytes and a width all the same. */
    bool ellipsis;
    /* True when the run's letters travel to the left, so its first byte stands at its right
     * edge. A renderer that shapes hands the bytes to the shaper with that direction; one that
     * blits glyph by glyph steps from the right. `x` and `width` already account for the order,
     * so a renderer that ignores the flag still puts the run in the right place - it draws the
     * letters inside it the wrong way round. */
    bool rtl;
} cf_text_run;

/*
 * The runs a laid line is drawn from, handed to `visit` in the order the pen travels them -
 * which for a line of one direction is the order the bytes were written in, and for a line that
 * mixes directions is the order a reader meets them in from the line's left edge. Where the
 * stack's first face cannot draw a character the next one that covers all of it takes the whole
 * character, and the run ends there - so a run never opens or closes inside one character, the
 * widths add up to the line's own width, and a renderer draws every character with the face whose
 * advance placed it rather than with the primary's. That is what makes a run safe to hand to a
 * shaper as one piece of text: its bytes are a whole number of characters, and the face named with
 * them is the one asked for each of them. A run also ends where the direction it travels in
 * changes, which is what gives each stretch the flag above and the line its visual order. Kerning
 * holds inside a run
 * and gives way across its edge, which is the rule the walk measured with: the distance a
 * letter stands from its line's edge is the same answer here and in cf_text_caret_x, because
 * both read the same fonts in the same order.
 *
 * Nothing is allocated, so a walk that is out of room can stop mid-line. A line this content
 * never laid, a stack with no usable font and a run of no bytes all visit nothing.
 */
void cf_text_each_run(const cf_text_content *content, const cf_text_line *line,
                      void (*visit)(void *user_data, const cf_text_run *run), void *user_data);

/*
 * The pen distance from a laid line's left ink edge to a byte offset of the
 * content's own text, clamped into the line: an offset the line does not hold
 * stands at one of its ends, because a caret that floats past the ink is a caret
 * in the wrong place. Zero for a line this content never laid.
 *
 * The distance is measured where the ink is, not along the bytes, so a line that
 * mixes directions answers the position a reader sees rather than the one a
 * `strlen` would count to. An offset between two stretches that travel different
 * ways stands on the edge they share - the one number both agree on - and an
 * offset before the first byte or past the last stands on the edge the paragraph
 * begins and ends at, which comes from its own direction rather than from the
 * stretch that happens to lie there.
 */
float cf_text_caret_x(const cf_text_content *content, const cf_text_line *line, uint32_t offset);

/*
 * The byte offset whose caret sits nearest a point along a laid line - the
 * inverse of the distance above, and the answer a click needs. A point before
 * the line's first glyph answers the offset it starts at and a point past its
 * last glyph answers the offset one beyond, so a click at the end of a word
 * lands after the word rather than inside it.
 *
 * A line that mixes directions is answered stretch by stretch: the point falls in
 * whichever stretch's interval holds it, and inside a stretch that travels left
 * the bytes are counted back from that stretch's right edge. A point landing
 * exactly on the edge two stretches share belongs to the stretch on its right, and
 * the offset it answers is the one that edge carries inside that stretch - the two
 * stretches agree on where the edge is and disagree on what stands there, which is
 * the one choice this inverse cannot make for a person who clicked on nothing.
 */
uint32_t cf_text_offset_at(const cf_text_content *content, const cf_text_line *line, float x);

/*
 * How far a box of `window` must slide a laid walk so the caret the content
 * states stays inside it: never negative, and no further than the caret at
 * the trailing edge - where the trailing edge is the direction the paragraph
 * travels, so an RTL walk answers for a caret that ran past the left. A walk
 * that states no caret, or one the window already holds, needs no slide and
 * answers zero - which is why a page of labels
 * paints exactly where it did before this function existed.
 *
 * The slide is derived from the caret rather than remembered, so an offset
 * that jumps back to the start of a long value brings the view back with it.
 * Both the paint walk and the widget that turns a click into an offset read
 * this answer, which is what lets a click land where the glyph it points at
 * was drawn.
 */
cf_point cf_text_scroll(const cf_text_content *content, const cf_text_line *lines, uint32_t count,
                        cf_size window);

/*
 * Where a laid row's ink begins, measured from the box's own content edge: the slide the walk's
 * caret demanded, applied the way the paragraph travels, and the room a right-to-left row leaves
 * over at the left so its ink ends at the band's right edge. `slide` is what cf_text_scroll
 * answered for the walk and `width` the row's own, so the answer is arithmetic and a page may ask
 * it once per row every frame. The paint lays a row's runs from this answer and a widget that turns
 * a click into an offset reads the same one, which is the whole reason a caret a person aimed at
 * and the glyph drawn there agree on a page that reads the other way. A left-to-right row answers
 * the slide alone.
 */
cf_point cf_text_place(const cf_text_content *content, cf_point slide, cf_size window, float width);

/* The line a byte offset falls on: the first whose ink reaches it, the last
 * when the offset sits past all of them, and zero lines for a walk of none. */
uint32_t cf_text_line_of(const cf_text_content *content, const cf_text_line *lines, uint32_t count,
                         uint32_t offset);

/*
 * The cluster boundaries beside a byte offset: `next` answers the first one past the
 * character standing at `offset`, `prev` the one that opens the character ending at
 * `offset`. A cluster is what a reader sees as one character - a letter with the
 * accents written onto it, a family of joined pictures, a flag from two indicator
 * letters - so these two are what an editor needs to move a caret and to delete: a
 * step never leaves a mark behind with nothing to sit on.
 *
 * The rule is Unicode's (UAX #29), bounded to what a form meets: a carriage return
 * keeps the line feed after it, a control stands alone, a combining mark, a
 * variation selector, a skin tone, the keycap sign and a tag character join what
 * they follow, a zero-width joiner ties a picture to the picture after it, and two
 * regional indicators make one flag. The classes are read from the block ranges in
 * src/text/cluster.c rather than the whole property table, so a Hangul syllable
 * built from jamo still comes apart in more than one step.
 *
 * An offset inside a cluster is treated as inside it: both answers land on the
 * cluster's own boundaries, so a caret a click placed between two pictures moves
 * whichever way the key goes. Neither answer steps off the buffer - an offset past
 * the end asks about the last character the text holds, and one at the front is
 * already a boundary - and a byte that decodes to nothing is a cluster of its own.
 */
uint32_t cf_text_next_cluster(cf_string text, uint32_t offset);
uint32_t cf_text_prev_cluster(cf_string text, uint32_t offset);

/*
 * The bytes a control moves out of the page and back in: what copy, cut and paste
 * carry between this program's buffers and whatever the host keeps beside it.
 *
 * The host owns the pair and decides where it reaches - a desktop clipboard, a
 * buffer inside the process, or nowhere. A context with no pair, or a pair whose
 * slots refuse, is a page whose fields still select and still type and simply move
 * nothing: a refusal is an answer rather than an error, and the widget that asked
 * has no better way to spend it than keeping its bytes.
 *
 * `read` fills `out` with up to `capacity` bytes of UTF-8 and answers the run it
 * wrote there, pointing into `out` rather than at a buffer of its own. Asked with
 * no buffer it answers the length alone, which is how a caller that wants the whole
 * run allocates for it once. Bytes past the capacity drop at the edge of a scalar,
 * so a reader that asked for less than the whole never sees half a character. A
 * clipboard with no text - empty, holding a picture, refused by the platform -
 * answers a run of none.
 *
 * `write` is handed the bytes the caller holds, borrowed for the call alone: a host
 * that keeps them copies them. False says they went nowhere.
 */
typedef struct cf_clipboard {
    cf_string (*read)(void *user_data, char *out, uint32_t capacity);
    bool (*write)(void *user_data, cf_string utf8);
    void *user_data;
} cf_clipboard;

#ifdef __cplusplus
}
#endif
#endif
