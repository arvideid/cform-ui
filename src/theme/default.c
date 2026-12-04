#include "cf/style.h"

/*
 * A static initializer must be a constant expression, which the runtime
 * constructors CF_COLOR and CF_PX are not: the theme spells its colors as
 * four bytes and its lengths as kind and value, through these two.
 */
#define RGBA(red, green, blue) {(red), (green), (blue), 255u}
#define PX(value) {CF_LENGTH_PX, (value)}

/*
 * 60-30-10 on one neutral scale: #f5f5f5 is the dominant field, #fafafa the
 * cards that lift off it, #e5e5e5 the wells that sit below them. #171717 is
 * the single accent, reserved for the primary action, and #d4d4d4 the
 * hairline every box edges with. Text tones are chosen so every fill clears
 * WCAG-AA against its label: #0a0a0a on #fafafa is 19.0:1, #fafafa on #171717
 * is 17.2:1, #525252 on #fafafa is 7.5:1, and the selection band #bfdbfe under
 * the same ink is 13.9:1. Those four numbers are the theme's own claim and the
 * `theme_resolve` tier computes each one, because a ratio quoted in a comment is
 * read as a checked number and only the arithmetic can keep it true.
 */

/*
 * A resting box states its margins: the zero length reads as auto, and auto
 * margins absorb the container's free space, which would center the widget
 * instead of letting its container place it. Every box this theme hands out is
 * a resting box, the three surfaces above them included - a card that hugs its
 * label instead of filling its column is the same mistake wearing a border.
 *
 * It states its shrink for the same reason: zero here means "refuse to give
 * ground", so a row of themed boxes whose widths do not fit runs past its
 * container instead of reflowing, and a window that gets narrower loses content
 * rather than repacking it. CSS's initial is that every item shrinks.
 */
#define MARGINS {PX(0.0f), PX(0.0f), PX(0.0f), PX(0.0f)}
#define SHRINK 1.0f

static const cf_theme
    theme =
        {
            .page = {.background = {.present = true, .value = RGBA(245, 245, 245)},
                     .margin = MARGINS,
                     .flex_shrink = SHRINK},
            .bar = {.background = {.present = true, .value = RGBA(229, 229, 229)},
                    .margin = MARGINS,
                    .flex_shrink = SHRINK,
                    .radius = 8.0f},
            .body = {.background = {.present = true, .value = RGBA(250, 250, 250)},
                     .border_color = {.present = true, .value = RGBA(212, 212, 212)},
                     .border = {PX(1.0f), PX(1.0f), PX(1.0f), PX(1.0f)},
                     .margin = MARGINS,
                     .flex_shrink = SHRINK,
                     .radius = 8.0f},
            .ink = RGBA(10, 10, 10),
            .muted = RGBA(82, 82, 82),
            .on_ink = RGBA(250, 250, 250),
            .variants =
                {
                    [CF_ROLE_BUTTON] =
                        {.base = {.background = {.present = true, .value = RGBA(23, 23, 23)},
                                  .border_color = {.present = true, .value = RGBA(23, 23, 23)},
                                  .border = {PX(1.0f), PX(1.0f), PX(1.0f), PX(1.0f)},
                                  .padding =
                                      {PX(12.0f), PX(8.0f), PX(12.0f), PX(8.0f)},
                                  .margin =
                                      MARGINS,
                                  .flex_shrink = SHRINK,
                                  .radius =
                                      6.0f},
                         .hovered =
                             {.background = {.present = true, .value = RGBA(46, 46, 46)}},
                         .pressed =
                             {.background = {.present = true, .value = RGBA(10, 10, 10)}},
                         /* The ring a keyboard hand leaves behind: a mid grey that clears
                          * 3:1 on every side of the edge it draws - 4.7:1 on the accent it
                          * borders, 3.1:1 at its weakest against the well - so the mark reads
                          * whichever surface a focused box rests on instead of vanishing into
                          * the fill the way a darker or lighter line would. */
                         .focused =
                             {.border_color = {.present = true, .value = RGBA(130, 130, 130)}},
                         .disabled = {.background = {.present = true, .value = RGBA(229, 229, 229)},
                                      .border_color = {.present = true,
                                                       .value = RGBA(212, 212, 212)}}},
                    [CF_ROLE_FIELD] =
                        {.base = {.background = {.present = true, .value = RGBA(250, 250, 250)},
                                  .border_color = {.present = true, .value = RGBA(212, 212, 212)},
                                  .border = {PX(1.0f), PX(1.0f), PX(1.0f), PX(1.0f)},
                                  .padding = {PX(8.0f), PX(6.0f), PX(8.0f), PX(6.0f)},
                                  .margin = MARGINS,
                                  .flex_shrink = SHRINK,
                                  .radius = 6.0f,
                                  /* A value longer than the box slides under its edge
                                   * rather than past its border. */
                                  .clips_content = true},
                         .hovered = {.border_color = {.present = true,
                                                      .value = RGBA(163, 163, 163)}},
                         .focused = {.border_color = {.present = true, .value = RGBA(10, 10, 10)},
                                     /* A caret is only worth showing to whoever can type:
                                      * the focus books both marks, and the caret takes the
                                      * ink the bytes are drawn in, which is CSS's default
                                      * for caret-color. */
                                     .caret = {.present = true, .value = RGBA(10, 10, 10)},
                                     .selection = {.present = true, .value = RGBA(191, 219, 254)},
                                     /* A run an input method is deciding is drawn under rather
                                      * than banded, and in a tone darker than the selection it
                                      * sits beside: two light bands over the same letters would
                                      * read as one selection. */
                                     .marked = {.present = true, .value = RGBA(37, 99, 235)}},
                         .disabled =
                             {.background = {.present = true, .value = RGBA(229, 229, 229)}}},
                    [CF_ROLE_LIST] =
                        {.hovered = {.background = {.present = true, .value = RGBA(229, 229, 229)}},
                         /* A row is a control whenever a page makes it pressable, and
                          * the keyboard reaches it the same way it reaches a button.
                          * The mark is the edge rather than the fill: a row already
                          * wears the hover's well under a hand, and a focus the eye
                          * cannot tell from a mouse would say nothing about where
                          * Enter lands. Ink on the page's own tone is 18.2:1. */
                         .focused = {.border_color = {.present = true, .value = RGBA(10, 10, 10)}}},
                    /* The role styles the scrollable container, not the thumb. A pane that
                     * darkens wherever the pointer happens to rest is not a control, and the
                     * thumb that answers a drag carries its own styling; so the container
                     * paints its track and nothing more under hover or a press. */
                    [CF_ROLE_SCROLL] = {.base = {.background = {.present = true,
                                                                .value = RGBA(212, 212, 212)},
                                                 .margin = MARGINS,
                                                 .flex_shrink = SHRINK,
                                                 .radius = 3.0f}},
                    [CF_ROLE_IMAGE] = {.base = {.background = {.present = true,
                                                               .value = RGBA(229, 229, 229)},
                                                .margin = MARGINS,
                                                .flex_shrink = SHRINK}},
                    /* A switch is a surface the accent fills: the card's own #fafafa behind a
                     * hairline when it is off, and #171717 - the single accent the button wears -
                     * when the caller says it is on. Nothing else on the page takes that
                     * tone, so a glance says which boxes carry a decision without a shape
                     * that needs a glyph the font may not have. The square is the family's
                     * size, not the widget's: a denser theme moves it by stating its own. */
                    [CF_ROLE_CHECKBOX] =
                        {.base =
                             {.width = PX(20.0f),
                              .height = PX(20.0f),
                              .background = {.present = true, .value = RGBA(250, 250, 250)},
                              .border_color = {.present = true, .value = RGBA(212, 212, 212)},
                              .border = {PX(1.0f), PX(1.0f), PX(1.0f), PX(1.0f)},
                              .margin = MARGINS,
                              .flex_shrink = SHRINK,
                              .radius = 4.0f},
                         .checked = {.background = {.present = true, .value = RGBA(23, 23, 23)},
                                     .border_color = {.present = true, .value = RGBA(23, 23, 23)}},
                         .hovered =
                             {.border_color = {.present = true, .value = RGBA(163, 163, 163)}},
                         .pressed = {.background = {.present = true, .value = RGBA(10, 10, 10)}},
                         /* The same ring the field's focus edge wears: ink on the page's own
                          * tone is 18.2:1, and the box has no fill of its own to hide behind
                          * when it is off. */
                         .focused = {.border_color = {.present = true, .value = RGBA(10, 10, 10)}},
                         .disabled =
                             {.background = {.present = true, .value = RGBA(229, 229, 229)},
                              .border_color = {.present = true, .value = RGBA(212, 212, 212)}}},
                    /* A range is a bar the widget fills from its own end, so the family states
                     * the bar and nothing else: #d4d4d4 is the hairline every other family
                     * already wears as an edge, and the filled part and the mark take the ink
                     * the page reads by. The height is the hit area as much as the paint - a
                     * person aims at a bar with a pointer and holds it, so it is wider than the
                     * line they see on the way past.
                     *
                     * The length is a floor rather than a size. Two of the three boxes the
                     * widget puts in the bar state no length of their own - they take the width
                     * the bar is given, in the number's ratio - so a bar nobody sized is as long
                     * as its mark, which is 18 points of ring and nothing to aim at. A floor is
                     * what fixes that without a claim on the page's layout: `width` here would
                     * win against the stretch a column hands the bar, and a bar that fills its
                     * line is the answer a page usually wants. */
                    [CF_ROLE_SLIDER] =
                        {.base = {.height = PX(12.0f),
                                  .min_width = PX(160.0f),
                                  .background = {.present = true, .value = RGBA(212, 212, 212)},
                                  .border = {PX(1.0f), PX(1.0f), PX(1.0f), PX(1.0f)},
                                  .border_color = {.present = true, .value = RGBA(212, 212, 212)},
                                  .margin = MARGINS,
                                  .flex_shrink = SHRINK,
                                  .radius = 6.0f},
                         .hovered = {.border_color = {.present = true,
                                                      .value = RGBA(163, 163, 163)}},
                         .pressed = {.border_color = {.present = true, .value = RGBA(82, 82, 82)}},
                         /* The edge is the keyboard's mark, and #0a0a0a against the bar's
                          * #d4d4d4 is 13.4:1 - stated as an edge rather than a fill so the number
                          * a person is setting stays visible while they set it, and checked
                          * against the bar it borders by the same arithmetic the theme's other
                          * ratios are. */
                         .focused = {.border_color = {.present = true, .value = RGBA(10, 10, 10)}},
                         .disabled = {.background = {.present = true, .value = RGBA(229, 229, 229)},
                                      .border_color = {.present = true,
                                                       .value = RGBA(229, 229, 229)}}},
                    /* A radio is the ring an answer sits in: the switch's surface, hairline and
                     * size, with a corner round enough that the shape says "one of a group" before
                     * any mark is drawn. The dot inside belongs to the widget - see
                     * src/widget/radio.c - and the edge stays free for the keyboard, so the two
                     * marks a person reads on a ring are in two places that cannot be mistaken for
                     * one another. */
                    [CF_ROLE_RADIO] =
                        {.base = {.width = PX(20.0f),
                                  .height = PX(20.0f),
                                  .background = {.present = true, .value = RGBA(250, 250, 250)},
                                  .border_color = {.present = true, .value = RGBA(212, 212, 212)},
                                  .border = {PX(1.0f), PX(1.0f), PX(1.0f), PX(1.0f)},
                                  .margin = MARGINS,
                                  .flex_shrink = SHRINK,
                                  .radius = 10.0f},
                         /* The tone secondary text reads in, so a chosen ring is edged darker than
                          * the hairline it wears when it is nobody's answer: #525252 on the ring's
                          * own #fafafa is the 7.5:1 pair the scale above quotes. The dot is the
                          * mark and this edge is the copy that stays when a frame cannot cut one.
                          */
                         .checked = {.border_color = {.present = true, .value = RGBA(82, 82, 82)}},
                         .hovered = {.border_color = {.present = true,
                                                      .value = RGBA(163, 163, 163)}},
                         .pressed = {.border_color = {.present = true, .value = RGBA(10, 10, 10)}},
                         /* Ink on the ring's #fafafa is the 19.0:1 pair the scale above quotes, and
                          * it is the tone the dot wears - which is why the keyboard's mark is the
                          * edge and the choice is the middle, and not the other way round. */
                         .focused = {.border_color = {.present = true, .value = RGBA(10, 10, 10)}},
                         .disabled = {.background = {.present = true, .value = RGBA(229, 229, 229)},
                                      .border_color = {.present = true,
                                                       .value = RGBA(212, 212, 212)}}},
                    /* A bar is a range's track without the mark on it: #d4d4d4 is the tone the
                     * slider's own bar wears, and the one-point border is the inset that keeps the
                     * filled part inside the well rather than a line drawn around it - the same
                     * trick the range uses. The work itself is the ink, which is what a range's
                     * filled part and a ring's dot take, so the bar that carries the result of a
                     * decision and the controls that asked for it read as one system. No state
                     * edges it, because a person cannot reach a bar: the keyboard never stands on
                     * it and a hand that points at it changes nothing about the work.
                     *
                     * The floor is the range's, for the same reason and more so: at zero the
                     * filled part asks for nothing at all, so a bar nobody sized has no width to
                     * divide. */
                    [CF_ROLE_PROGRESS] = {.base = {.height = PX(10.0f),
                                                   .min_width = PX(160.0f),
                                                   .background = {.present = true,
                                                                  .value = RGBA(212, 212, 212)},
                                                   .border_color = {.present = true,
                                                                    .value = RGBA(212, 212, 212)},
                                                   .border = {PX(1.0f),
                                                              PX(1.0f), PX(1.0f), PX(1.0f)},
                                                   .margin = MARGINS,
                                                   .flex_shrink = SHRINK,
                                                   .radius = 5.0f},
                                          /* A page that paused its work says so on the bar, and the
                                           * paused bar steps back to #e5e5e5 - the tone every other
                                           * family in this table wears when it stops answering. It
                                           * has to be a step back rather than a step forward: a bar
                                           * is measured by the ink inside it, so the well is the
                                           * one part that can carry the stopped look without
                                           * competing with the mark. */
                                          .disabled = {.background = {.present = true,
                                                                      .value = RGBA(229, 229, 229)},
                                                       .border_color = {.present = true,
                                                                        .value =
                                                                            RGBA(229, 229, 229)}}},
                },
};

const cf_theme *cf_theme_default(void) {
    return &theme;
}
