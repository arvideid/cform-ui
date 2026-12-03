#include "bidi.h"
#include "utf8.h"

/*
 * The three readings a line's order turns on. Unicode sorts every scalar into one of
 * twenty-three Bidi_Class values (UAX #9 §3.4); what moves a glyph along a line is only
 * whether it travels with the page, against it, or whichever way its neighbours go. Digits
 * are read with the page rather than through the weak classes Unicode gives them, because the
 * rule that lifts a number inside an Arabic sentence to an even level and the rule that keeps
 * Latin beside it land on the same answer for every case a form meets: a number reads
 * left-to-right.
 */
enum { LEFT, RIGHT, NEUTRAL };

typedef struct codepoint_range {
    uint32_t first;
    uint32_t last;
} codepoint_range;

#define RANGE_COUNT(table) (uint32_t)(sizeof(table) / sizeof((table)[0]))

/* Ascending and disjoint, which is what lets the search stop at the first row whose start the
 * scalar has not reached. A row written out of order is a block that silently stops reading. */
static bool in_ranges(uint32_t codepoint, const codepoint_range *rows, uint32_t count) {
    for (uint32_t at = 0u; at < count; ++at) {
        if (codepoint < rows[at].first) {
            return false;
        }
        if (codepoint <= rows[at].last) {
            return true;
        }
    }

    return false;
}

/*
 * The digits the blocks below would otherwise claim. Every other script's numbers sit in a
 * block this walk already reads as left-to-right, so only the right-to-left scripts need
 * naming here.
 */
static const codepoint_range digits[] = {
    {0x0030u, 0x0039u}, /* ASCII */
    {0x0660u, 0x0669u}, /* Arabic-Indic */
    {0x06F0u, 0x06F9u}, /* extended Arabic-Indic */
    {0x07C0u, 0x07C9u}, /* NKo */
    {0x0858u, 0x085Du}, /* Samaritan */
};

/*
 * The signs that go whichever way the text around them goes: the punctuation, the spacing
 * marks that carry no letter of their own, the pictures, and the codes an input method or a
 * copy-pasted string leaves behind. Read before the blocks below, since a Hebrew or Arabic
 * punctuation mark sits inside a block of its script and belongs to no direction.
 */
static const codepoint_range neutral[] = {
    {0x0009u, 0x000Du}, {0x0020u, 0x002Fu},   {0x003Au, 0x0040u}, /* the blanks, then the ASCII
                                                                     signs */
    {0x005Bu, 0x0060u}, {0x007Bu, 0x007Eu},   {0x00A0u, 0x00BFu}, /* and Latin-1's */
    {0x00D7u, 0x00D7u}, {0x00F7u, 0x00F7u},                       /* times and divide */
    {0x037Eu, 0x037Eu}, {0x0387u, 0x0387u},                       /* the Greek marks */
    {0x055Au, 0x055Fu}, {0x058Au, 0x058Fu},                       /* Armenian */
    {0x05BEu, 0x05BEu}, {0x05F3u, 0x05F4u},                       /* Hebrew, inside its block */
    {0x060Bu, 0x060Bu}, {0x061Bu, 0x061Bu},                       /* Arabic, likewise */
    {0x061Fu, 0x061Fu}, {0x066Au, 0x066Cu},   {0x06D4u, 0x06D4u}, {0x06DDu, 0x06DEu},
    {0x07F4u, 0x07F5u}, {0x07FAu, 0x07FAu}, /* Thaana and Syriac signs */
    {0x2000u, 0x206Fu}, /* general punctuation: spaces, dashes, quotes, the direction codes */
    {0x20A0u, 0x20BFu}, /* currency */
    {0x2190u, 0x2BFFu}, /* arrows, math, boxes, the misc symbols and the dingbats */
    {0x2E00u, 0x2E7Fu}, /* supplemental punctuation */
    {0x3000u, 0x303Fu}, /* CJK punctuation and brackets */
    {0xFE00u, 0xFE0Fu}, /* the variation selectors */
    {0xFF00u, 0xFF60u}, /* the fullwidth forms */
    {0xFFE0u, 0xFFE6u}, {0x1F000u, 0x1FAFFu}, /* the pictures */
};

/* The scripts written to the left. Syriac through Arabic supplement, the presentation forms
 * the pasted text of a document still carries. */
static const codepoint_range rightward[] = {
    {0x0590u, 0x05FFu}, {0x0600u, 0x06FFu}, {0x0700u, 0x074Fu}, {0x0750u, 0x077Fu},
    {0x0780u, 0x07BFu}, {0x07C0u, 0x07FFu}, {0x0800u, 0x08FFu}, {0xFB1Du, 0xFB4Fu},
    {0xFB50u, 0xFDFFu}, {0xFE70u, 0xFEFFu},
};

static uint8_t group_of(uint32_t codepoint) {
    if (in_ranges(codepoint, digits, RANGE_COUNT(digits))) {
        return LEFT;
    }
    if (in_ranges(codepoint, neutral, RANGE_COUNT(neutral))) {
        return NEUTRAL;
    }
    if (in_ranges(codepoint, rightward, RANGE_COUNT(rightward))) {
        return RIGHT;
    }

    /* Everything the tables above do not name: the scripts written to the left, and the
     * control bytes a walk reads as itself. */
    return LEFT;
}

/* The level a group resolves to inside a paragraph travelling at `base`: the nearest even level
 * for text written to the left, the nearest odd one for text written to the right (UAX #9 I2). */
static uint8_t level_of(uint8_t group, uint8_t base) {
    if (group == RIGHT) {
        return (uint8_t)(base | 1u);
    }
    if (group == LEFT) {
        return (uint8_t)((base + 1u) & ~1u);
    }

    return base;
}

/* The first non-neutral group at or after `at`, or NEUTRAL when the text runs out first - which
 * is how a stretch of signs at a line's end stays at the paragraph's level (UAX #9 L1). */
static uint8_t group_ahead(cf_string text, uint32_t at) {
    while (at < text.length) {
        uint32_t next = at;
        const uint8_t group = group_of(utf8_decode_at(text, at, &next));

        if (group != NEUTRAL) {
            return group;
        }
        at = next;
    }

    return NEUTRAL;
}

bidi_span bidi_span_at(cf_string text, uint32_t from, uint8_t base) {
    bidi_span span = {.start = from, .end = from, .level = base};

    if (text.chars == NULL || from >= text.length) {
        return span;
    }

    uint32_t at = from;
    uint32_t next = at;
    const uint8_t opening = group_of(utf8_decode_at(text, at, &next));

    at = next;

    if (opening == NEUTRAL) {
        /* Signs alone carry no direction of their own, so they stand at the paragraph's level
         * until strong text begins. */
        while (at < text.length) {
            next = at;
            if (group_of(utf8_decode_at(text, at, &next)) != NEUTRAL) {
                break;
            }
            at = next;
        }
        span.end = at;

        return span;
    }

    span.level = level_of(opening, base);

    while (at < text.length) {
        next = at;
        const uint8_t group = group_of(utf8_decode_at(text, at, &next));

        if (group == opening) {
            at = next;
            continue;
        }
        if (group != NEUTRAL) {
            break; /* the other reading begins here, and the signs before it are its business */
        }

        /* A stretch of signs belongs to this span only when the strong text beyond it reads the
         * same way; otherwise the two directions disagree and the signs take the paragraph's own
         * level. Looking ahead costs a second read of the stretch the loop then walks over again,
         * which is the price of resolving a line without a level per scalar stored anywhere. */
        if (group_ahead(text, next) != opening) {
            break;
        }

        while (at < text.length) {
            next = at;
            if (group_of(utf8_decode_at(text, at, &next)) != NEUTRAL) {
                break;
            }
            at = next;
        }
    }

    span.end = at;

    return span;
}
