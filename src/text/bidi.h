#ifndef CFORM_TEXT_BIDI_H
#define CFORM_TEXT_BIDI_H

#include "cf/base.h"

/*
 * The paragraph levels the walk resolves to. Unicode numbers a line's embedded
 * directions from 0 and gives an even one the left-to-right reading and an odd
 * one the right-to-left (UAX #9 §2.3); a form's line never needs the third one
 * deep, so the two here are the whole range the resolver produces.
 */
#define BIDI_LTR 0u
#define BIDI_RTL 1u

/* The stretch of a line one direction carries, as byte offsets into it. */
typedef struct bidi_span {
    uint32_t start;
    uint32_t end;
    uint8_t level;
} bidi_span;

/*
 * The span of `text` opening at `from` under a paragraph travelling at `base`,
 * reading no earlier than `from`.
 *
 * Text written to the left resolves to the nearest even level at or above the
 * paragraph's and text written to the right to the nearest odd one, so digits
 * and Latin inside an Arabic sentence land at level 2 and read in their own
 * order. A sign written neither way - a space, a bracket, a punctuation mark,
 * the codes an input method leaves behind - goes with the text around it: it
 * joins the span before it when the strong text after it travels the same way,
 * and otherwise stands as a span of the paragraph's own level.
 *
 * Explicit direction codes (U+202E and its siblings) are therefore read as the
 * neutral signs they resolve to rather than as scopes, which is the one part of
 * UAX #9 this walk leaves out. A page states its paragraph's direction on
 * cf_text_content instead of burying one in the bytes, which is the way forms
 * and labels do it.
 */
bidi_span bidi_span_at(cf_string text, uint32_t from, uint8_t base);

#endif
