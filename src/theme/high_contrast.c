#include "cf/style.h"

/*
 * A static initializer must be a constant expression, which the runtime
 * constructors CF_COLOR and CF_PX are not: the theme spells its colors as
 * four bytes and its lengths as kind and value, through these two.
 */
#define RGBA(red, green, blue) {(red), (green), (blue), 255u}
#define PX(value) {CF_LENGTH_PX, (value)}

/*
 * The table for a page whose reader asked for more contrast, stated as the pairs a person
 * actually reads rather than as a second palette.
 *
 * Three rules separate it from the neutral scale, and every one of them is a number the
 * `theme_resolve` tier computes over the whole table:
 *
 * - Text sits at 7:1 or better, which is WCAG's AAA figure rather than the 4.5 the shipped scale
 *   clears. Every fill the table owns carries one of its two reading tones at that figure,
 *   in every state a family can be painted in.
 * - Surfaces are separated by edges, not by tone. #f5f5f5 cards on a #fafafa page are a
 *   1.05:1 step that a person with low contrast sensitivity does not see at all, so this
 *   table hands the same job to a black line, which reads 21:1 wherever it is drawn. The
 *   wells that remain (#f0f0f0, #e0e0e0) are steps a hand can see and black text still
 *   reads on at 18.4:1 and 15.9:1.
 * - Curves are dropped except where a shape carries meaning: a rounded corner thins its own
 *   line at the arc, and the radio's ring is the one shape that says "one of a group" before
 *   any mark is drawn. So every radius is zero but that ring's, which stays half its box.
 *
 * The keyboard's mark is the only non-neutral tone the table states: #0040ff, which clears
 * 6.6:1 on every light fill a focused box can wear and 3.2:1 on the black square of a checked
 * switch. The one family that rests dark - the accent a button wears - takes a white ring
 * instead, at 21:1 on its own fill. A single ring tone cannot serve both: a tone that reads
 * 4.5:1 on black and on white at once would have to hold a luminance between 0.175 and 0.183,
 * which is one grey and a rounding, and that grey falls under the ask on the #f0f0f0 well. The
 * tier walks all three grounds, so the two ring tones are arithmetic rather than a style.
 */

/*
 * As in the neutral scale, a resting box states its margins and its shrink: the zero length
 * reads as auto, which would center a widget rather than let its container place it, and
 * shrink zero would have a row of themed boxes run past a narrowing window instead of
 * repacking. See src/theme/default.c for the longer form of both.
 */
#define MARGINS {PX(0.0f), PX(0.0f), PX(0.0f), PX(0.0f)}
#define SHRINK 1.0f
/* Every edge this table draws is a line a person is meant to see, so none of them is thinner
 * than a point, and the focus ring is not asked to be found in a hairline. */
#define EDGE {PX(1.0f), PX(1.0f), PX(1.0f), PX(1.0f)}

/* The target a switch and a ring are struck at: the neutral scale's twenty points, four more,
 * because a mark that has to be seen against a fill also has to be hit by a hand that cannot
 * see the fill it is on. */
#define SQUARE 24.0f

static const cf_theme
    theme =
        {
            .page = {.background = {.present = true, .value = RGBA(255, 255, 255)},
                     .margin = MARGINS,
                     .flex_shrink = SHRINK},
            .bar = {.background = {.present = true, .value = RGBA(255, 255, 255)},
                    .border_color = {.present = true, .value = RGBA(0, 0, 0)},
                    .border = EDGE,
                    .margin = MARGINS,
                    .flex_shrink = SHRINK},
            .body = {.background = {.present = true, .value = RGBA(255, 255, 255)},
                     .border_color = {.present = true, .value = RGBA(0, 0, 0)},
                     .border = EDGE,
                     .margin = MARGINS,
                     .flex_shrink = SHRINK},
            .ink = RGBA(0, 0, 0),
            /* The secondary tone is a step in weight rather than a fade. #525252 - what the
             * neutral scale uses - sits 7.5:1 under its ink, which is where a reader who asked
             * for contrast stops being able to tell a heading from its body copy. */
            .muted = RGBA(51, 51, 51),
            .on_ink = RGBA(255, 255, 255),
            .variants =
                {
                    [CF_ROLE_BUTTON] =
                        {.base = {.background = {.present = true, .value = RGBA(0, 0, 0)},
                                  .border_color = {.present = true, .value = RGBA(0, 0, 0)},
                                  .border =
                                      EDGE,
                                  .padding =
                                      {PX(12.0f), PX(8.0f), PX(12.0f), PX(8.0f)},
                                  .margin =
                                      MARGINS,
                                  .flex_shrink = SHRINK},
                         /* The hand's two steps stay dark enough to carry white text at 12.6:1
                          * and 8.45:1: a label that goes unread at the moment a person commits to
                          * it is the failure this whole table exists to avoid. */
                         .hovered =
                             {.background = {.present = true, .value = RGBA(51, 51, 51)}},
                         .pressed =
                             {.background = {.present = true, .value = RGBA(77, 77, 77)}},
                         .focused =
                             {.border_color = {.present = true, .value = RGBA(255, 255, 255)}},
                         .disabled = {.background = {.present = true, .value = RGBA(240, 240, 240)},
                                      .border_color = {.present = true, .value = RGBA(0, 0, 0)}}},
                    [CF_ROLE_FIELD] =
                        {.base = {.background = {.present = true, .value = RGBA(255, 255, 255)},
                                  .border_color = {.present = true, .value = RGBA(0, 0, 0)},
                                  .border =
                                      EDGE,
                                  .padding = {PX(8.0f), PX(6.0f), PX(8.0f), PX(6.0f)},
                                  .margin =
                                      MARGINS,
                                  .flex_shrink = SHRINK,
                                  .clips_content = true},
                         .hovered = {.border_color = {.present = true, .value = RGBA(89, 89, 89)}},
                         .focused = {.border_color = {.present = true, .value = RGBA(0, 64, 255)},
                                     /* The caret is the ink the bytes are drawn in, so it stands at
                                      * 21:1 on the well. The band is the one place this table
                                      * leaves black and white behind: yellow carries the same black
                                      * letters at 19.6:1 - 13.9 for the neutral scale's #bfdbfe -
                                      * and a run a person has chosen should not be the weakest mark
                                      * on the page. */
                                     .caret = {.present = true, .value = RGBA(0, 0, 0)},
                                     .selection = {.present = true, .value = RGBA(255, 255, 0)},
                                     .marked = {.present = true, .value = RGBA(0, 64, 255)}},
                         .disabled =
                             {.background = {.present = true, .value = RGBA(240, 240, 240)}}},
                    [CF_ROLE_LIST] =
                        {.hovered = {.background = {.present = true, .value = RGBA(240, 240, 240)}},
                         /* The edge rather than the fill, as in the neutral scale: a row already
                          * wears the hover's well under a hand, and a focus the eye cannot tell
                          * from a mouse says nothing about where Enter lands. */
                         .focused = {.border_color = {.present = true, .value = RGBA(0, 64, 255)}}},
                    /* The track a thumb rides in: #4d4d4d is the pressed tone of the button above,
                     * so the tone this page uses for "a hand is on it" is also the tone it uses
                     * for "work can move along here", and white text still reads on it at 8.45:1.
                     */
                    [CF_ROLE_SCROLL] = {.base = {.background = {.present = true,
                                                                .value = RGBA(77, 77, 77)},
                                                 .margin = MARGINS,
                                                 .flex_shrink = SHRINK}},
                    [CF_ROLE_IMAGE] =
                        {
                            .base = {.background = {.present = true, .value = RGBA(240, 240, 240)},
                                     .border_color = {.present = true, .value = RGBA(0, 0, 0)},
                                     .border = EDGE,
                                     .margin = MARGINS,
                                     .flex_shrink = SHRINK}},
                    [CF_ROLE_CHECKBOX] =
                        {
                            .base = {.width = PX(SQUARE),
                                     .height =
                                         PX(SQUARE),
                                     .background = {.present = true, .value = RGBA(255, 255, 255)},
                                     .border_color = {.present = true, .value = RGBA(0, 0, 0)},
                                     .border =
                                         EDGE,
                                     .margin =
                                         MARGINS,
                                     .flex_shrink = SHRINK},
                            /* The switch's mark is its fill, as everywhere else, and the states
                             * below it touch only the edge: a box that lost its answer under a hand
                             * would be saying two different things at once. */
                            .checked = {.background = {.present = true, .value = RGBA(0, 0, 0)},
                                        .border_color = {.present = true, .value = RGBA(0, 0, 0)}},
                            .hovered = {.border_color = {.present = true,
                                                         .value = RGBA(89, 89, 89)}},
                            .pressed = {.border_color = {.present = true,
                                                         .value = RGBA(51, 51, 51)}},
                            .focused = {.border_color = {.present = true,
                                                         .value = RGBA(0, 64, 255)}},
                            .disabled = {.background =
                                             {.present = true, .value = RGBA(240, 240, 240)},
                                         .border_color = {.present = true,
                                                          .value = RGBA(89, 89, 89)}}},
                    [CF_ROLE_SLIDER] =
                        {.base = {.height = PX(12.0f),
                                  /* The floor is the theme's, not the page's: a bar states no width
                                   * of its own, so inside a hugging row it would collapse to the
                                   * measure of its mark. See the note on the bar family below. */
                                  .min_width = PX(160.0f),
                                  .background = {.present = true, .value = RGBA(240, 240, 240)},
                                  .border_color = {.present = true, .value = RGBA(0, 0, 0)},
                                  .border =
                                      EDGE,
                                  .margin =
                                      MARGINS,
                                  .flex_shrink = SHRINK},
                         .hovered =
                             {.border_color = {.present = true, .value = RGBA(89, 89, 89)}},
                         .pressed =
                             {.border_color = {.present = true, .value = RGBA(51, 51, 51)}},
                         /* The ring is walked against the well it borders and against the page, at
                          * the ask this table makes of every mark, and the ink the widget fills the
                          * bar with is the page's own - 18.4:1 on that same well - so the number a
                          * person is setting stays the clearest thing on the line while the
                          * keyboard is standing on it. */
                         .focused =
                             {.border_color = {.present = true, .value = RGBA(0, 64, 255)}},
                         .disabled = {.background = {.present = true, .value = RGBA(240, 240, 240)},
                                      .border_color = {.present = true,
                                                       .value = RGBA(89, 89, 89)}}},
                    [CF_ROLE_RADIO] =
                        {.base = {.width = PX(SQUARE),
                                  .height =
                                      PX(SQUARE),
                                  .background = {.present = true, .value = RGBA(255, 255, 255)},
                                  .border_color = {.present = true, .value = RGBA(0, 0, 0)},
                                  .border =
                                      EDGE,
                                  .margin =
                                      MARGINS,
                                  .flex_shrink = SHRINK,
                                  /* Half the box: the one curve the table keeps, because the round
                                   * of a ring is what tells a group's option from a switch. */
                                  .radius =
                                      SQUARE * 0.5f},
                         .checked = {.border_color = {.present = true, .value = RGBA(51, 51, 51)}},
                         .hovered = {.border_color = {.present = true, .value = RGBA(89, 89, 89)}},
                         .pressed = {.border_color = {.present = true, .value = RGBA(0, 0, 0)}},
                         .focused = {.border_color = {.present = true, .value = RGBA(0, 64, 255)}},
                         .disabled = {.background = {.present = true, .value = RGBA(240, 240, 240)},
                                      .border_color = {.present = true,
                                                       .value = RGBA(89, 89, 89)}}},
                    [CF_ROLE_PROGRESS] = {.base =
                                              {
                                                  .height = PX(10.0f),
                                                  .min_width = PX(160.0f),
                                                  .background = {.present = true,
                                                                 .value = RGBA(240, 240, 240)},
                                                  .border_color = {.present = true,
                                                                   .value = RGBA(0, 0, 0)},
                                                  .border = EDGE,
                                                  .margin = MARGINS,
                                                  .flex_shrink = SHRINK},
                                          /* A stopped bar steps back the way every other family
                                           * here does, and keeps the ink inside it at 15.9:1: a
                                           * paused job still has to say how far it got, and on this
                                           * table that is the one thing its well may not cost. */
                                          .disabled = {.background = {.present = true,
                                                                      .value = RGBA(224, 224, 224)},
                                                       .border_color = {.present = true,
                                                                        .value = RGBA(89, 89,
                                                                                      89)}}},
                },
};

const cf_theme *cf_theme_high_contrast(void) {
    return &theme;
}
