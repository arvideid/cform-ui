#include <float.h>

#include "bidi.h"
#include "cf/text.h"
#include "utf8.h"

/* The codepoints a walk reads as itself. */
#define SPACE 0x20u
#define HYPHEN 0x2Du
#define LINE_FEED 0x0Au
#define CARRIAGE_RETURN 0x0Du

static bool is_forced(uint32_t codepoint) {
    return codepoint == LINE_FEED || codepoint == CARRIAGE_RETURN;
}

/* A hyphen may end its line after itself, and so may an east-asian glyph:
 * CJK punctuation through unified ideographs, the compatibility ideographs,
 * the fullwidth forms. */
static bool breaks_after(uint32_t codepoint) {
    return codepoint == HYPHEN || (codepoint >= 0x2E80u && codepoint <= 0x9FFFu) ||
           (codepoint >= 0xF900u && codepoint <= 0xFAFFu) ||
           (codepoint >= 0xFF00u && codepoint <= 0xFF60u);
}

/* The walk carries the active font and the previous codepoint from glyph to
 * glyph; both lay down again where the font switches, since kerning across
 * a switch belongs to no font. */
typedef struct text_pen {
    const cf_font *font;
    uint32_t previous;
} text_pen;

/* The first font of the stack that draws the codepoint, or the primary when
 * none does: a glyph missing everywhere still advances the pen, by whatever
 * the primary says the hole costs. */
static const cf_font *font_of(const cf_text_stack *stack, uint32_t codepoint) {
    for (uint32_t at = 0u; at < stack->count; ++at) {
        if (stack->fonts[at].ops->has_glyph(stack->fonts[at].handle, codepoint)) {
            return &stack->fonts[at];
        }
    }
    return &stack->fonts[0];
}

/*
 * What one character costs the pen, and the pen it leaves behind.
 *
 * `before` is read rather than moved into, so a walk can price a character before it decides which
 * line the character stands on and commit the answer by assigning the pen back. `head` is the
 * distance of the character's first codepoint alone, the incoming kerning included: what a caret
 * walk that starts at the character's opening byte needs, since it adds the rest itself.
 *
 * One face draws a whole character. Where the stack's first face lacks one of its codepoints and a
 * later face has them all, that later face takes the character, so a mark and the letter written on
 * it travel in the same command - which is the only way a renderer that shapes can place the mark
 * where it belongs. When no face has the whole character, the face its base needs draws it: a hole
 * beside a letter is a worse failure than a letter drawn without one of its marks.
 */
typedef struct cluster_step {
    const cf_font *face;
    float width;
    float head;
} cluster_step;

static cluster_step step_cluster(const cf_text_stack *stack, const text_pen *before, cf_string text,
                                 uint32_t from, uint32_t to, text_pen *after) {
    const cf_font *face = NULL;

    for (uint32_t at = 0u; at < stack->count && face == NULL; ++at) {
        uint32_t here = from;

        while (here < to) {
            uint32_t next = here;
            if (!stack->fonts[at].ops->has_glyph(stack->fonts[at].handle,
                                                 utf8_decode_at(text, here, &next))) {
                break;
            }
            here = next;
        }
        if (here >= to) {
            face = &stack->fonts[at];
        }
    }

    uint32_t opened = from;
    if (face == NULL) {
        /* No face carries the whole character: the one its base needs draws what it can of it. */
        face = font_of(stack, utf8_decode_at(text, from, &opened));
    }

    text_pen pen = *before;
    cluster_step step = {.face = face, .width = 0.0f, .head = 0.0f};
    uint32_t at = from;

    while (at < to) {
        uint32_t next = at;
        const uint32_t codepoint = utf8_decode_at(text, at, &next);
        /* Kerning across a face change belongs to no face, and a character never crosses one. */
        const uint32_t previous = pen.font == face ? pen.previous : 0u;
        const float advance = face->ops->advance(face->handle, codepoint, previous);

        if (at == from) {
            step.head = advance;
        }
        step.width += advance;
        pen = (text_pen){.font = face, .previous = codepoint};
        at = next;
    }

    *after = pen;
    return step;
}

/* One line's answer: where the following line starts, one past the last
 * byte that carries ink, and the width the line shows. */
typedef struct line_scan {
    uint32_t next;
    uint32_t end;
    float width;
} line_scan;

/*
 * One line's greedy fit from `start` within `max_width`: the line ends at
 * the last space that fit, after a hyphen or east-asian glyph that fit, at
 * the text's own break, or after the last character that fit when no break
 * offers itself. `next` is where the next line starts; `width` is the
 * distance the line shows - everything through its last character that carried
 * ink, so the spaces a break would leave behind are not counted and the
 * spaces between words are. A space wider than the line hangs instead of
 * wrapping: only a character that carries ink can overflow. A `nowrap` scan keeps
 * none of those choices but the text's own break.
 *
 * A character is the unit this walk cuts between: a line never ends, and none
 * ever opens, inside one (UAX #14 §5.4 LB1). The character class comes from the
 * codepoint that opens it, since a mark says nothing about where a line may
 * end - only about where it may not.
 */
static line_scan scan_line(const cf_text_stack *stack, cf_string text, uint32_t start,
                           float max_width, bool nowrap) {
    float width = 0.0f;         /* everything the scan consumed, spaces included */
    float inked = 0.0f;         /* width through the last character that carried ink */
    uint32_t inked_end = start; /* one past the last byte that carried ink */
    uint32_t break_at = start;
    float break_width = 0.0f;
    uint32_t break_end = start;
    bool may_break = false;
    uint32_t at = start;
    text_pen pen = {0};

    while (at < text.length) {
        const uint32_t end = cf_text_next_cluster(text, at);
        uint32_t decoded = at;
        const uint32_t codepoint = utf8_decode_at(text, at, &decoded);
        text_pen stepped;
        const cluster_step step = step_cluster(stack, &pen, text, at, end, &stepped);

        if (is_forced(codepoint)) {
            return (line_scan){.next = end, .end = inked_end, .width = inked};
        }

        if (codepoint == SPACE) {
            break_at = at;
            break_width = inked;
            break_end = inked_end;
            may_break = true;
            width += step.width;
            pen = stepped;
            at = end;
            continue;
        }

        if (!nowrap && width + step.width > max_width) {
            if (may_break) {
                return (line_scan){.next = break_at, .end = break_end, .width = break_width};
            }
            if (inked > 0.0f) {
                return (line_scan){.next = at, .end = inked_end, .width = inked};
            }
            /* Nothing fits and nothing offers a break: the overflowing character
             * opens the line it is too wide for, whole. */
            return (line_scan){.next = end, .end = end, .width = step.width};
        }

        width += step.width;
        inked = width;
        inked_end = end;
        if (breaks_after(codepoint)) {
            /* The breaking character rides on the line it ends, spaces inside
             * it included. */
            break_at = end;
            break_width = width;
            break_end = end;
            may_break = true;
        }
        pen = stepped;
        at = end;
    }

    return (line_scan){.next = text.length, .end = inked_end, .width = inked};
}

/* The walk's last line redrawn to make room for the ellipsis: the glyphs
 * that fit beside it, then the ellipsis itself. */
static line_scan truncated_scan(const cf_text_content *content, uint32_t start, float max_width) {
    const cf_text_stack *stack = &content->stack;
    const cf_font *ellipsis = font_of(stack, CF_ELLIPSIS);
    const float ellipsis_width = ellipsis->ops->advance(ellipsis->handle, CF_ELLIPSIS, 0u);
    const float budget = max_width > ellipsis_width ? max_width - ellipsis_width : 0.0f;
    const line_scan scan = scan_line(stack, content->text, start, budget, false);
    return (line_scan){.next = scan.next, .end = scan.end, .width = scan.width + ellipsis_width};
}

/* The lines a walk lays out: how many remain, the widest of them, and
 * whether the cap closed the last one with the ellipsis. */
typedef struct text_extent {
    uint32_t lines;
    float widest;
    bool ellipsized;
} text_extent;

static text_extent walk_lines(const cf_text_content *content, float max_width, cf_text_line *out,
                              uint32_t capacity) {
    const cf_string text = content->text;
    const cf_text_stack *stack = &content->stack;
    const uint32_t limit = content->max_lines.present && content->max_lines.value < UINT32_MAX
                               ? content->max_lines.value
                               : UINT32_MAX;

    text_extent extent = {0u, 0.0f, false};
    float settled = 0.0f; /* the widest of the lines before the one pending */
    float pending = 0.0f; /* the last line's width, held until the walk knows what follows it */
    uint32_t offset = 0u;
    uint32_t last_start = 0u;

    while (offset < text.length) {
        /* The spaces a break left behind open no line. */
        uint32_t next = 0u;
        while (offset < text.length && utf8_decode_at(text, offset, &next) == SPACE) {
            offset = next;
        }
        if (offset >= text.length) {
            break;
        }

        if (extent.lines == limit) {
            /* The cap is reached and the text continues: the line just laid
             * out is the last one, and it closes with the ellipsis inside
             * its own width. A cap of no lines leaves nothing to close. */
            if (content->ellipsis && extent.lines > 0u) {
                const line_scan closed = truncated_scan(content, last_start, max_width);
                pending = closed.width;
                extent.ellipsized = true;

                if (out != NULL && extent.lines - 1u < capacity) {
                    out[extent.lines - 1u] =
                        (cf_text_line){.text = {text.chars + last_start, closed.end - last_start},
                                       .width = closed.width,
                                       .ellipsis = true};
                }
            }
            break;
        }

        last_start = offset;
        settled = settled > pending ? settled : pending;
        const line_scan scan = scan_line(stack, text, offset, max_width, content->nowrap);
        pending = scan.width;
        offset = scan.next;
        extent.lines++;

        if (out != NULL && extent.lines - 1u < capacity) {
            out[extent.lines - 1u] =
                (cf_text_line){.text = {text.chars + last_start, scan.end - last_start},
                               .width = scan.width,
                               .ellipsis = false};
        }
    }

    settled = settled > pending ? settled : pending;
    return (text_extent){.lines = extent.lines, .widest = settled, .ellipsized = extent.ellipsized};
}

/* The intrinsic minimum: the widest run between break opportunities, and
 * the count of runs - wrapped at that width, every run stands alone. The same
 * character edges the line walk breaks between close a run, so the width the
 * minimum names is a width the walk can actually lay a character at. */
static text_extent runs_of(const cf_text_stack *stack, cf_string text) {
    text_extent extent = {0u, 0.0f, false};
    float run = 0.0f;
    bool open = false;
    uint32_t at = 0u;
    text_pen pen = {0};

    while (at < text.length) {
        const uint32_t end = cf_text_next_cluster(text, at);
        uint32_t decoded = at;
        const uint32_t codepoint = utf8_decode_at(text, at, &decoded);
        text_pen stepped;
        const cluster_step step = step_cluster(stack, &pen, text, at, end, &stepped);

        pen = stepped;

        if (is_forced(codepoint)) {
            if (open) {
                extent.lines++;
                open = false;
            }
            if (run > extent.widest) {
                extent.widest = run;
            }
            run = 0.0f;
            pen = (text_pen){0};
            at = end;
            continue;
        }

        if (codepoint == SPACE) {
            if (open) {
                extent.lines++;
                open = false;
            }
            if (run > extent.widest) {
                extent.widest = run;
            }
            run = 0.0f;
            pen = (text_pen){0};
            at = end;
            continue;
        }

        run += step.width;
        if (breaks_after(codepoint)) {
            /* The character ends the run it belongs to: a hyphen stays on the
             * line it closes, an east-asian glyph the same. */
            if (run > extent.widest) {
                extent.widest = run;
            }
            extent.lines++;
            run = 0.0f;
            pen = (text_pen){0};
        } else {
            open = true;
        }
        at = end;
    }

    if (run > extent.widest) {
        extent.widest = run;
    }
    if (open) {
        extent.lines++;
    }
    return extent;
}

/* A walk needs a font table whose every font answers all three questions. */
static bool stack_usable(const cf_text_stack *stack) {
    if (stack->fonts == NULL || stack->count == 0u) {
        return false;
    }

    for (uint32_t at = 0u; at < stack->count; ++at) {
        const cf_text_ops *ops = stack->fonts[at].ops;
        if (ops == NULL || ops->metrics == NULL || ops->advance == NULL || ops->has_glyph == NULL) {
            return false;
        }
    }

    return true;
}

cf_size cf_text_measure(void *user_data, cf_available available, cf_intrinsic kind) {
    const cf_text_content *content = user_data;

    if (content == NULL || !stack_usable(&content->stack) || content->text.chars == NULL ||
        content->text.length == 0u) {
        return (cf_size){0};
    }

    const cf_font *primary = &content->stack.fonts[0];
    const float line_height = primary->ops->metrics(primary->handle).line_height;

    if (kind == CF_INTRINSIC_MIN_CONTENT) {
        /* A walk that refuses to wrap has no tighter answer than the whole of
         * its longest line: it will never break to fit a narrower track. */
        if (content->nowrap) {
            const text_extent whole = walk_lines(content, FLT_MAX, NULL, 0u);
            return (cf_size){.width = whole.widest, .height = (float)whole.lines * line_height};
        }
        const text_extent runs = runs_of(&content->stack, content->text);
        return (cf_size){.width = runs.widest, .height = (float)runs.lines * line_height};
    }

    const float max_width = available.width.kind == CF_LENGTH_PX ? available.width.value : FLT_MAX;
    const text_extent extent = walk_lines(content, max_width, NULL, 0u);
    return (cf_size){.width = extent.widest, .height = (float)extent.lines * line_height};
}

/* The lines a definite width wraps the text into, as the measure counted
 * them: paint reads this to place exactly what the height above promised. */
uint32_t cf_text_lines(const cf_text_content *content, float max_width, cf_text_line *out,
                       uint32_t capacity) {
    if (content == NULL || !stack_usable(&content->stack) || content->text.chars == NULL ||
        content->text.length == 0u) {
        return 0u;
    }

    return walk_lines(content, max_width, out, capacity).lines;
}

/*
 * A laid line's own bytes and where they sit in the content. The line points
 * into the content's text rather than numbering itself, so the offsets an editor
 * keeps and the offsets a walk laid are the same numbers - and a line from
 * somewhere else is refused here rather than read as a huge offset.
 */
static bool line_bounds(const cf_text_content *content, const cf_text_line *line, uint32_t *first,
                        uint32_t *last) {
    if (content == NULL || line == NULL || !stack_usable(&content->stack) ||
        content->text.chars == NULL || line->text.chars == NULL ||
        line->text.chars < content->text.chars) {
        return false;
    }

    const size_t start = (size_t)(line->text.chars - content->text.chars);

    if (start > content->text.length) {
        return false;
    }

    *first = (uint32_t)start;
    *last = *first + line->text.length;

    return true;
}

/* A line is cut into the stretches one font draws in one direction. The table is a fixed size
 * because a line is walked once per painted row and a heap row per row would price the walk for
 * the page's sake; thirty-two stretches is more than a line of mixed scripts fits inside a box
 * that reads. */
typedef struct laid_run {
    const cf_font *font;
    uint32_t start; /* byte offsets into the line's own bytes */
    uint32_t end;
    float x; /* where the stretch stands from the line's left ink edge, once ordered */
    float width;
    /* The advance of the run's first byte, with the kerning of the byte before it included: the
     * number the walk measured the width with, kept so a partial walk inside the run needs no
     * read backwards. */
    float head;
    uint8_t level;
    bool ellipsis;
} laid_run;

#define CF_TEXT_MAX_RUNS 32u

/* The stretch the walk is inside of, before it joins the table. */
typedef struct open_run {
    const cf_font *font;
    uint32_t start;
    uint32_t end;
    float head;
    float width;
    uint8_t level;
} open_run;

static void close_run(laid_run *runs, uint32_t *count, uint32_t capacity, const open_run *run,
                      bool ellipsis) {
    if (*count < capacity) {
        runs[*count] = (laid_run){.font = run->font,
                                  .start = run->start,
                                  .end = run->end,
                                  .width = run->width,
                                  .head = run->head,
                                  .level = run->level,
                                  .ellipsis = ellipsis};
        (*count)++;
        return;
    }

    /* Past the table's last slot a stretch joins the one before it. The widths are still the ones
     * the fonts answered, so the line still tiles and still totals what the measure paid for; what
     * the joined stretch loses is its own order and its own sign, which is the same price a stack
     * that runs out of fonts pays. */
    runs[*count - 1u].end = run->end;
    runs[*count - 1u].width += run->width;

    if (ellipsis) {
        runs[*count - 1u].ellipsis = true;
    }
}

/*
 * UAX #9 L2: from the highest level in the line down to level 1, every stretch of runs at or
 * above the level is turned around, which leaves the runs in the order a reader meets them. Down
 * to 1 rather than to the paragraph's own level, because a number inside an Arabic sentence needs
 * the second turn to come back readable: the first turn buries it in the RTL stretch, the second
 * lifts it out in its own order.
 */
static void order_runs(laid_run *runs, uint32_t count) {
    uint8_t highest = 0u;

    for (uint32_t i = 0u; i < count; ++i) {
        if (runs[i].level > highest) {
            highest = runs[i].level;
        }
    }

    for (uint8_t level = highest; level > 0u; --level) {
        uint32_t at = 0u;

        while (at < count) {
            while (at < count && runs[at].level < level) {
                ++at;
            }
            uint32_t from = at;
            while (at < count && runs[at].level >= level) {
                ++at;
            }
            for (uint32_t back = at; from + 1u < back; ++from, --back) {
                const laid_run keep = runs[from];
                runs[from] = runs[back - 1u];
                runs[back - 1u] = keep;
            }
        }
    }

    /* The pen runs left to right whatever the bytes did: a line's runs are placed in the order
     * they are read in, and they add up to the width the measure counted either way. */
    float cursor = 0.0f;

    for (uint32_t i = 0u; i < count; ++i) {
        runs[i].x = cursor;
        cursor += runs[i].width;
    }
}

/*
 * The line's stretches, cut where a font changes hands and where the direction it travels in
 * changes, then ordered as the line is read. A level split does not reset the pen and does not
 * change a width: that is what keeps the runs adding up to the line the measure counted, so a page
 * that flips its direction needs no new width from the layout under it.
 *
 * Both cuts are made between characters and never inside one, because a run is what a renderer
 * hands its shaper as one piece of text: half a joined family shaped on its own loses the joiner
 * that tied it to the picture beside it.
 */
static uint32_t lay_runs(const cf_text_content *content, cf_string bytes, bool capped,
                         laid_run *runs, uint32_t capacity) {
    const cf_text_stack *stack = &content->stack;
    const uint8_t base = (uint8_t)(content->direction == CF_TEXT_RTL ? BIDI_RTL : BIDI_LTR);
    bidi_span span = {0u, 0u, base};
    open_run run = {0};
    text_pen pen = {0};
    uint32_t count = 0u;
    uint32_t at = 0u;

    while (at < bytes.length) {
        const uint32_t end = cf_text_next_cluster(bytes, at);
        text_pen stepped;
        const cluster_step step = step_cluster(stack, &pen, bytes, at, end, &stepped);
        const cf_font *took = step.face;

        if (at >= span.end) {
            span = bidi_span_at(bytes, at, base);
            /* A span always carries the byte that opened it; the guard keeps the walk moving
             * rather than spinning if a table ever names a class that resolves to nothing. */
            if (span.end <= at) {
                span.end = end;
            }
        }

        if (run.font == NULL || took != run.font || span.level != run.level) {
            if (run.font != NULL) {
                close_run(runs, &count, capacity, &run, false);
            }
            run = (open_run){.font = took,
                             .start = at,
                             .end = end,
                             .head = step.head,
                             .width = step.width,
                             .level = span.level};
        } else {
            run.end = end;
            run.width += step.width;
        }

        pen = stepped;
        at = end;
    }

    if (run.font == NULL) {
        return 0u; /* the line held no codepoint for a font to draw */
    }

    if (!capped) {
        close_run(runs, &count, capacity, &run, false);
        order_runs(runs, count);
        return count;
    }

    const cf_font *closing = font_of(stack, CF_ELLIPSIS);
    const float closing_width = closing->ops->advance(closing->handle, CF_ELLIPSIS, 0u);

    if (closing == run.font && run.level == base) {
        /* One font drew the letters and draws the sign that closes them, and the stretch they stand
         * in is the paragraph's own, so the cap belongs to that stretch: one command carries both,
         * exactly as a stack that never falls back does. Drawn inside the run it travels with the
         * run, which is the trailing edge of an RTL line and the right one of an LTR line. */
        run.end = bytes.length;
        run.width += closing_width;
        close_run(runs, &count, capacity, &run, true);
        order_runs(runs, count);
        return count;
    }

    /* The closing sign's font is a third party to the line, and so is its direction: an RTL line
     * that ends with an embedded left-to-right stretch would otherwise carry the cap in that
     * stretch's order rather than at the edge the paragraph ends at. */
    close_run(runs, &count, capacity, &run, false);

    /* The cap is closed the same way a letter stretch is: it takes its own slot while the table
     * has one, and joins the stretch before it when the line has already outgrown the stack. */
    close_run(runs, &count, capacity,
              &(open_run){.font = closing,
                          .start = bytes.length,
                          .end = bytes.length,
                          .head = closing_width,
                          .width = closing_width,
                          .level = base},
              true);

    order_runs(runs, count);
    return count;
}

void cf_text_each_run(const cf_text_content *content, const cf_text_line *line,
                      void (*visit)(void *user_data, const cf_text_run *run), void *user_data) {
    laid_run runs[CF_TEXT_MAX_RUNS];
    uint32_t first = 0u;
    uint32_t last = 0u;

    if (visit == NULL || !line_bounds(content, line, &first, &last)) {
        return;
    }

    const cf_string bytes = {line->text.chars, last - first};
    const uint32_t count = lay_runs(content, bytes, line->ellipsis, runs, CF_TEXT_MAX_RUNS);

    for (uint32_t i = 0u; i < count; ++i) {
        visit(user_data,
              &(cf_text_run){.font = *runs[i].font,
                             .text = {bytes.chars + runs[i].start, runs[i].end - runs[i].start},
                             .x = runs[i].x,
                             .width = runs[i].width,
                             .ellipsis = runs[i].ellipsis,
                             .rtl = (runs[i].level & 1u) != 0u});
    }
}

/* How far a run's own direction carries its first `at` bytes, measured from the edge the run
 * begins at. The first byte's advance is the one the layout walk measured - the kerning of the byte
 * before the run included - and is kept on the run rather than read back out of the bytes, which is
 * what lets a caret land inside a run without walking backwards to its neighbour. */
static float run_advance(cf_string bytes, const laid_run *run, uint32_t at) {
    if (at <= run->start) {
        return 0.0f;
    }
    if (at >= run->end) {
        return run->width;
    }

    uint32_t offset = run->start;
    uint32_t before = utf8_decode_at(bytes, offset, &offset);
    float across = run->head;

    while (offset < at) {
        const uint32_t codepoint = utf8_decode_at(bytes, offset, &offset);

        across += run->font->ops->advance(run->font->handle, codepoint, before);
        before = codepoint;
    }

    return across;
}

/* Where a run's bytes lie against a distance travelled along it - the advance walk's mirror, with
 * the same half-glyph rule, so a pointer on a wide letter's near side lands inside it. */
static uint32_t run_byte_at(cf_string bytes, const laid_run *run, float along) {
    uint32_t offset = run->start;
    uint32_t before = 0u;
    float acc = 0.0f;

    while (offset < run->end) {
        uint32_t next = offset;
        const uint32_t codepoint = utf8_decode_at(bytes, offset, &next);
        const float advance = offset == run->start
                                  ? run->head
                                  : run->font->ops->advance(run->font->handle, codepoint, before);

        if (acc + advance * 0.5f > along) {
            return offset;
        }

        acc += advance;
        before = codepoint;
        offset = next;
    }

    return run->end;
}

/* The distance from a line's left ink edge to where its run's direction carries `at` bytes. */
static float caret_within(cf_string bytes, const laid_run *run, uint32_t at) {
    const float across = run_advance(bytes, run, at);

    return (run->level & 1u) != 0u ? run->x + run->width - across : run->x + across;
}

/*
 * The distance from the line's left ink edge to the caret an offset names.
 *
 * Inside a stretch the pen runs that stretch's own way. Between two stretches the caret stands on
 * the edge they share - the one number both of them agree on. Before the first byte and past the
 * last it stands on the edge the paragraph begins and ends at, which is the paragraph's direction
 * rather than the last run's: a value that turns from Arabic into Latin and back has to keep its
 * carets in the order a reader meets the letters, or an arrow step moves the bar back over the
 * word it just left.
 */
static float caret_of(cf_string bytes, const laid_run *runs, uint32_t count, uint32_t at,
                      uint8_t base) {
    float across = 0.0f;           /* the line's own width, as the runs tile it */
    const laid_run *before = NULL; /* the stretch whose last byte the caret sits after */
    const laid_run *after = NULL;  /* the stretch whose first byte it sits before */

    for (uint32_t i = 0u; i < count; ++i) {
        const laid_run *run = &runs[i];

        if (at > run->start && at < run->end) {
            return caret_within(bytes, run, at);
        }
        if (run->end == at && run->end > run->start) {
            before = run;
        }
        if (run->start == at) {
            after = run;
        }
        if (run->x + run->width > across) {
            across = run->x + run->width;
        }
    }

    if (before != NULL && after != NULL) {
        return before->x < after->x ? before->x + before->width : before->x;
    }

    /* Only one side of the offset holds a stretch, so the caret sits on the edge the paragraph
     * itself begins or ends at - the direction the paragraph travels in, not the direction of the
     * run that happens to lie there. A line that laid no stretch at all answers zero either way. */
    if (at == 0u) {
        return (base & 1u) != 0u ? across : 0.0f;
    }

    return (base & 1u) != 0u ? 0.0f : across;
}

float cf_text_caret_x(const cf_text_content *content, const cf_text_line *line, uint32_t offset) {
    laid_run runs[CF_TEXT_MAX_RUNS];
    uint32_t first = 0u;
    uint32_t last = 0u;

    if (!line_bounds(content, line, &first, &last)) {
        return 0.0f;
    }

    const uint32_t clamped = offset < first ? first : (offset > last ? last : offset);
    const cf_string bytes = {line->text.chars, last - first};
    const uint8_t base = (uint8_t)(content->direction == CF_TEXT_RTL ? BIDI_RTL : BIDI_LTR);
    const uint32_t count = lay_runs(content, bytes, line->ellipsis, runs, CF_TEXT_MAX_RUNS);

    return caret_of(bytes, runs, count, clamped - first, base);
}

uint32_t cf_text_offset_at(const cf_text_content *content, const cf_text_line *line, float x) {
    laid_run runs[CF_TEXT_MAX_RUNS];
    uint32_t first = 0u;
    uint32_t last = 0u;

    if (!line_bounds(content, line, &first, &last)) {
        return 0u;
    }

    const cf_string bytes = {line->text.chars, last - first};
    const uint32_t count = lay_runs(content, bytes, line->ellipsis, runs, CF_TEXT_MAX_RUNS);

    for (uint32_t i = 0u; i < count; ++i) {
        const bool odd = (runs[i].level & 1u) != 0u;

        /* The last run is walked whatever the pointer says, because past its outer edge the answer
         * is the offset that edge holds and the walk returns it on the run's own terms. */
        if (i + 1u == count || x < runs[i].x + runs[i].width) {
            const float along = odd ? runs[i].x + runs[i].width - x : x - runs[i].x;

            return first + run_byte_at(bytes, &runs[i], along);
        }
    }

    return first; /* the line draws no bytes: the caret goes before them */
}

uint32_t cf_text_line_of(const cf_text_content *content, const cf_text_line *lines, uint32_t count,
                         uint32_t offset) {
    if (content == NULL || lines == NULL || count == 0u) {
        return 0u;
    }

    for (uint32_t i = 0u; i < count; ++i) {
        uint32_t first = 0u;
        uint32_t last = 0u;

        if (line_bounds(content, &lines[i], &first, &last) && last >= offset) {
            return i;
        }
    }

    /* Past every line the walk laid: the last one holds the caret at its end. */
    return count - 1u;
}

cf_point cf_text_scroll(const cf_text_content *content, const cf_text_line *lines, uint32_t count,
                        cf_size window) {
    if (content == NULL || lines == NULL || count == 0u || !content->caret.present ||
        !stack_usable(&content->stack)) {
        return (cf_point){0.0f, 0.0f};
    }

    const cf_font *primary = &content->stack.fonts[0];
    const float line_height = primary->ops->metrics(primary->handle).line_height;
    const uint32_t row = cf_text_line_of(content, lines, count, content->caret.value);
    const float caret_x = cf_text_caret_x(content, &lines[row], content->caret.value);
    const float caret_bottom = (float)row * line_height + line_height;
    /* The distance from the edge the paragraph begins at, which is the direction the overflow
     * happens in: an RTL walk runs its caret past the left the way an LTR one runs it past the
     * right, and the slide answers for both the same way. */
    const float along = content->direction == CF_TEXT_RTL ? lines[row].width - caret_x : caret_x;
    cf_point slide = {0.0f, 0.0f};

    /* Only the overflow is paid for: a caret the window already holds moves
     * nothing, so a field that fits its value reads as a label does. */
    if (window.width > 0.0f && along > window.width) {
        slide.x = along - window.width;
    }

    if (window.height > 0.0f && caret_bottom > window.height) {
        slide.y = caret_bottom - window.height;
    }

    return slide;
}

cf_point cf_text_place(const cf_text_content *content, cf_point slide, cf_size window,
                       float width) {
    /* The slide moves the ink the way a pointer moves it: left, for a paragraph that begins at the
     * band's left edge. */
    cf_point at = {-slide.x, -slide.y};

    if (content == NULL || content->direction != CF_TEXT_RTL) {
        return at;
    }

    /* A right-to-left paragraph's ink begins at the band's right edge and the slide is paid along
     * the way the text travels, so both terms turn around here rather than at every caller: the row
     * keeps its room over at the left and the caret the slide moved is moved back. */
    return (cf_point){slide.x + (window.width - width), at.y};
}
