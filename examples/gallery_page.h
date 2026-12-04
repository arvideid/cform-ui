#ifndef CF_EXAMPLES_GALLERY_PAGE_H
#define CF_EXAMPLES_GALLERY_PAGE_H

/*
 * The gallery's whole page, header-only so two drivers compile it: the window
 * program (gallery.c) and the headless tier (tests/unit/gallery_headless.c).
 * A second translation unit would make every helper here static and unreachable
 * from the other, and the page is exactly the code a custom host must be able
 * to place in its own frame loop, so there is no library to carve out and no
 * rule the two drivers could fall out of step over. What the page reads between
 * frames - a theme, two faces, the buffers a field edits, the line a handler
 * writes - is one gallery_host each driver keeps for itself and hands the run as
 * its build's user data, so a driver can say which of its own values a frame
 * moved and the page can hold nothing the driver cannot see.
 */

#include <stdio.h>

#include "cf/build.h"
#include "cf/widget.h"

#define WINDOW_WIDTH 900u
#define WINDOW_HEIGHT 620u

/* Where the drag stops. Every chapter reads at this width and the sweep of them
 * overflows nothing; below it a stated number - a chapter number beside its
 * title, a box with padding on both sides - has less line than the smallest
 * piece it is made of, and the page can only be cut or pushed out. */
#define WINDOW_MIN_WIDTH 360u
#define WINDOW_MIN_HEIGHT 240u

/* The document's own measure: one column of chapters, each a card, each with
 * the room a heading, a paragraph and something to try need. */
#define PAGE_PADDING 24.0f
#define CHAPTER_GAP 20.0f
#define CARD_PADDING 16.0f
#define CARD_GAP 12.0f

/* The widest the document grows. A window broader than this gets the page
 * centred in it rather than a paragraph a mile long: filling every pixel is what
 * a responsive layout does at the sizes a reader sits at, not past them. */
#define PAGE_MAX_WIDTH 900.0f

/* The panel's geometry is stated rather than measured: the thumb has to be
 * placed by the numbers the scroller will read, and no layout has run when the
 * build declares it. */
#define PANEL_VIEWPORT 180.0f
#define PANEL_ROW 60.0f
#define PANEL_ROWS 8u
#define PANEL_TRACK 10.0f

#define LIST_VIEWPORT 200.0f
#define LIST_ROW 34.0f
#define LIST_ROWS 40u

/* Four boxes, in a strip tall enough for the cross axis to have something to
 * do with them. */
#define STRIP_HEIGHT 200.0f
#define STRIP_ITEM 40.0f
#define STRIP_BOXES 4u

/* An empty buffer measures no line, so the field has to state the height it
 * keeps open until something is typed into it. */
#define FIELD_HEIGHT 34.0f

/* The strip chapter fifteen stands under a run an input method is still deciding. Its height is
 * stated so the headless tier can ask for the strip by the box it was given, and the room under
 * the field is the same number plus a point or two so the strip lands on the card rather than on
 * the line below it. */
#define CANDIDATE_BAND 6.0f

/* What the text demo pinches its well to. Stated in points rather than as a
 * percentage: a percentage declared inside a measuring pass waits for the
 * arranging one, so an auto-height ancestor books the height of the wider run
 * and paints the narrower, and the last lines land outside the box. */
#define TEXT_NARROW 380.0f

/* The floor a grid cell keeps for itself, so a track the content does not fill
 * is still a box a reader can see the edge of. */
#define GRID_CELL 44.0f

/* The group chapter's options and the name every one of them is keyed under. Three is the smallest
 * number that shows a walk: an arrow has somewhere to go that is neither end. */
#define SPEED_GROUP "speed"
#define SPEED_OPTIONS 3u

/* How much the field's value may hold, named once because two places have to agree on
 * it: the buffer the host carries and the keyed block that remembers a submitted copy. */
#define TYPED_BYTES 64u

/* The lane the puck crosses and how long a run of it takes. The lane's width is
 * stated in points rather than stretched because the build places the puck by
 * the number the tween holds, and no layout has run to say how wide anything
 * is when the declaration is made. */
#define SLIDE_TRAVEL 360.0f
#define SLIDE_PUCK 40.0f
#define SLIDE_SECONDS 0.9f

/* What a drag keeps between the press that starts it and the moves that
 * follow: where the hand took hold of the thumb, and the offset then. */
typedef struct thumb_drag {
    bool active;
    cf_point grab;
    float offset;
} thumb_drag;

/*
 * What the run owns and a frame does not.
 *
 * The faces a driver opened, the image it uploaded, the buffers a field edits in place
 * and the lines a handler writes for the next frame to read. All of it lives in one
 * block the driver keeps on its own stack and hands to every build, so a second window
 * in the same process draws a second page instead of a second reader of the same bytes.
 * These objects used to sit at file scope, which is the one thing a host fitting the
 * framework into its own program cannot do twice.
 *
 * `ctx` is the context the last build ran in. An event handler is handed the host and
 * nothing else - a cf_event carries no context - and it needs one to reach the keyed
 * blocks the chapters keep their counters in. Every build writes it, so it is only ever
 * read during the frame that wrote it.
 */
typedef struct gallery_host {
    cf_ctx *ctx;

    const cf_theme *theme;
    /* The second design system chapter seventeen swaps to. It lives in the block the driver
     * keeps rather than in a keyed one because a context borrows the table it is named: the
     * theme has to stand for every frame after the swap, and a cf_state block is free to move
     * when it grows. */
    cf_theme dense;
    /* A preference the person holds rather than the page, so it lives in the context the engine
     * reads and not in a block this file keeps: chapter nine's tween lands at its destination on
     * the strength of it, and chapter twenty-one's mark stops turning over on the same word. The
     * host that opens a real run fills cf_app_config's field from its own platform - nothing in
     * this framework reads an OS setting - and this page's button says the same word by hand. */
    cf_font body_font;
    cf_font title_font;
    cf_text_stack body;
    cf_text_stack title;
    cf_image_content logo;

    /* The buffer the field edits in place: its extent is the host's to own, so it
     * outlives every frame that declares the field. */
    char typed_bytes[TYPED_BYTES];
    cf_text_edit typed;

    /* The second field's buffer, in the mode that breaks lines: the same widget, the
     * same kind of extent, a different word about what Enter means. */
    char memo_chars[96];
    cf_text_edit memo;

    /* The buffer of the box a method is deciding: the run it hands over is kept beside
     * the value rather than inside it, so committing is the only way the bytes get in. */
    char composed_chars[48];
    cf_text_edit composed;

    /* The buffer of the field that has a caption named rather than drawn inside it. */
    char related_chars[48];
    cf_text_edit related;

    /* The buffer of the field the caret chapter opens: the mark belongs to whoever holds the
     * keyboard, so the chapter needs a box of its own rather than a second reader of another's. */
    char blink_chars[48];
    cf_text_edit blink;

    /* The buffer of the field the louder table is read in: the chapter is about marks a person
     * looks for, so it needs a box of its own rather than a second reader of another's value. */
    char loud_chars[48];
    cf_text_edit loud;

    /* The buffer of the field that reads from the other edge. Its value is seeded below, because
     * the chapter is about where a line's ink comes from and an empty box states nothing about the
     * letters that would fill it. */
    char rtl_chars[48];
    cf_text_edit rtl;

    /* Eight panel boxes and eight list rows are ever named at once, and a ring of eight
     * each never rewrites bytes a label in the same frame still points at. The two keep
     * separate rings because both declare in one frame. */
    char row_bytes[8u][16u];
    char panel_bytes[8u][16u];

    /* Generated, not fetched: the repo carries no binary it can regenerate. */
    uint8_t checker[8u * 8u * 4u];

    /* The lines that report state, each into its own buffer: the frame that writes the
     * bytes is the frame that borrows them. */
    char status_bytes[32];
    char echo_bytes[96];
    char submit_bytes[96];
    char change_bytes[64];
    char memo_bytes[96];
    char list_bytes[64];
    char motion_bytes[96];
    char keyboard_bytes[96];
    char leaving_bytes[96];
    char spoken_bytes[64];
    char live_bytes[64];
    char again_bytes[64];
    char caption_bytes[96];
    char relate_bytes[96];
    char compose_bytes[128];
    /* The switch chapter's line: what its boxes hold and how often one of them was
     * asked for. */
    char switch_bytes[128];
    /* The theme chapter's line: which table the frame was built from, read back out of that
     * table rather than from the bit that chose it. */
    char theme_bytes[64];
    /* The louder table's line: the two ratios the table in force computes for the page's own text
     * and for the mark a keyboard hand leaves in a field. */
    char loud_bytes[96];
    /* The range chapter's line: how often the page was told a number moved, and which numbers
     * its own bars hold now. */
    char range_bytes[128];
    /* The group chapter's line: which option its own number names, and how many picks the page was
     * told about. */
    char group_bytes[128];
    /* The bar chapter's line: the number the page's own block holds and whether the page is still
     * reporting it. */
    char work_bytes[96];
    /* The caret chapter's line: which way the ask stands, and how often the page has been built in
     * the meantime. */
    char caret_bytes[128];
    /* The direction chapter's line: what the value holds, where its mark stands, and which edge the
     * paragraph travels from - three readings of the same buffer, one of which the switch moves. */
    char rtl_bytes[128];
} gallery_host;

/* An optional colour is a stated flag and a value; a design system names the value and means
 * it, which is the whole of what this helper says. */
static cf_opt_color stated(uint8_t red, uint8_t green, uint8_t blue) {
    return (cf_opt_color){.present = true, .value = CF_COLOR(red, green, blue)};
}

/*
 * The same page in another set of numbers.
 *
 * A theme is one struct: three surfaces, three text tones and a variant set per widget family, so
 * a page that reads a different table changes wholly rather than box by box. This one starts from
 * the default and is then moved - dark surfaces, inks pushed to black and white, rings that clear
 * 3:1 on whichever side of the edge they draw, and controls a step denser. Only the two readings
 * quoted below are stated as ratios; the rest are named so a person can see the page rather than a
 * colour that nearly matches it.
 */
static cf_theme other_system(void) {
    cf_theme dark = *cf_theme_default();

    dark.page.background = stated(0, 0, 0);
    dark.bar.background = stated(23, 23, 23);
    dark.bar.border_color = stated(82, 82, 82);
    dark.body.background = stated(23, 23, 23);
    dark.body.border_color = stated(82, 82, 82);
    dark.ink = CF_COLOR(250, 250, 250);
    dark.muted = CF_COLOR(163, 163, 163);
    dark.on_ink = CF_COLOR(23, 23, 23);

    /* The accent turns over: what was a dark button on a light page is a light button on a dark
     * one, and the hand's marks stay a step off the fill in either direction. #fafafa on #0a0a0a
     * is 19:1 - the same reading the default theme's ink gives on its light card.
     *
     * The focus ring is the one mark carried across untouched rather than inverted with everything
     * else. It is a mid grey chosen to clear 3:1 on both sides of an edge, which is the property a
     * ring needs on a page that has turned itself over: against the light fill it now borders it
     * reads 3.7:1 and against the black field 5.5:1, while the grey this chapter first stated - the
     * hover's own 163 - sat 2.4:1 on the light fill and vanished into it. A tier checks the number;
     * a swap that repaints every tone is how a mark like that gets lost. */
    dark.variants[CF_ROLE_BUTTON].base.background = stated(250, 250, 250);
    dark.variants[CF_ROLE_BUTTON].base.border_color = stated(250, 250, 250);
    dark.variants[CF_ROLE_BUTTON].base.padding =
        (cf_box){CF_PT(10.0f), CF_PT(6.0f), CF_PT(10.0f), CF_PT(6.0f)};
    dark.variants[CF_ROLE_BUTTON].hovered.background = stated(212, 212, 212);
    dark.variants[CF_ROLE_BUTTON].pressed.background = stated(163, 163, 163);
    dark.variants[CF_ROLE_BUTTON].disabled.background = stated(38, 38, 38);
    dark.variants[CF_ROLE_BUTTON].disabled.border_color = stated(64, 64, 64);

    /* The typed box is the one place where 3:1 is not enough: its letters sit on its own fill, so
     * #fafafa on #0a0a0a carries them and the ring states its edge against both. */
    dark.variants[CF_ROLE_FIELD].base.background = stated(10, 10, 10);
    dark.variants[CF_ROLE_FIELD].base.border_color = stated(82, 82, 82);
    dark.variants[CF_ROLE_FIELD].base.padding =
        (cf_box){CF_PT(6.0f), CF_PT(4.0f), CF_PT(6.0f), CF_PT(4.0f)};
    dark.variants[CF_ROLE_FIELD].hovered.border_color = stated(115, 115, 115);
    dark.variants[CF_ROLE_FIELD].focused.border_color = stated(250, 250, 250);
    dark.variants[CF_ROLE_FIELD].focused.caret = stated(250, 250, 250);
    dark.variants[CF_ROLE_FIELD].focused.selection = stated(30, 64, 175);
    dark.variants[CF_ROLE_FIELD].focused.marked = stated(147, 197, 253);
    dark.variants[CF_ROLE_FIELD].disabled.background = stated(38, 38, 38);

    dark.variants[CF_ROLE_LIST].hovered.background = stated(38, 38, 38);
    dark.variants[CF_ROLE_LIST].focused.border_color = stated(250, 250, 250);
    dark.variants[CF_ROLE_SCROLL].base.background = stated(64, 64, 64);
    dark.variants[CF_ROLE_IMAGE].base.background = stated(38, 38, 38);

    /* And the switch: a step smaller, on the well's own tone, filled with the same light the
     * button wears when it is the page's accent. */
    dark.variants[CF_ROLE_CHECKBOX].base.width = CF_PT(16.0f);
    dark.variants[CF_ROLE_CHECKBOX].base.height = CF_PT(16.0f);
    dark.variants[CF_ROLE_CHECKBOX].base.background = stated(10, 10, 10);
    dark.variants[CF_ROLE_CHECKBOX].base.border_color = stated(82, 82, 82);
    dark.variants[CF_ROLE_CHECKBOX].checked.background = stated(250, 250, 250);
    dark.variants[CF_ROLE_CHECKBOX].checked.border_color = stated(250, 250, 250);
    dark.variants[CF_ROLE_CHECKBOX].hovered.border_color = stated(163, 163, 163);
    dark.variants[CF_ROLE_CHECKBOX].pressed.background = stated(163, 163, 163);
    dark.variants[CF_ROLE_CHECKBOX].focused.border_color = stated(250, 250, 250);
    dark.variants[CF_ROLE_CHECKBOX].disabled.background = stated(38, 38, 38);
    dark.variants[CF_ROLE_CHECKBOX].disabled.border_color = stated(64, 64, 64);

    /* And the bar: the same mid tone the scroll track wears, so a range reads as the track it is
     * drawn over. The filled part and the mark take the system's ink, which is the light this
     * page turned its text into, and #fafafa on #404040 is 9.9:1 - the reading a person needs of
     * a bar they are about to drag, and a tier's business to keep true. */
    dark.variants[CF_ROLE_SLIDER].base.background = stated(64, 64, 64);
    dark.variants[CF_ROLE_SLIDER].base.border_color = stated(64, 64, 64);
    dark.variants[CF_ROLE_SLIDER].hovered.border_color = stated(115, 115, 115);
    dark.variants[CF_ROLE_SLIDER].pressed.border_color = stated(163, 163, 163);
    dark.variants[CF_ROLE_SLIDER].focused.border_color = stated(250, 250, 250);
    dark.variants[CF_ROLE_SLIDER].disabled.background = stated(38, 38, 38);
    dark.variants[CF_ROLE_SLIDER].disabled.border_color = stated(64, 64, 64);

    return dark;
}

/*
 * The value chapter twenty-two seeds into its box, and the sentence it lays above the box. Both are
 * Latin on purpose: the face this page downloads carries Latin, so what a person sees when the
 * switch flips is the paragraph's edge moving under letters that keep their own order - which is
 * the whole of what the direction says about text the face can draw. The letters that travel left
 * of their own accord are measured, laid and careted in the tiers, where the walk is judged against
 * numbers instead of a face.
 */
static const char rtl_words[] = "cform lays 2026 lines of text";
static const char rtl_value[] = "cform 2026";

/*
 * The faces become the stacks, and the fallback pixels get drawn.
 *
 * A driver opens the two faces it wants - the window reads files, the headless tier
 * answers with a table - and hands them here, because a stack that names a face the
 * platform refused to open measures no line at all: the count says so rather than
 * guessing. The checker is what the logo falls back to when no image path was given.
 */
static void gallery_host_open(gallery_host *host, cf_font body_font, cf_font title_font) {
    host->body_font = body_font;
    host->title_font = title_font;
    host->body =
        (cf_text_stack){.fonts = &host->body_font, .count = body_font.ops != NULL ? 1u : 0u};
    host->title =
        (cf_text_stack){.fonts = &host->title_font, .count = title_font.ops != NULL ? 1u : 0u};
    host->typed = (cf_text_edit){.chars = host->typed_bytes, .capacity = sizeof host->typed_bytes};
    host->memo = (cf_text_edit){.chars = host->memo_chars, .capacity = sizeof host->memo_chars};
    host->composed =
        (cf_text_edit){.chars = host->composed_chars, .capacity = sizeof host->composed_chars};
    host->related =
        (cf_text_edit){.chars = host->related_chars, .capacity = sizeof host->related_chars};
    host->blink = (cf_text_edit){.chars = host->blink_chars, .capacity = sizeof host->blink_chars};

    /* Seeded once for the same reason chapter twenty-one's box is: a field with bytes in it shows
     * the tone the table draws text in, which is the reading this chapter is about. */
    const int loud_seeded = snprintf(host->loud_chars, sizeof host->loud_chars, "%s", "read me");

    host->loud = (cf_text_edit){.chars = host->loud_chars,
                                .capacity = sizeof host->loud_chars,
                                .length = loud_seeded > 0 ? (uint32_t)loud_seeded : 0u,
                                .caret = loud_seeded > 0 ? (uint32_t)loud_seeded : 0u};

    /* Written once, into the extent the host owns: the field edits these bytes in place, so what
     * the chapter shows is a value a person is adding to rather than one the frame keeps resetting.
     */
    const int seeded = snprintf(host->rtl_chars, sizeof host->rtl_chars, "%s", rtl_value);

    host->rtl = (cf_text_edit){.chars = host->rtl_chars,
                               .capacity = sizeof host->rtl_chars,
                               .length = seeded > 0 ? (uint32_t)seeded : 0u,
                               .caret = seeded > 0 ? (uint32_t)seeded : 0u};

    for (uint32_t i = 0u; i < 64u; ++i) {
        uint8_t *pixel = &host->checker[i * 4u];
        pixel[0] = pixel[1] = pixel[2] = ((i / 8u + i % 8u) & 1u) != 0u ? 150u : 60u;
        pixel[3] = 255u;
    }

    host->dense = other_system();
}

/*
 * The eight rules a chip picks. The names are what the chips read and the
 * numbers what the strip reads: one list, written twice, so a rule added to
 * one belongs beside the same word in the other.
 */
enum {
    RULE_ROW,
    RULE_COLUMN,
    RULE_WRAP,
    RULE_GAP,
    RULE_RADIUS,
    RULE_CLAMP,
    RULE_ALIGN,
    RULE_OVERLAY
};

static const char *const rule_names[] = {"row",    "column", "wrap",  "gap",
                                         "radius", "clamp",  "align", "overlay"};
#define RULE_COUNT (uint32_t)(sizeof rule_names / sizeof rule_names[0])

/* The state each chapter reads back: keyed blocks in the arena that outlives
 * the frame, so a rebuild cannot lose what a click wrote. */
static uint32_t *click_count(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "clicks"), sizeof(uint32_t));
}

static bool *switch_off(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "off"), sizeof(bool));
}

static bool *narrow_text(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "narrow"), sizeof(bool));
}

/* Which of the two design systems the page is reading: a bit chapter seventeen's switch holds,
 * read by the build that names the theme rather than written by a handler. */
static bool *dark_page(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "dark"), sizeof(bool));
}

/* Whether the page was asked for the louder table: a second bit held the same way chapter
 * seventeen's is, and read by the build that names the theme rather than written by a handler. */
static bool *loud_page(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "loud"), sizeof(bool));
}

static bool *badge_in_flow(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "flow"), sizeof(bool));
}

static uint32_t *picked_rule(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "rule"), sizeof(uint32_t));
}

static uint32_t *picked_plan(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "plan"), sizeof(uint32_t));
}

static uint32_t *picked_ease(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "ease"), sizeof(uint32_t));
}

/* Which chip the keyboard chapter's row last answered. The number is what the
 * press carries, so the one handler behind the pointer and the key has nothing
 * to look the name up in. */
static uint32_t *answered_chip(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "answered"), sizeof(uint32_t));
}

/* Which edge chapter twenty-two's paragraphs travel from. Held by the page rather than by the
 * widget: the direction is a word about the text, and the text belongs to whoever wrote it. */
static bool *rtl_page(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "rtl"), sizeof(bool));
}

/* Whether the keyboard chapter has a second control in its row. One press adds it
 * and one press takes it away, which is the whole of a dialog as far as the
 * keyboard is concerned: the box that held the focus stops being declared. */
static bool *dialog_box(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "dialog"), sizeof(bool));
}

/* Whether the relation chapter declares its note this frame. The button's own name never changes,
 * so the box that carries the relation is the same box on both sides of the press. */
static bool *note_box(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "note"), sizeof(bool));
}

/* The bits the switch chapter's boxes are declared from. They live in the keyed block because the
 * widget that flips one writes the caller's bool and nothing else: the box paints what the page
 * holds, so a rebuild reads the same bit back. */
static bool *switch_held(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "switched"), sizeof(bool));
}

/* The second box's bit, moved by a hand and never reported: whether a control can be reached has
 * nothing to do with whether anyone asked to be told. */
static bool *switch_unasked(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "unasked"), sizeof(bool));
}

/* The third box's bit. Nothing moves it - the build switches the box off every frame, and an
 * off box is refused by the node layer before any handler of ours is reached. */
static bool *switch_shut(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "shut"), sizeof(bool));
}

/* How many asks reached the page from the one box that answers for them, which is the number the
 * line under the row counts. */
static uint32_t *switch_asks(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "asks"), sizeof(uint32_t));
}

static void a_switch_answers(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    uint32_t *asks = switch_asks(ctx);

    if (asks != NULL) {
        (*asks)++;
    }
}

/* The numbers the range chapter's bars are declared from, in the keyed blocks the page holds. The
 * widget writes the caller's float and nothing else, so a page that decides to move a number
 * itself has only to move it before the next build - and a rebuild paints the bar where the block
 * now stands. */
static float *range_held(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "range"), sizeof(float));
}

/* The second bar's number, moved by a hand and never reported: the same separation a switch's
 * silent square keeps, over a value instead of a bit. */
static float *range_unasked(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "range unheard"), sizeof(float));
}

/* The third bar's number. Nothing moves it, because the bar answers neither hand. */
static float *range_shut(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "range shut"), sizeof(float));
}

/* Whether the bars have been stood up yet. A control's number belongs to the page, so where the
 * marks start is the page's choice too, and stating it once - in the first frame that laid them -
 * keeps the answer out of the widget. */
static bool *range_seeded(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "range seeded"), sizeof(bool));
}

/* How many moves reached the page from the one bar that answers for them. */
static uint32_t *range_asks(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "range asks"), sizeof(uint32_t));
}

static void a_range_answers(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    uint32_t *asks = range_asks(ctx);

    if (asks != NULL) {
        (*asks)++;
    }
}

/*
 * The number the group chapter's marks are faces of, in the block that outlives the frame.
 *
 * A keyed block rather than a frame's own bytes for the reason a switch's bit is one: the press
 * that picks an option is handled in a dispatch, and the frame that says which one got picked is a
 * later one. A block starts zeroed and zero is the group's first option, so the page begins where
 * the widget would begin and says so by declaring the options it has.
 */
static int *group_answer(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, SPEED_GROUP), sizeof(int));
}

/* Whether the middle option is switched off this frame: the page taking an answer away from a
 * person who may still be standing on it with the keyboard. */
static bool *group_shut(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "speed shut"), sizeof(bool));
}

/* How many picks the group reported. The button that moves the number from outside adds nothing to
 * it, which is the difference between a control answering a hand and a page reading back what it
 * decided for itself. */
static uint32_t *group_picks(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "speed picks"), sizeof(uint32_t));
}

static void a_group_answers(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    uint32_t *picks = group_picks(ctx);

    if (picks != NULL) {
        (*picks)++;
    }
}

/* The words the page gives each of its three answers, named once so the caption a person reads, the
 * name a bridge is handed and the number the line quotes cannot drift apart. */
static const char *const speed_words[SPEED_OPTIONS] = {"Fastest", "Standard", "Economy"};

static const char *held_answer(int value) {
    return value >= 0 && (uint32_t)value < SPEED_OPTIONS ? speed_words[value] : "Nothing";
}

/* The page moving its own number with no control answering a hand: the next build reads it back, so
 * the mark and the ring follow it - the ring because only the option that matches the number takes
 * the keyboard, and the keyboard because the box it stood on stopped taking it. */
static void move_the_answer(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    int *const answer = group_answer(ctx);

    if (answer != NULL) {
        *answer = *answer + 1 < (int)SPEED_OPTIONS ? *answer + 1 : 0;
    }
}

/*
 * The number the bar chapter reads, in the block that outlives the frame.
 *
 * A bar is declared from a float the page owns, exactly as a range is, and the difference is all in
 * who writes it: a range's mark follows a hand, while this number moves because the page's work
 * did. The block starts zeroed, which is the honest start - nothing has been fetched yet - so the
 * page needs no seed of its own to say where its work began.
 */
static float *work_done(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "work done"), sizeof(float));
}

/* Whether the page is still reporting the work. The number keeps its value when this is on: a
 * measurement a page stops trusting is not a measurement that goes back to nothing. */
static bool *work_shut(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "work shut"), sizeof(bool));
}

/* A chunk of work done, added with no clamp: the bound belongs to whichever bar reads the number
 * and not to the bytes the page has, so a page may hold more than the end it drew. */
static void do_another_chunk(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    float *const done = work_done(ctx);

    if (done != NULL) {
        *done += 20.0f;
    }
}

/* The work begun again: the bar runs back to nothing, and the filled part with it. */
static void begin_again(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    float *const done = work_done(ctx);

    if (done != NULL) {
        *done = 0.0f;
    }
}

/* The one tween the motion chapter runs, in the keyed block that outlives the
 * frame it was aimed in. */
static cf_tween *slide_tween(cf_ctx *ctx) {
    return cf_tween_of(ctx, cf_ctx_key(ctx, "slide"));
}

/* Which end the tween is aimed at: the block carries the answer, so neither the
 * press that aims it nor the label that says so keeps a second copy. */
static bool aimed_far(const cf_tween *tween) {
    return tween != NULL && tween->to >= SLIDE_TRAVEL;
}

/* How many rows the list's factory was asked for this frame, read back under
 * the list as the virtualization it is meant to show. */
static uint32_t *rows_built(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "built"), sizeof(uint32_t));
}

/* What the field held the last time Enter asked that it be done with. The bytes go
 * into the keyed block rather than into the frame: the ask happens in a dispatch and
 * the line that says so is written by whichever build comes after it. */
static char *submitted(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "submitted"), TYPED_BYTES);
}

static void count_click(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    uint32_t *clicks = click_count(ctx);

    if (clicks != NULL) {
        *clicks += 1u;
    }
}

/* The field's submit: Enter on the box that holds the keyboard is asked of the node's
 * own handler, and the value is copied out of the buffer the field edits in place. The host
 * is what the handler is handed, because the buffer it copies from belongs to the run and not
 * to the frame; the context comes along with it, for the keyed block that remembers the copy. */
static void submit_entry(cf_event *event, void *user_data) {
    gallery_host *const host = user_data;

    (void)event;

    if (host == NULL) {
        return;
    }

    char *saved = submitted(host->ctx);

    if (saved != NULL) {
        snprintf(saved, sizeof host->typed_bytes, "%.*s", (int)host->typed.length,
                 host->typed.chars);
    }
}

/* How many times the field's value moved. The door hears the keys that wrote bytes and
 * not the ones that moved the caret, which is the difference a page that validates as you
 * type lives on: it re-reads the value here rather than on every arrow key. */
static uint32_t *change_count(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "changes"), sizeof(uint32_t));
}

static void note_change(cf_event *event, void *user_data) {
    cf_ctx *ctx = user_data;
    uint32_t *count = change_count(ctx);

    (void)event;

    if (count != NULL) {
        *count += 1u;
    }
}

static void clear_count(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    uint32_t *clicks = click_count(ctx);

    if (clicks != NULL) {
        *clicks = 0u;
    }
}

/* One handler for every switch on the page: the block it turns over arrives as
 * the user pointer rather than as a name to look up. A state block lives in the
 * arena that outlives the frame, so it is a stable address to hand a button. */
static void flip(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)ctx, (void)node;
    bool *held = user_data;

    if (held != NULL) {
        *held = !*held;
    }
}

/* The one switch on the page that holds no block of its own: the ask is the person's rather than
 * the page's, so it goes where the engine reads it. Both chapters that move obey the same word -
 * the mark stops turning over in twenty-one, and the trip below lands at its destination. */
static void ask_for_stillness(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    cf_set_reduce_motion(ctx, !cf_reduces_motion(ctx));
}

/* The keyboard chapter's way in. It writes the flag instead of turning it because a
 * button's name is its key in the diff, and a box that renames itself is a box
 * retired: the opener has to keep standing there while the keyboard comes back to it. */
static void open_box(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)ctx, (void)node;
    bool *held = user_data;

    if (held != NULL) {
        *held = true;
    }
}

/* The rule arrives as its index: a pointer wide enough for the number, so the
 * eight chips share one handler and the file keeps no table to look it up in. */
static void pick_rule(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node;
    uint32_t *rule = picked_rule(ctx);

    if (rule != NULL) {
        *rule = (uint32_t)(uintptr_t)user_data;
    }
}

static void pick_plan(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node;
    uint32_t *plan = picked_plan(ctx);

    if (plan != NULL) {
        *plan = (uint32_t)(uintptr_t)user_data;
    }
}

/* The chips carry the cf_ease ordinals, which are the numbers they select. */
static void pick_ease(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node;
    uint32_t *held = picked_ease(ctx);

    if (held != NULL) {
        *held = (uint32_t)(uintptr_t)user_data;
    }
}

static void chip_answers(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node;
    uint32_t *held = answered_chip(ctx);

    if (held != NULL) {
        *held = (uint32_t)(uintptr_t)user_data;
    }
}

/* One press aims the tween at whichever end it is not already holding: the
 * target is the number the block carries, so the chapter keeps no second copy of
 * it to fall out of step with. */
static void send_it(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    cf_tween *tween = slide_tween(ctx);
    const uint32_t *held = picked_ease(ctx);

    if (tween == NULL) {
        return;
    }

    cf_tween_to(tween, aimed_far(tween) ? 0.0f : SLIDE_TRAVEL, SLIDE_SECONDS,
                held != NULL ? (cf_ease)*held : CF_EASE_LINEAR);
}

/* The scrollbar's whole geometry in one place, so the thumb the build places
 * and the offset the drag writes are the same box's two readings. */
static cf_scrollbar panel_bar(void) {
    return (cf_scrollbar){
        .viewport = PANEL_VIEWPORT,
        .content = (float)PANEL_ROWS * PANEL_ROW,
        .track = {.x = 0.0f, .y = 0.0f, .width = PANEL_TRACK, .height = PANEL_VIEWPORT}};
}

static cf_scroll *panel_scroll(cf_ctx *ctx) {
    return cf_scroll_of(ctx, cf_ctx_key(ctx, "panel"));
}

/* The thumb holds the pointer from its press to its release, so the drag keeps
 * arriving here while the hand travels past the track. */
static void drag_thumb(cf_event *event, void *user_data) {
    cf_ctx *ctx = user_data;
    cf_scroll *held = panel_scroll(ctx);
    thumb_drag *drag = cf_state(ctx, cf_ctx_key(ctx, "thumb"), sizeof *drag);

    if (held == NULL || drag == NULL) {
        return;
    }

    if (event->type == CF_EVENT_POINTER_DOWN) {
        drag->grab = event->position;
        drag->offset = held->offset;
        drag->active = true;
        cf_capture(event);
        return;
    }

    if (event->type == CF_EVENT_POINTER_UP || event->type == CF_EVENT_POINTER_CANCEL) {
        /* A hand the window lost ends the drag the same way one that let go does:
         * the offset it was writing stays where the last move left it, and the
         * thumb stops following a pointer that is no longer over this page. */
        drag->active = false;
        return;
    }

    if (event->type == CF_EVENT_POINTER_MOVE && drag->active) {
        held->offset = cf_scroll_drag(panel_bar(), drag->grab, event->position, drag->offset);
    }
}

/* A surface with its own inner rhythm: the cards and wells differ only in the
 * theme box they start from and the space they keep. */
static cf_style inset_style(cf_style base, float padding, float gap) {
    cf_style style = base;
    style.padding = (cf_box){CF_PX(padding), CF_PX(padding), CF_PX(padding), CF_PX(padding)};
    style.row_gap = CF_PX(gap);

    return style;
}

/* The column every chapter's demo is: one thing under the next, with the
 * reading tone for whatever the demo says rather than the theme's. */
static cf_node demo_column(cf_ctx *ctx, float gap, const cf_node *children, uint32_t count) {
    cf_style column = cf_style_default();
    column.row_gap = CF_PX(gap);

    return cf_col(ctx, column, children, count);
}

/* A row of things a narrow window cannot hold side by side: what does not fit
 * the line comes round onto the next one instead of overhanging the card. The gap
 * is stated on both axes because a row that wraps needs the cross one as much as
 * the main. */
static cf_style wrap_row(float gap) {
    cf_style row = cf_style_default();
    row.wrap = CF_WRAP;
    row.column_gap = CF_PX(gap);
    row.row_gap = CF_PX(gap);
    row.align_items = CF_ALIGN_START;

    return row;
}

/* One line of text that takes the width its container gives it and breaks as
 * often as that width asks - the measure, not a guess, sizes the box. */
static cf_node make_prose(gallery_host *host, cf_ctx *ctx, const char *chars, cf_color ink) {
    cf_text_content *content = cf_frame_alloc(ctx, sizeof *content);

    if (content == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    *content = (cf_text_content){.stack = host->body, .text = cf_string_of(chars)};

    cf_style style = cf_style_default();
    style.color = (cf_opt_color){.present = true, .value = ink};

    return (cf_node){.style = style, .measure = cf_text_measure, .measure_data = content};
}

/* The same walk capped: the content counts the lines it will let through and
 * the paint walk closes the last one with the ellipsis it asked for. */
static cf_node make_capped(gallery_host *host, cf_ctx *ctx, const char *chars, uint32_t lines,
                           cf_color ink) {
    cf_text_content *content = cf_frame_alloc(ctx, sizeof *content);

    if (content == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    *content = (cf_text_content){.stack = host->body,
                                 .text = cf_string_of(chars),
                                 .max_lines = {.present = true, .value = lines},
                                 .ellipsis = true};

    cf_style style = cf_style_default();
    style.color = (cf_opt_color){.present = true, .value = ink};

    return (cf_node){.style = style, .measure = cf_text_measure, .measure_data = content};
}

static cf_node make_button(gallery_host *host, cf_ctx *ctx, const char *name, cf_on_press on_press,
                           void *user_data) {
    const cf_node label = cf_label(ctx, cf_string_of(name), &host->body, host->theme->on_ink);

    return cf_button(ctx, name, on_press, user_data, &label, 1u);
}

/* One chip of a picker row: the chosen one wears the accent and the rest the
 * bar, and what pressing it selects arrives as the button's own user pointer -
 * a number small enough to fit in one, so the chapter keeps no table to look
 * the choice up in. */
static cf_node make_chip(gallery_host *host, cf_ctx *ctx, const char *name, bool chosen,
                         cf_on_press on_press, uint32_t value) {
    const cf_node label = cf_label(ctx, cf_string_of(name), &host->body,
                                   chosen ? host->theme->on_ink : host->theme->muted);
    cf_node chip = cf_button(ctx, name, on_press, (void *)(uintptr_t)value, &label, 1u);

    if (!chosen) {
        /* A bar rather than the accent: an unselected chip is still a press
         * target, it is just not the answer. */
        chip.style.background = host->theme->bar.background;
        chip.style.border_color = host->theme->bar.border_color;
    }

    return chip;
}

/* A chapter: its number beside its title on one line, the rule in prose under
 * it, and the thing that lets a hand check the prose at the bottom. */
static cf_node make_chapter(gallery_host *host, cf_ctx *ctx, const char *number, const char *name,
                            const char *prose, cf_node demo) {
    const cf_node mark = cf_label(ctx, cf_string_of(number), &host->body, host->theme->muted);
    const cf_node head = cf_label(ctx, cf_string_of(name), &host->title, host->theme->ink);

    cf_style line = cf_style_default();
    line.column_gap = CF_PX(10.0f);
    line.row_gap = CF_PX(2.0f);
    /* Two sizes on one line: the baseline is where their glyphs agree. The line
     * may break, so a title whose longest word no longer fits the card drops
     * under its number instead of running past the card's edge. */
    line.wrap = CF_WRAP;
    line.align_items = CF_ALIGN_BASELINE;

    const cf_node children[] = {
        cf_row(ctx, line, (cf_node[]){mark, head}, 2u),
        make_prose(host, ctx, prose, host->theme->muted),
        demo,
    };

    return cf_col(ctx, inset_style(host->theme->body, CARD_PADDING, CARD_GAP), children,
                  (uint32_t)(sizeof children / sizeof children[0]));
}

/* Chapter one: three buttons, and the count the first of them keeps. */
static cf_node make_buttons_demo(gallery_host *host, cf_ctx *ctx) {
    cf_node count = make_button(host, ctx, "count", count_click, NULL);
    const cf_node clear = make_button(host, ctx, "clear", clear_count, NULL);
    const cf_node off = make_button(host, ctx, "switch off", flip, switch_off(ctx));

    const bool *disabled = switch_off(ctx);

    if (disabled != NULL) {
        count.disabled = *disabled;
    }

    const uint32_t *clicks = click_count(ctx);
    const int length = snprintf(host->status_bytes, sizeof host->status_bytes, "clicked %u times",
                                clicks != NULL ? *clicks : 0u);

    /* Three buttons and a gap: what does not fit the line comes round onto the
     * next one, so the toolbar narrows with the window rather than leaving the
     * last button outside the card. */
    const cf_style row = wrap_row(8.0f);

    return demo_column(ctx, 8.0f,
                       (cf_node[]){
                           cf_row(ctx, row, (cf_node[]){count, clear, off}, 3u),
                           cf_label(ctx, (cf_string){host->status_bytes, (uint32_t)length},
                                    &host->body, host->theme->muted),
                       },
                       2u);
}

/* Chapter two: the field, and the same buffer read straight back. */
static cf_node make_field_demo(gallery_host *host, cf_ctx *ctx) {
    cf_node entry = cf_field(ctx, "entry", &host->typed, &host->body, CF_FIELD_SINGLE);
    /* The words a bridge says for this box. The caption below it is what an eye reads, and a walk
     * cannot pair a field with its sibling, so the build states the name beside the control. */
    entry.name = (cf_string){"Display name", sizeof("Display name") - 1u};
    entry.description =
        (cf_string){"Saved when Enter is pressed", sizeof("Saved when Enter is pressed") - 1u};
    /* The door cf_field leaves its caller: the keys a field cannot serve for itself are
     * asked of the node, which is where a page puts what to do with the value. */
    entry.handlers.activate = submit_entry;
    entry.handlers.activate_data = host;
    /* The other door on the same node: what the bytes are now, rather than that they
     * stopped being typed. */
    entry.handlers.change = note_change;
    entry.handlers.change_data = ctx;
    entry.style.width = CF_PERCENT(100.0f);
    /* Stated rather than measured: a field with nothing in it would otherwise
     * be a hairline, and the reader cannot click a hairline. */
    entry.style.height = CF_PX(FIELD_HEIGHT);
    entry.style.align_items = CF_ALIGN_CENTER;

    const int length = snprintf(host->echo_bytes, sizeof host->echo_bytes,
                                "the buffer holds %u bytes (%u refused): %.*s", host->typed.length,
                                host->typed.refusals, (int)host->typed.length, host->typed_bytes);

    const char *saved = submitted(ctx);
    const int saved_length =
        snprintf(host->submit_bytes, sizeof host->submit_bytes, "asked to save: %s",
                 saved != NULL && saved[0] != '\0' ? saved : "nothing since the page opened");

    const uint32_t *changes = change_count(ctx);
    const int moved_length =
        snprintf(host->change_bytes, sizeof host->change_bytes, "changes the page heard: %u",
                 changes != NULL ? *changes : 0u);

    /* The other mode of the same widget: Enter writes a row instead of asking, so the
     * page hears no save out of a memo that is still being written. The height is stated
     * because the mode is, and not because a box measured two rows of bytes. */
    cf_node block = cf_field(ctx, "memo", &host->memo, &host->body, CF_FIELD_MULTILINE);
    block.name = (cf_string){"Notes", sizeof("Notes") - 1u};
    block.style.width = CF_PERCENT(100.0f);
    block.style.height = CF_PX(2.0f * FIELD_HEIGHT);
    block.style.align_items = CF_ALIGN_START;

    /* The page counts the breaks the keys wrote, which is a fact about the buffer. How many
     * rows those bytes lay is the widget's own walk and depends on the width the box was
     * given, so the caption states neither the rows nor a height it read back. */
    uint32_t breaks = 0u;
    for (uint32_t i = 0u; i < host->memo.length; ++i) {
        if (host->memo_chars[i] == '\n') {
            breaks++;
        }
    }

    const int memo_length =
        snprintf(host->memo_bytes, sizeof host->memo_bytes, "the memo holds %u bytes and %u breaks",
                 host->memo.length, breaks);

    /* The one line on the page worth interrupting for: its refused count moves only when a key did
     * nothing, which is the thing to say out loud before the person types another one. The lines
     * beside it report what already happened, and can wait their turn. */
    cf_node refusal = cf_label(ctx, (cf_string){host->echo_bytes, (uint32_t)length}, &host->body,
                               host->theme->muted);
    refusal.announce = CF_ANNOUNCE_ASSERTIVE;

    return demo_column(ctx, 8.0f,
                       (cf_node[]){
                           entry,
                           refusal,
                           cf_label(ctx, (cf_string){host->submit_bytes, (uint32_t)saved_length},
                                    &host->body, host->theme->muted),
                           cf_label(ctx, (cf_string){host->change_bytes, (uint32_t)moved_length},
                                    &host->body, host->theme->muted),
                           block,
                           cf_label(ctx, (cf_string){host->memo_bytes, (uint32_t)memo_length},
                                    &host->body, host->theme->muted),
                       },
                       6u);
}

/* Chapter three: a paragraph that breaks itself, the same words capped, and the
 * button that changes the width they break at. */
static cf_node make_text_demo(gallery_host *host, cf_ctx *ctx) {
    static const char *paragraph =
        "A box that measures its own text breaks the run at spaces, hyphens and "
        "east-asian glyphs, trims what a break leaves at the edges of a line, and "
        "answers the same walk to the layout that paints it. The height the "
        "resolver sees is therefore the height that draws, never a guess at it - "
        "which is why a window resize re-breaks every line here instead of "
        "clipping the ones that ran past the edge.";

    static const char *capped =
        "The same walk capped at two lines: the third is never counted, and the "
        "second closes with the ellipsis the content asks for.";

    const bool *held = narrow_text(ctx);
    const bool pinched = held != NULL && *held;

    const cf_node text = make_prose(host, ctx, paragraph, host->theme->muted);

    const cf_node squeeze = make_button(
        host, ctx, pinched ? "give it the whole width" : "narrow it", flip, narrow_text(ctx));

    /* The pinch goes on the well, which is the box the card stretches or sizes,
     * and not on the measured text: the width the well is handed is the offer
     * the paragraph breaks against, so the lines and the height booked for them
     * are the ones that paint. See TEXT_NARROW for why the number is points. */
    cf_style well = inset_style(host->theme->bar, 12.0f, 10.0f);
    well.width = pinched ? CF_PX(TEXT_NARROW) : CF_AUTO;
    well.align_items = CF_ALIGN_START;

    const cf_node children[] = {text, squeeze,
                                make_capped(host, ctx, capped, 2u, host->theme->ink)};

    return cf_col(ctx, well, children, (uint32_t)(sizeof children / sizeof children[0]));
}

/* The one field of the style the chip picks, stated differently. Everything
 * else about the strip is the box it was before the press. */
static void apply_rule(cf_style *strip, cf_style *item, uint32_t rule, uint32_t index) {
    switch (rule) {
    case RULE_COLUMN:
        strip->direction = CF_DIRECTION_COLUMN;
        break;
    case RULE_WRAP:
        strip->wrap = CF_WRAP;
        break;
    case RULE_GAP:
        strip->column_gap = CF_PX(32.0f);
        strip->row_gap = CF_PX(32.0f);
        break;
    case RULE_RADIUS:
        item->radius = 999.0f;
        break;
    case RULE_CLAMP:
        item->max_width = CF_PX(90.0f);
        break;
    case RULE_ALIGN:
        /* A cross size that is not stated is the one a container may stretch. */
        item->height = CF_AUTO;
        break;
    case RULE_OVERLAY:
        if (index + 1u == STRIP_BOXES) {
            item->position = CF_POSITION_ABSOLUTE;
            item->inset = (cf_box){CF_AUTO, CF_AUTO, CF_PX(0.0f), CF_PX(0.0f)};
        }
        break;
    default:
        break;
    }
}

static cf_node make_rule_strip(gallery_host *host, cf_ctx *ctx, uint32_t rule) {
    static const char *marks[] = {"a", "b", "c", "d"};

    /* The strip is a row of stated height, and its own box is the containing
     * block an overlay child leaves the flow to be placed against. */
    cf_style strip = cf_style_default();
    strip.height = CF_PX(STRIP_HEIGHT);
    strip.position = CF_POSITION_RELATIVE;
    strip.column_gap = CF_PX(8.0f);
    strip.row_gap = CF_PX(8.0f);

    cf_node boxes[STRIP_BOXES];

    for (uint32_t i = 0u; i < STRIP_BOXES; ++i) {
        cf_style item = inset_style(host->theme->body, 8.0f, 0.0f);
        /* Shared out rather than stated: a box fixed wider than the line leaves
         * the strip with nothing to distribute, and on the column rule it would
         * run past the well at any width the window is not. */
        item.flex_grow = 1.0f;
        item.height = CF_PX(STRIP_ITEM);
        item.justify_content = CF_JUSTIFY_CENTER;

        apply_rule(&strip, &item, rule, i);

        const cf_node label = cf_label(ctx, cf_string_of(marks[i]), &host->body, host->theme->ink);
        boxes[i] = cf_col(ctx, item, &label, 1u);
    }

    /* cf_row and cf_col state the direction by which they are called, so the
     * rule that picks the axis has to pick the factory as well. */
    const cf_node packed = rule == RULE_COLUMN ? cf_col(ctx, strip, boxes, STRIP_BOXES)
                                               : cf_row(ctx, strip, boxes, STRIP_BOXES);

    /* The well gives the strip a floor to be read against, and clips it: a box
     * that overhangs must not run down into the chapter below. */
    cf_style well = inset_style(host->theme->bar, 8.0f, 0.0f);
    well.clips_content = true;

    return cf_col(ctx, well, &packed, 1u);
}

/* Chapter four: eight chips, one strip. The chip that is picked is painted as
 * picked, so the choice reads without a caption for it. */
static cf_node make_rules_demo(gallery_host *host, cf_ctx *ctx) {
    const uint32_t *held = picked_rule(ctx);
    const uint32_t rule = held != NULL ? *held : RULE_ROW;

    cf_node chips[RULE_COUNT];

    for (uint32_t i = 0u; i < RULE_COUNT; ++i) {
        chips[i] = make_chip(host, ctx, rule_names[i], i == rule, pick_rule, i);
    }

    const cf_style row = wrap_row(8.0f);

    return demo_column(
        ctx, 12.0f,
        (cf_node[]){cf_row(ctx, row, chips, RULE_COUNT), make_rule_strip(host, ctx, rule)}, 2u);
}

/* Chapter five: a pane that walks inside the page that walks. */
static cf_node make_panel(gallery_host *host, cf_ctx *ctx) {
    cf_node rows[PANEL_ROWS];

    for (uint32_t i = 0u; i < PANEL_ROWS; ++i) {
        char *bytes = host->panel_bytes[i % 8u];
        const int length = snprintf(bytes, 16u, "box %u", i);

        const cf_node label =
            cf_label(ctx, (cf_string){bytes, (uint32_t)length}, &host->body, host->theme->ink);

        cf_style row = inset_style(host->theme->body, 12.0f, 0.0f);
        row.height = CF_PX(PANEL_ROW);
        /* The box runs a column, so the axis the label sits on is the main one:
         * centering it there is justify_content's, and leaving the cross axis to
         * stretch is what makes the side padding read instead of a centered run. */
        row.justify_content = CF_JUSTIFY_CENTER;
        row.flex_shrink = 0.0f;

        rows[i] = cf_col(ctx, row, &label, 1u);
    }

    cf_node panel = cf_scroller(ctx, "panel", rows, PANEL_ROWS);
    panel.style.height = CF_PX(PANEL_VIEWPORT);
    panel.style.flex_grow = 1.0f;

    const cf_scroll *held = panel_scroll(ctx);
    const cf_rect thumb = cf_scrollbar_thumb(panel_bar(), held != NULL ? held->offset : 0.0f);

    cf_style track = inset_style(host->theme->bar, 0.0f, 0.0f);
    track.width = CF_PX(PANEL_TRACK);
    track.height = CF_PX(PANEL_VIEWPORT);
    track.radius = 3.0f;

    cf_style handle = cf_style_default();
    handle.width = CF_PERCENT(100.0f);
    handle.height = CF_PX(thumb.height);
    /* The thumb rides the track's axis by its own margin: the distance the
     * math measured, stated as the box's offset rather than a position. */
    handle.margin.top = CF_PX(thumb.y);
    handle.flex_shrink = 0.0f;
    handle.radius = 3.0f;
    handle.background = (cf_opt_color){.present = true, .value = host->theme->muted};

    cf_node grip = cf_col(ctx, handle, NULL, 0u);
    grip.handlers.pointer = drag_thumb;
    grip.handlers.pointer_data = ctx;

    return CF_ROW(ctx, cf_style_default(), panel, cf_col(ctx, track, &grip, 1u));
}

/* The list declares only the rows the window can show; the row carries the
 * list role so the theme paints the one the pointer is on. */
static cf_node make_row(cf_ctx *ctx, uint32_t index, void *user_data) {
    gallery_host *const host = user_data;
    char *bytes = host->row_bytes[index % 8u];
    const int length = snprintf(bytes, 16u, "row %u", index);

    /* The factory is called once per row the list decides to build, so counting
     * the calls reads the virtualization back off the frame instead of
     * asserting it in prose. */
    uint32_t *built = rows_built(ctx);

    if (built != NULL) {
        *built += 1u;
    }

    const cf_node label =
        cf_label(ctx, (cf_string){bytes, (uint32_t)length}, &host->body, host->theme->ink);

    cf_style row = cf_style_default();
    /* The list holds every row to the height it was given, so the padding only
     * has to clear the axis the label runs along. */
    row.padding.left = CF_PX(12.0f);
    row.padding.right = CF_PX(12.0f);
    /* The row box is a column: the label rides inside it on the main axis, so
     * that is the axis the leftover height is distributed on. */
    row.justify_content = CF_JUSTIFY_CENTER;

    cf_node box = cf_col(ctx, row, &label, 1u);
    box.role = CF_ROLE_LIST;
    /* One row of the run: the words written in it are what a person hears for it, so the box says
     * it is an item rather than leaving the row to read as a box of nothing. */
    box.access = CF_ACCESS_ITEM;
    return box;
}

/* Chapter six: the virtualized list, with what the frame built written under
 * it. The count is cleared before the list is declared and read after it, so
 * the number is this frame's and not the last one's. */
static cf_node make_list_demo(gallery_host *host, cf_ctx *ctx) {
    uint32_t *built = rows_built(ctx);

    if (built != NULL) {
        *built = 0u;
    }

    const cf_node list = cf_list(ctx, "rows", LIST_VIEWPORT, LIST_ROW, LIST_ROWS, make_row, host);
    const int length =
        snprintf(host->list_bytes, sizeof host->list_bytes, "%u of %u rows declared by this frame",
                 built != NULL ? *built : 0u, LIST_ROWS);

    return demo_column(ctx, 10.0f,
                       (cf_node[]){
                           list,
                           cf_label(ctx, (cf_string){host->list_bytes, (uint32_t)length},
                                    &host->body, host->theme->muted),
                       },
                       2u);
}

/* Chapter seven: a texture, and the badge that leaves the flow to hang off it. */
static cf_node make_badge_demo(gallery_host *host, cf_ctx *ctx) {
    cf_node image = cf_image(ctx, "logo", &host->logo);
    /* A picture is named by the build or by nothing, and the name is not the key above: this is the
     * sentence a person who cannot see the mark is told instead of it. */
    image.name = (cf_string){"The cform mark", sizeof("The cform mark") - 1u};
    image.style.width = CF_PX(64.0f);
    image.style.height = CF_PX(64.0f);

    const bool *held = badge_in_flow(ctx);
    const bool in_flow = held != NULL && *held;

    cf_style badge = host->theme->variants[CF_ROLE_BUTTON].base;
    badge.padding = (cf_box){CF_PX(6.0f), CF_PX(2.0f), CF_PX(6.0f), CF_PX(2.0f)};
    badge.radius = 8.0f;

    if (!in_flow) {
        /* Out of the flow and pinned past the corner: the negative insets are
         * the half of the box that hangs outside the box it belongs to. */
        badge.position = CF_POSITION_ABSOLUTE;
        badge.inset = (cf_box){CF_AUTO, CF_PX(-8.0f), CF_PX(-8.0f), CF_AUTO};
    }

    const cf_node tag = cf_label(ctx, cf_string_of("v1"), &host->body, host->theme->on_ink);
    cf_node badge_box = cf_col(ctx, badge, &tag, 1u);
    badge_box.role = CF_ROLE_BUTTON;

    /* The column the image and the badge share is the containing block: pin the
     * badge to anything else and it hangs off the row, not off the logo. The gap
     * and the bottom room are for both readings - the in-flow badge sits off the
     * logo rather than flush to it, and the overhanging one hangs into space the
     * box keeps for it instead of into the card's padding. */
    cf_style over = cf_style_default();
    over.position = CF_POSITION_RELATIVE;
    over.align_items = CF_ALIGN_START;
    over.row_gap = CF_PX(10.0f);
    over.padding.bottom = CF_PX(8.0f);

    const cf_node flip_button =
        make_button(host, ctx, in_flow ? "let it leave the flow" : "put it back in the flow", flip,
                    badge_in_flow(ctx));

    cf_style row = wrap_row(24.0f);
    /* The button sits level with the middle of what it acts on, not with the
     * first line of it. */
    row.align_items = CF_ALIGN_CENTER;

    return CF_ROW(ctx, row, cf_col(ctx, over, (cf_node[]){image, badge_box}, 2u), flip_button);
}

/* The three track plans the grid chapter switches between, named for what each
 * one declares: a written set of columns, a pattern the helper repeats, or no
 * columns at all. */
enum { PLAN_COLUMNS, PLAN_REPEAT, PLAN_FREE };

static const char *const plan_names[] = {"three tracks", "repeated pair", "no tracks"};
#define PLAN_COUNT (uint32_t)(sizeof plan_names / sizeof plan_names[0])

/* Chapter eight: the six cells the container places. What an item says about the
 * grid is only how many tracks it takes; which tracks there are is the
 * container's declaration. */
static cf_node make_grid_cell(gallery_host *host, cf_ctx *ctx, const char *mark,
                              uint32_t column_span, uint32_t row_span) {
    cf_style cell = inset_style(host->theme->body, 8.0f, 0.0f);
    cell.min_height = CF_PX(GRID_CELL);
    cell.justify_content = CF_JUSTIFY_CENTER;
    cell.align_items = CF_ALIGN_CENTER;
    /* Zero is the grid's own auto: one track, at whatever cell the placement
     * cursor had reached. The cells that state a number are the chapter. */
    cell.column_span = column_span;
    cell.row_span = row_span;

    const cf_node label = cf_label(ctx, cf_string_of(mark), &host->body, host->theme->ink);

    return cf_col(ctx, cell, &label, 1u);
}

/* Room for the widest declaration a plan makes, and for the two rows every
 * plan but the last declares. */
#define GRID_COLUMNS 4u
#define GRID_ROWS 2u

static cf_node make_grid_demo(gallery_host *host, cf_ctx *ctx) {
    const uint32_t *held = picked_plan(ctx);
    const uint32_t plan = held != NULL ? *held : PLAN_COLUMNS;

    /* The engine reads a flat array and a count, so a pattern handed to the
     * helper and a list written out by longhand are one declaration by the time
     * the pass runs. That pass is not this function's: an array riding this
     * stack leaves the grid sizing whatever the pointer reached once the frame
     * unwound, so both arrays come out of the arena the pass still reads. */
    cf_track *tracks = cf_frame_alloc(ctx, (GRID_COLUMNS + GRID_ROWS) * sizeof *tracks);

    if (tracks == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    cf_track *columns = tracks;
    cf_track *rows = tracks + GRID_COLUMNS;
    uint32_t column_count = 0u;

    if (plan == PLAN_COLUMNS) {
        columns[0] = (cf_track){CF_PX(120.0f), CF_PX(120.0f)};
        columns[1] = (cf_track){CF_PX(64.0f), CF_FR(1.0f)};
        columns[2] = (cf_track){CF_AUTO, CF_FR(2.0f)};
        column_count = 3u;
    } else if (plan == PLAN_REPEAT) {
        /* The pattern is the one array here the helper only reads: it copies
         * what it is given into `columns` and never holds the pointer. */
        const cf_track pattern[] = {{CF_AUTO, CF_FR(1.0f)}, {CF_PX(72.0f), CF_PX(72.0f)}};

        column_count = cf_tracks_repeat(columns, GRID_COLUMNS, pattern, 2u, 2u);
    }

    for (uint32_t row = 0u; row < GRID_ROWS; ++row) {
        rows[row] = (cf_track){CF_AUTO, CF_AUTO};
    }

    /* Two rows are written and six cells want more, so the rest land in rows the
     * grid adds for them as content-sized tracks of their own. */
    cf_style grid = inset_style(host->theme->bar, 12.0f, 12.0f);
    grid.display = CF_DISPLAY_GRID;
    grid.width = CF_PERCENT(100.0f);
    /* Auto tracks are sized by what they hold and CSS lets a grid whose plans do
     * not fit overflow - a declared 120 point column stays 120 points wide. Cutting
     * here is what keeps the last column from being painted over the chapter that
     * follows instead of ending at the card's edge. */
    grid.clips_content = true;
    /* The helper states the rhythm between rows only, and a grid whose cells
     * touch side to side reads as one box with lines drawn in it. */
    grid.column_gap = CF_PX(12.0f);
    grid.column_tracks = column_count != 0u ? columns : NULL;
    grid.column_count = column_count;
    grid.row_tracks = plan == PLAN_FREE ? NULL : rows;
    grid.row_count = plan == PLAN_FREE ? 0u : GRID_ROWS;

    const cf_node cells[] = {
        make_grid_cell(host, ctx, "two columns", 2u, 0u),
        make_grid_cell(host, ctx, "auto", 0u, 0u),
        make_grid_cell(host, ctx, "auto", 0u, 0u),
        make_grid_cell(host, ctx, "two rows", 0u, 2u),
        make_grid_cell(host, ctx, "auto", 0u, 0u),
        make_grid_cell(host, ctx, "auto", 0u, 0u),
    };

    cf_node chips[PLAN_COUNT];

    for (uint32_t i = 0u; i < PLAN_COUNT; ++i) {
        chips[i] = make_chip(host, ctx, plan_names[i], i == plan, pick_plan, i);
    }

    const cf_style row = wrap_row(8.0f);

    return demo_column(
        ctx, 12.0f, (cf_node[]){cf_row(ctx, row, chips, PLAN_COUNT), cf_row(ctx, grid, cells, 6u)},
        2u);
}

/* The three curves a run of the lane may take, named as the chips read and
 * numbered in the order cf_ease numbers them. */
static const char *const ease_names[] = {"linear", "ease out", "ease in out"};
#define EASE_COUNT (uint32_t)(sizeof ease_names / sizeof ease_names[0])

/* Chapter nine: one number, restated by every frame that moves it. The press
 * aims the tween and the build steps it, which is the whole division between an
 * event and an animation: nothing on the input side is left running once the
 * button has been let go. */
static cf_node make_motion_demo(gallery_host *host, cf_ctx *ctx) {
    cf_tween *tween = slide_tween(ctx);
    bool travelling = false;
    float at = 0.0f;

    if (tween != NULL) {
        /* Less motion means the destination rather than the same trip slowed down, so the frame
         * the build runs in is handed the whole length the tween still had. Nothing else moves:
         * the press still aims at the far end, because the preference is about the travel and not
         * about where the person was going. */
        const bool still = cf_reduces_motion(ctx);
        const float seconds = still ? tween->duration : cf_frame_seconds(ctx);
        at = cf_tween_step(tween, seconds);

        /* The step clamps what it advances, so the only reading left is whether
         * it ran out: the frame that lands the value is the last one the page
         * has a reason to ask for. */
        travelling = tween->elapsed < tween->duration;

        if (travelling) {
            cf_request_frame(ctx);
        }
    }

    /* The lane both carries the puck and cuts it: a puck past the edge is
     * clipped rather than painted over the chapter below. Its width is the card's
     * up to the length the tween runs, so a thin window shortens the track instead
     * of pushing it off the screen, and the right padding is the room the puck
     * needs at the far end - the full run lands flush with the border rather than
     * half past it. */
    cf_style lane = inset_style(host->theme->bar, 0.0f, 0.0f);
    lane.width = CF_PERCENT(100.0f);
    lane.max_width = CF_PX(SLIDE_TRAVEL + SLIDE_PUCK);
    lane.padding.right = CF_PX(SLIDE_PUCK);
    lane.height = CF_PX(SLIDE_PUCK);
    lane.clips_content = true;

    cf_style puck = host->theme->variants[CF_ROLE_BUTTON].base;
    puck.width = CF_PX(SLIDE_PUCK);
    puck.height = CF_PX(SLIDE_PUCK);
    puck.radius = 8.0f;
    puck.flex_shrink = 0.0f;
    /* The one number, as a share of the track the card was able to give it. A
     * percentage margin is measured against that track, so the puck keeps its
     * size and moves the whole way whatever the width turns out to be. */
    puck.margin.left = CF_PERCENT(at / SLIDE_TRAVEL * 100.0f);

    /* The same number read the other way, as a share of the width the card
     * happens to have. Both boxes now follow the window: what differs is the
     * lever - a margin that moves a fixed box along the lane against a width that
     * grows from the lane's own start. */
    cf_style meter = inset_style(host->theme->bar, 0.0f, 0.0f);
    meter.width = CF_PERCENT(100.0f);
    meter.height = CF_PX(12.0f);

    /* The ink of a button and none of its padding: a box states its border box,
     * so a 12-point track wearing 8 points of padding top and bottom cannot be
     * 12 points tall, and a share of a track that has to leave 24 points for
     * nothing is a fill that shows progress when the tween has none. */
    cf_style fill = inset_style(host->theme->variants[CF_ROLE_BUTTON].base, 0.0f, 0.0f);
    fill.width = CF_PERCENT(at / SLIDE_TRAVEL * 100.0f);

    const uint32_t *held = picked_ease(ctx);
    const uint32_t ease = held != NULL ? *held : (uint32_t)CF_EASE_LINEAR;

    cf_node chips[EASE_COUNT];

    for (uint32_t i = 0u; i < EASE_COUNT; ++i) {
        chips[i] = make_chip(host, ctx, ease_names[i], i == ease, pick_ease, i);
    }

    const cf_style row = wrap_row(8.0f);

    /* The switch names the ask rather than the answer it is on: a button that renames itself
     * would be retired and re-added every press, which is a different box in the diff and a
     * keyboard that loses its place. The line below carries which way it stands. */
    const cf_node sends[] = {
        make_button(host, ctx, aimed_far(tween) ? "bring it back" : "send it", send_it, NULL),
        make_button(host, ctx, "less motion", ask_for_stillness, NULL),
    };

    const int length =
        snprintf(host->motion_bytes, sizeof host->motion_bytes, "%s%.0f of %.0f points, %s",
                 cf_reduces_motion(ctx) ? "settled at once: " : "", at, SLIDE_TRAVEL,
                 travelling ? "and the page asked for another frame" : "and the page is at rest");

    const cf_node parts[] = {
        cf_row(ctx, lane, (cf_node[]){(cf_node){.style = puck}}, 1u),
        cf_row(ctx, meter, (cf_node[]){(cf_node){.style = fill}}, 1u),
        cf_row(ctx, row, chips, EASE_COUNT),
        cf_row(ctx, row, sends, (uint32_t)(sizeof sends / sizeof sends[0])),
        cf_label(ctx, (cf_string){host->motion_bytes, (uint32_t)length}, &host->body,
                 host->theme->muted),
    };

    return demo_column(ctx, 12.0f, parts, (uint32_t)(sizeof parts / sizeof parts[0]));
}

/* The four chips of the keyboard chapter, in the order a walk meets them. The
 * third is switched off, so it is in the row and not in that order. */
static const char *const keyboard_names[] = {"chip one", "chip two", "switched off", "chip three"};
#define KEYBOARD_COUNT (uint32_t)(sizeof keyboard_names / sizeof keyboard_names[0])
#define KEYBOARD_OFF 2u

/* Chapter ten: which box the keyboard is standing on. The chips do one thing -
 * say which of them last answered - because the rule here is the box a key is
 * asked at rather than what the ask is made of. The row above them holds the other
 * half of the rule: a control the keyboard walks onto and the page then loses,
 * leaving the keyboard standing where it was found. */
static cf_node make_keyboard_demo(gallery_host *host, cf_ctx *ctx) {
    const uint32_t *held = answered_chip(ctx);
    bool *shown = dialog_box(ctx);
    const bool open = shown != NULL && *shown;
    cf_node chips[KEYBOARD_COUNT];
    cf_node dialog[2];

    /* Two names that never change, so the button that opened the row is the same box
     * after it as before: only the second control comes and goes with the flag. */
    dialog[0] = make_button(host, ctx, "open the box", open_box, shown);

    if (open) {
        dialog[1] = make_button(host, ctx, "close the box", flip, shown);
    }

    for (uint32_t i = 0u; i < KEYBOARD_COUNT; ++i) {
        chips[i] =
            make_chip(host, ctx, keyboard_names[i], held != NULL && *held == i, chip_answers, i);

        if (i == KEYBOARD_OFF) {
            /* Switching a box off takes it out of both doors at once: the ring
             * reads the same flag the press does, so the page cannot grow a box
             * the keyboard stands on that no hand is allowed to click. */
            chips[i].disabled = true;
        }
    }

    const char *answer = held != NULL ? keyboard_names[*held] : "nothing yet";
    const int length = snprintf(host->keyboard_bytes, sizeof host->keyboard_bytes,
                                "the keyboard last asked: %s", answer);

    const cf_style row = wrap_row(8.0f);

    return demo_column(
        ctx, 8.0f,
        (cf_node[]){cf_row(ctx, row, dialog, open ? 2u : 1u),
                    cf_row(ctx, row, chips, KEYBOARD_COUNT),
                    cf_label(ctx, (cf_string){host->keyboard_bytes, (uint32_t)length}, &host->body,
                             host->theme->muted)},
        3u);
}

/* The press the page's own ending rides on. It is handed the context, which is the
 * one thing a build owns, and that is where the ask goes: a page has no way to reach
 * the window it is drawn into and should not need one. */
static void end_the_run(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    cf_request_quit(ctx);
}

/* Chapter eleven: the two asks a build has. One keeps the frames coming, the other
 * stops them, and what the shell does with either is the host's. */
static cf_node make_leaving_demo(gallery_host *host, cf_ctx *ctx) {
    const int length =
        snprintf(host->leaving_bytes, sizeof host->leaving_bytes,
                 cf_quit_requested(ctx) ? "the page has asked to be done" : "nothing asked yet");

    return demo_column(ctx, 8.0f,
                       (cf_node[]){make_button(host, ctx, "end the run", end_the_run, NULL),
                                   cf_label(ctx, (cf_string){host->leaving_bytes, (uint32_t)length},
                                            &host->body, host->theme->muted)},
                       2u);
}

/* Which of the announced controls the page last heard from, so the line under the row can say
 * that a box with no name anywhere is still a working control. */
static uint32_t *spoken_control(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "spoken"), sizeof(uint32_t));
}

static const char *const spoken_names[] = {"the one named on its face",
                                           "the one named by the build", "the one nobody named"};

static void a_control_answers(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)ctx;
    uint32_t *held = spoken_control(ctx);

    /* One above the index: the keyed block starts zeroed, and a page that has heard from nothing
     * must not read as a press on the first control. */
    if (held != NULL) {
        *held = (uint32_t)(uintptr_t)user_data + 1u;
    }
}

/* Chapter twelve: the words a box is announced by. Three controls that sit in one row and are
 * handed to a bridge three different ways - words on the face of it, words the build stated beside
 * it, and no words at all. */
static cf_node make_words_demo(gallery_host *host, cf_ctx *ctx) {
    /* Nothing names this box but the label inside it, which is the common case and the one a walk
     * can work out for itself. */
    const cf_node labelled = make_button(host, ctx, "ring the bell", a_control_answers, NULL);

    /* The second carries words on its face as well, and states its own name besides: the stated
     * name is what a bridge is handed, because a caption a person placed beside a control is a
     * better answer than whatever the control happens to draw. */
    const cf_node inner = cf_label(ctx, cf_string_of("save"), &host->body, host->theme->on_ink);
    cf_node stated = cf_button(ctx, "stated", a_control_answers, (void *)(uintptr_t)1u, &inner, 1u);
    stated.name = cf_string_of("the one named by the build");
    stated.description = cf_string_of("its name was written beside it, not on it");

    /* And the mistake this chapter exists to show: a control with no words anywhere. It paints as a
     * button, the keyboard walks onto it and a press works, so only a reader who cannot see the
     * page loses out - which is why the panel prints what was announced rather than a count. */
    cf_node unnamed = cf_button(ctx, "unnamed", a_control_answers, (void *)(uintptr_t)2u, NULL, 0u);
    unnamed.style.width = CF_PX(120.0f);
    unnamed.style.height = CF_PX(FIELD_HEIGHT);

    const uint32_t *held = spoken_control(ctx);
    const uint32_t answered = held != NULL ? *held : 0u;
    const int length = snprintf(
        host->spoken_bytes, sizeof host->spoken_bytes, "the page heard: %s",
        answered >= 1u && answered <= (uint32_t)(sizeof spoken_names / sizeof spoken_names[0])
            ? spoken_names[answered - 1u]
            : "nothing yet");

    const cf_style row = wrap_row(8.0f);

    return demo_column(ctx, 8.0f,
                       (cf_node[]){cf_row(ctx, row, (cf_node[]){labelled, stated, unnamed}, 3u),
                                   cf_label(ctx, (cf_string){host->spoken_bytes, (uint32_t)length},
                                            &host->body, host->theme->muted)},
                       2u);
}

/* How many times the page has made news since it opened, which is the number the live region below
 * is rewritten from. */
static uint32_t *news_count(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "news"), sizeof(uint32_t));
}

static void make_the_news(cf_ctx *ctx, cf_id node, void *user_data) {
    (void)node, (void)user_data;
    uint32_t *held = news_count(ctx);

    if (held != NULL) {
        (*held)++;
    }
}

/* Chapter thirteen: which words are worth hearing twice. A region of the page is marked once and
 * everything inside it is covered, so the lines a control rewrites can be announced without any of
 * them being named as an announcement. */
static cf_node make_live_demo(gallery_host *host, cf_ctx *ctx) {
    const uint32_t *counted = news_count(ctx);
    const uint32_t news = counted != NULL ? *counted : 0u;
    const int length = snprintf(host->live_bytes, sizeof host->live_bytes,
                                "the page has made news %u times", news);
    const int again_length = snprintf(host->again_bytes, sizeof host->again_bytes,
                                      "and %u of them were this button", news);

    const cf_node again = make_button(host, ctx, "make news", make_the_news, NULL);

    /* The mark goes on the box that holds the lines, not on the lines: a region is an area of the
     * page and grows another line without anything being remarked. The holder is announced by
     * nothing at all - no role, only a direction - so the level has to be read on the way down to
     * the words that moved, which is what the walk does. */
    cf_node status =
        cf_row(ctx, wrap_row(4.0f),
               (cf_node[]){
                   cf_label(ctx, (cf_string){host->live_bytes, (uint32_t)length}, &host->body,
                            host->theme->muted),
                   cf_label(ctx, (cf_string){host->again_bytes, (uint32_t)again_length},
                            &host->body, host->theme->muted),
               },
               2u);
    status.announce = CF_ANNOUNCE_POLITE;

    return demo_column(ctx, 8.0f, (cf_node[]){again, status}, 2u);
}

/* Chapter fourteen: the boxes a person is meant to read together. The walk pairs a control with the
 * words it carries inside itself and with nothing else, so the caption beside a field and the area
 * a button brings about have to be named by the build. A name is booked once and resolved every
 * read, which is what makes a relation to a box that is not declared answer no box at all. */
static cf_node make_related_demo(gallery_host *host, cf_ctx *ctx) {
    bool *shown = note_box(ctx);
    const bool open = shown != NULL && *shown;

    cf_node entry = cf_field(ctx, "signature", &host->related, &host->body, CF_FIELD_SINGLE);
    entry.name = cf_string_of("Signature");
    entry.style.width = CF_PERCENT(100.0f);
    entry.style.height = CF_PX(FIELD_HEIGHT);

    /* The caption's words move with the flag, and the relation does not: the box the field points
     * at is the same box in every frame, whatever it happens to be saying in it. */
    const int caption_length =
        snprintf(host->caption_bytes, sizeof host->caption_bytes, "Letters only%s",
                 open ? ", and the note below says what the button brought about" : "");

    cf_node caption = cf_label(ctx, (cf_string){host->caption_bytes, (uint32_t)caption_length},
                               &host->body, host->theme->muted);
    caption.key = cf_ctx_key(ctx, "signature-caption");
    entry.described_by = caption.key;

    cf_node opener = make_button(host, ctx, "toggle the note", flip, shown);
    /* The key of the box the press writes in and out of the page. Nothing is stored behind it: the
     * walk looks the name up in the tree it is already walking, so the answer follows the frame. */
    opener.controls = cf_ctx_key(ctx, "signature-note");

    const int relate_length = snprintf(host->relate_bytes, sizeof host->relate_bytes,
                                       "the note the button controls is %s",
                                       open ? "in the reading" : "not declared this frame");

    cf_node parts[5];
    uint32_t count = 0u;

    parts[count++] = entry;
    parts[count++] = caption;
    parts[count++] = opener;

    if (open) {
        cf_node note = cf_label(ctx, cf_string_of("the note the press brings about"), &host->body,
                                host->theme->muted);
        note.key = opener.controls;
        parts[count++] = note;
    }

    parts[count++] = cf_label(ctx, (cf_string){host->relate_bytes, (uint32_t)relate_length},
                              &host->body, host->theme->muted);

    return demo_column(ctx, 8.0f, parts, count);
}

static cf_node make_note(gallery_host *host, cf_ctx *ctx, const char *chars) {
    return CF_COL(ctx, inset_style(host->theme->bar, 12.0f, 0.0f),
                  make_prose(host, ctx, chars, host->theme->muted));
}

/* Chapter fifteen: the run a method has not finished. The bytes arrive through a door of their own,
 * are ruled under rather than taken in, and the box they stand in is the answer a platform is given
 * so its candidate list can stand beside the letters. The page lays its strip from the same numbers
 * the shell is handed, which is the part a person can check without an input method at all. */
static cf_node make_composed_demo(gallery_host *host, cf_ctx *ctx) {
    cf_node entry = cf_field(ctx, "composed", &host->composed, &host->body, CF_FIELD_SINGLE);
    entry.name = cf_string_of("A box to compose in");
    entry.style.width = CF_PERCENT(100.0f);
    entry.style.height = CF_PX(FIELD_HEIGHT);

    /* A build runs before the frame has laid anything, so where a run stands on the page is not
     * knowable here - only where it stands inside its box, which is what the widget staged and
     * what an out-of-flow child measures its insets from. The shell is handed the sum. */
    const bool weighing = cf_composing(ctx) == entry.key;
    const cf_rect inside = cf_composition_run(ctx);

    cf_style strip = cf_style_default();
    strip.position = CF_POSITION_ABSOLUTE;
    strip.inset = (cf_box){CF_PX(inside.x), CF_PX(inside.y + inside.height), CF_AUTO, CF_AUTO};
    strip.width = CF_PX(inside.width);
    strip.height = CF_PX(CANDIDATE_BAND);
    strip.background = (cf_opt_color){.present = true, .value = host->theme->ink};

    const cf_node band = (cf_node){.style = strip};

    /* Two sentences rather than one format chosen at run time: the line says different things about
     * a box that is deciding and one that is not, and the numbers only mean something in the first
     * reading. */
    const int length =
        weighing
            ? snprintf(host->compose_bytes, sizeof host->compose_bytes,
                       "a run stands %g points across its row and %g down, %g wide and %g tall",
                       inside.x, inside.y, inside.width, inside.height)
            : snprintf(host->compose_bytes, sizeof host->compose_bytes,
                       "no run is standing in this box, so no strip is laid under it");

    const cf_node caption = cf_label(ctx, (cf_string){host->compose_bytes, (uint32_t)length},
                                     &host->body, host->theme->muted);

    /* The box the strip is placed against: an absolute child counts its insets from the nearest
     * ancestor that says it frames them, and without the wrapper here the strip would be laid
     * against the card - a few hundred points from the letters it belongs to. The room underneath
     * is for the strip, which takes no place in the flow it hangs out of. */
    cf_style frame = cf_style_default();
    frame.position = CF_POSITION_RELATIVE;
    frame.direction = CF_DIRECTION_COLUMN;
    frame.padding.bottom = CF_PX(CANDIDATE_BAND + 2.0f);

    const cf_node holding = weighing ? cf_col(ctx, frame, (cf_node[]){entry, band}, 2u)
                                     : cf_col(ctx, frame, &entry, 1u);

    return demo_column(ctx, 8.0f, (cf_node[]){holding, caption}, 2u);
}

/* A box and the words drawn beside it. The label is what an eye reads and the name stated on the
 * box is what a bridge is handed; nothing on the page pairs the two, so the caption says the same
 * words the name does rather than pointing at the square. */
static cf_node make_switch_pair(gallery_host *host, cf_ctx *ctx, cf_node box, const char *caption) {
    cf_style row = cf_style_default();
    row.column_gap = CF_PX(8.0f);
    row.align_items = CF_ALIGN_CENTER;

    const cf_node label = cf_label(ctx, cf_string_of(caption), &host->body, host->theme->ink);

    return cf_row(ctx, row, (cf_node[]){box, label}, 2u);
}

/* Chapter sixteen: a switch whose bit the page holds. Three squares, each saying something
 * different about who owns a control's state - the one that reports the ask, the one that moves
 * with nobody told, and the one the build switched off. */
static cf_node make_switch_demo(gallery_host *host, cf_ctx *ctx) {
    bool *const held = switch_held(ctx);
    bool *const unheard = switch_unasked(ctx);
    bool *const shut = switch_shut(ctx);
    const uint32_t *const asked = switch_asks(ctx);

    /* A field's caption is named rather than drawn for the same reason a switch's is: the widget
     * paints its own face and nothing else. */
    cf_node mail = cf_checkbox(ctx, "mail me", held, a_switch_answers, NULL);
    mail.name = cf_string_of("Email me when a release lands");

    cf_node quiet = cf_checkbox(ctx, "quiet", unheard, NULL, NULL);
    quiet.name = cf_string_of("Moves with nobody told");

    cf_node closed = cf_checkbox(ctx, "closed", shut, a_switch_answers, NULL);
    closed.name = cf_string_of("A box the build switched off");
    closed.disabled = true;

    const uint32_t asks = asked != NULL ? *asked : 0u;
    /* Kept short enough for one line: a label is capped to the line it has room for, so the
     * sentence a person reads and the sentence the tier hunts for have to be the same one. */
    const int length =
        snprintf(host->switch_bytes, sizeof host->switch_bytes,
                 "the page heard %u ask%s: %s, and %s unheard", asks, asks == 1u ? "" : "s",
                 held != NULL && *held ? "on" : "off", unheard != NULL && *unheard ? "on" : "off");

    const cf_node report = cf_label(ctx, (cf_string){host->switch_bytes, (uint32_t)length},
                                    &host->body, host->theme->muted);

    return demo_column(ctx, 8.0f,
                       (cf_node[]){make_switch_pair(host, ctx, mail, "mail me"),
                                   make_switch_pair(host, ctx, quiet, "quiet"),
                                   make_switch_pair(host, ctx, closed, "closed"), report},
                       4u);
}

/* One bar and the line naming it: a range and a progress bar paint their own faces and nothing
 * else, so the caption a person reads is declared beside the box while the name a bridge is handed
 * stays on it. */
static cf_node make_bar_pair(gallery_host *host, cf_ctx *ctx, cf_node bar, const char *caption) {
    const cf_node label = cf_label(ctx, cf_string_of(caption), &host->body, host->theme->muted);

    return demo_column(ctx, 4.0f, (cf_node[]){label, bar}, 2u);
}

/* Chapter eighteen: a number between two ends that the page holds. Three bars, each saying
 * something about who a move is told to - the one that reports every step, the one that follows
 * a hand in silence, and the one the build switched off. */
static cf_node make_range_demo(gallery_host *host, cf_ctx *ctx) {
    float *const held = range_held(ctx);
    float *const unheard = range_unasked(ctx);
    float *const shut = range_shut(ctx);
    bool *const fresh = range_seeded(ctx);
    const uint32_t *const asked = range_asks(ctx);

    /* Where the marks stand when the page first lays them is the page's own answer, written once
     * into the blocks it keeps - the same blocks a hand writes into afterwards. */
    if (fresh != NULL && !*fresh) {
        *fresh = true;

        if (held != NULL) {
            *held = 40.0f;
        }

        if (unheard != NULL) {
            *unheard = 0.25f;
        }

        if (shut != NULL) {
            *shut = 7.0f;
        }
    }

    cf_node volume =
        cf_slider(ctx, "volume", (cf_range){held, 0.0f, 100.0f, 5.0f}, a_range_answers, NULL);
    volume.name = cf_string_of("Volume, five at a time");

    cf_node blend = cf_slider(ctx, "blend", (cf_range){unheard, 0.0f, 1.0f, 0.0f}, NULL, NULL);
    blend.name = cf_string_of("A continuous number with nobody told");

    cf_node frozen =
        cf_slider(ctx, "frozen", (cf_range){shut, 0.0f, 10.0f, 1.0f}, a_range_answers, NULL);
    frozen.name = cf_string_of("A bar the build switched off");
    frozen.disabled = true;

    /* One line, read by a person and hunted for by a tier: the count the page keeps and the two
     * numbers the page holds, said in the words the page chose rather than in the bar's. */
    const uint32_t asks = asked != NULL ? *asked : 0u;
    const int length =
        snprintf(host->range_bytes, sizeof host->range_bytes,
                 "the page heard %u move%s: %g, and %g unheard", asks, asks == 1u ? "" : "s",
                 held != NULL ? (double)*held : 0.0, unheard != NULL ? (double)*unheard : 0.0);

    const cf_node report = cf_label(ctx, (cf_string){host->range_bytes, (uint32_t)length},
                                    &host->body, host->theme->muted);

    return demo_column(ctx, 8.0f,
                       (cf_node[]){make_bar_pair(host, ctx, volume, "Volume"),
                                   make_bar_pair(host, ctx, blend, "Blend"),
                                   make_bar_pair(host, ctx, frozen, "Frozen"), report},
                       4u);
}

/*
 * Chapter seventeen: the page reading another set of numbers.
 *
 * One bit, read by the build before it declares anything, is the whole of a swap. Nothing is
 * reopened, re-measured or cleared: the boxes below come from the other table in the same frame the
 * switch moved in, which is what the line under them says - its words and its number are read out
 * of the theme the frame is building with, so the line cannot disagree with the page it sits on.
 */
static cf_node make_theme_demo(gallery_host *host, cf_ctx *ctx) {
    bool *const dark = dark_page(ctx);
    const cf_length square = host->theme->variants[CF_ROLE_CHECKBOX].base.width;
    /* A dark page is one whose ink is nearer white than black, rather than a word the handler
     * wrote down beside the bit: the table is the only place the difference is kept. */
    const bool inverted = host->theme->ink.red > 127u;

    /* The box that changes the page's own look is declared with nobody to tell, because the bit it
     * writes is read by the build: a handler that also asked for a frame would be a second door to
     * the same act. */
    cf_node swap = cf_checkbox(ctx, "other system", dark, NULL, NULL);
    swap.name = cf_string_of("Read the page in the other system");

    const cf_node press = make_button(host, ctx, "press me", count_click, NULL);

    const int length = snprintf(host->theme_bytes, sizeof host->theme_bytes,
                                "built for a %s page on %d-point squares",
                                inverted ? "dark" : "light", (int)square.value);

    const cf_node report = cf_label(ctx, (cf_string){host->theme_bytes, (uint32_t)length},
                                    &host->body, host->theme->muted);

    return demo_column(
        ctx, 8.0f, (cf_node[]){make_switch_pair(host, ctx, swap, "other system"), press, report},
        3u);
}

/*
 * Chapter nineteen: one answer with three faces.
 *
 * The marks below share the page's own number, so the group is one control rather than three with
 * an argument between them - and only the option that matches the number is a box the keyboard can
 * stand on. That is what makes one Tab reach the group and the next leave it while the arrows walk
 * inside it, and it is what the two boxes underneath are for: the switch takes an answer away from
 * a person who might be standing on it, and the button moves the number with no hand on any mark at
 * all.
 */
static cf_node make_group_demo(gallery_host *host, cf_ctx *ctx) {
    int *const answer = group_answer(ctx);
    bool *const shut = group_shut(ctx);
    const uint32_t *const picks = group_picks(ctx);
    const cf_group speed = {SPEED_GROUP, answer, SPEED_OPTIONS};
    cf_node options[SPEED_OPTIONS];

    for (uint32_t i = 0u; i < SPEED_OPTIONS; ++i) {
        cf_node mark = cf_radio(ctx, speed, (int)i, a_group_answers, NULL);
        /* A ring and a dot carry no words a bridge could read, so the sentence a person hears about
         * an option is stated by the build. The caption drawn beside it is the page's own and says
         * nothing to anyone who cannot see the page. */
        mark.name = cf_string_of(speed_words[i]);
        mark.disabled = shut != NULL && *shut && i == 1u;
        /* The switch chapter's row is the same shape a mark needs: a box that paints its own face
         * and the words the page wrote beside it. */
        options[i] = make_switch_pair(host, ctx, mark, speed_words[i]);
    }

    /* What the options belong to is the box that holds them: the group's words go on the container,
     * which is what a bridge reads the options against. */
    cf_node group = demo_column(ctx, 6.0f, options, SPEED_OPTIONS);
    group.access = CF_ACCESS_GROUP;
    group.name = cf_string_of("Delivery speed");

    cf_node lock = cf_checkbox(ctx, "speed shut", shut, NULL, NULL);
    lock.name = cf_string_of("Switch Standard off");

    cf_node along = make_button(host, ctx, "move it along", move_the_answer, NULL);

    /* One line, read by a person and hunted for by a tier: the option the page's own number names
     * and how often a hand was answered, said in the words the page chose rather than the widget's.
     */
    const uint32_t told = picks != NULL ? *picks : 0u;
    const int length = snprintf(
        host->group_bytes, sizeof host->group_bytes, "%s is the answer: the page heard %u pick%s",
        held_answer(answer != NULL ? *answer : -1), told, told == 1u ? "" : "s");

    const cf_node report = cf_label(ctx, (cf_string){host->group_bytes, (uint32_t)length},
                                    &host->body, host->theme->muted);

    return demo_column(
        ctx, 8.0f,
        (cf_node[]){group, make_switch_pair(host, ctx, lock, "switch off Standard"), along, report},
        4u);
}

/*
 * Chapter twenty: work the page is doing, said out loud.
 *
 * A bar is the one control on this page that a person cannot reach. It takes the page's number and
 * answers nothing, so the width it lays, the figure a bridge is handed, the tone it wears and the
 * line under it are all readings of one float the driver's block holds - which is what makes it a
 * different claim from the range above it rather than a range with the drag taken out. The three
 * bars below are the same number read three ways: against the end the work has, against an end it
 * has already passed, and by a page that has stopped reporting it.
 */
static cf_node make_work_demo(gallery_host *host, cf_ctx *ctx) {
    float *const done = work_done(ctx);
    bool *const shut = work_shut(ctx);

    cf_node fetched = cf_progress(ctx, "fetched", (cf_range){done, 0.0f, 100.0f, 0.0f});
    fetched.name = cf_string_of("Bytes fetched of a hundred");

    /* One float, two ends. The page does not clamp its number for the smaller bar's sake - work
     * that ran past an estimate is still the work that ran past it - so the bar clamps what it
     * draws and what it says, and the two agree because they are the same reading. */
    cf_node quota = cf_progress(ctx, "quota", (cf_range){done, 0.0f, 60.0f, 0.0f});
    quota.name = cf_string_of("The same work against an end it passed");

    /* Stopped rather than emptied: a page that no longer trusts its measurement keeps the number it
     * has and marks the bar as one nobody is updating. */
    cf_node stalled = cf_progress(ctx, "stalled", (cf_range){done, 0.0f, 100.0f, 0.0f});
    stalled.name = cf_string_of("A bar the page stopped reporting");
    stalled.disabled = shut != NULL && *shut;

    cf_node pause = cf_checkbox(ctx, "work shut", shut, NULL, NULL);
    pause.name = cf_string_of("Stop reporting the work");

    /* The two buttons are the page moving its own number with no control asked anything, which is
     * the only way a bar's number ever moves. */
    const cf_node buttons[] = {
        make_button(host, ctx, "do another chunk", do_another_chunk, NULL),
        make_button(host, ctx, "begin again", begin_again, NULL),
    };

    const int length =
        snprintf(host->work_bytes, sizeof host->work_bytes, "the page holds %g, and the work is %s",
                 done != NULL ? (double)*done : 0.0, shut != NULL && *shut ? "paused" : "running");

    const cf_node report = cf_label(ctx, (cf_string){host->work_bytes, (uint32_t)length},
                                    &host->body, host->theme->muted);

    /* The caption a person reads and the name a bridge is handed differ here on purpose: a bar's
     * face carries no words, so the sentence saying what it measures belongs to the page. */
    return demo_column(ctx, 8.0f,
                       (cf_node[]){make_bar_pair(host, ctx, fetched, "Fetched"),
                                   make_bar_pair(host, ctx, quota, "Against the smaller end"),
                                   make_bar_pair(host, ctx, stalled, "Stopped reporting"),
                                   make_switch_pair(host, ctx, pause, "pause the work"),
                                   cf_row(ctx, wrap_row(8.0f), buttons,
                                          (uint32_t)(sizeof buttons / sizeof buttons[0])),
                                   report},
                       6u);
}

/* How many frames this page has been built in. The chapter's evidence is a count rather than a
 * reading of the clock: the caret's half belongs to the engine and is not asked of it from outside
 * src/node, while the number of builds is the thing the preference is supposed to move. */
static uint32_t *frames_seen(cf_ctx *ctx) {
    return cf_state(ctx, cf_ctx_key(ctx, "frames"), sizeof(uint32_t));
}

/* Chapter twenty-one: the mark the keyboard leaves behind, and the two clocks it can be on. */
static cf_node make_caret_demo(gallery_host *host, cf_ctx *ctx) {
    cf_node entry = cf_field(ctx, "caret-entry", &host->blink, &host->body, CF_FIELD_SINGLE);
    entry.name = (cf_string){"Field that blinks", sizeof("Field that blinks") - 1u};
    entry.style.width = CF_PERCENT(100.0f);
    entry.style.height = CF_PX(FIELD_HEIGHT);
    entry.style.align_items = CF_ALIGN_CENTER;

    uint32_t *built = frames_seen(ctx);

    if (built != NULL) {
        *built += 1u;
    }

    const bool still = cf_reduces_motion(ctx);
    const int length = snprintf(host->caret_bytes, sizeof host->caret_bytes,
                                "less motion is %s, and the page has been built %u times",
                                still ? "asked for" : "not asked for", built != NULL ? *built : 0u);

    const cf_style row = wrap_row(8.0f);

    return demo_column(ctx, 8.0f,
                       (cf_node[]){entry,
                                   cf_row(ctx, row,
                                          (cf_node[]){make_button(host, ctx, "keep it still",
                                                                  ask_for_stillness, NULL)},
                                          1u),
                                   cf_label(ctx, (cf_string){host->caret_bytes, (uint32_t)length},
                                            &host->body, host->theme->muted)},
                       3u);
}

/*
 * A paragraph that travels from the edge the page names: the same walk make_prose declares, one
 * field more. The direction lives in the text and not in the style, so the box the column places is
 * the box it already was and only the ink inside it changes hands.
 */
static cf_node make_reading(gallery_host *host, cf_ctx *ctx, const char *chars, bool rtl) {
    cf_text_content *content = cf_frame_alloc(ctx, sizeof *content);

    if (content == NULL) {
        return (cf_node){.style = cf_style_default()};
    }

    *content = (cf_text_content){.stack = host->body,
                                 .text = cf_string_of(chars),
                                 .direction = rtl ? CF_TEXT_RTL : CF_TEXT_LTR};

    cf_style style = cf_style_default();
    style.width = CF_PERCENT(100.0f);
    style.color = (cf_opt_color){.present = true, .value = host->theme->ink};

    /* Keyed, because the tier below has to put a pointer and a keyboard near it without knowing how
     * wide the card's column laid it. */
    return (cf_node){.key = cf_ctx_key(ctx, "rtl-words"),
                     .style = style,
                     .measure = cf_text_measure,
                     .measure_data = content};
}

/* Chapter twenty-two: the edge a line comes from, and the keys that follow it. */
static cf_node make_reading_demo(gallery_host *host, cf_ctx *ctx) {
    const bool *const turned = rtl_page(ctx);
    const bool reads_left = turned != NULL && *turned;

    /* The field's paragraph is the page's own word about the buffer it handed the widget, so it is
     * stated in the same breath as the line above it: the walk reads the direction off the edit, so
     * a person typing sees the mark come from the other edge from the next frame onward, with the
     * value and the offset inside it untouched. */
    host->rtl.direction = reads_left ? CF_TEXT_RTL : CF_TEXT_LTR;

    cf_node entry = cf_field(ctx, "rtl-entry", &host->rtl, &host->body, CF_FIELD_SINGLE);
    entry.name = (cf_string){"Value read from the other edge",
                             sizeof("Value read from the other edge") - 1u};
    entry.style.width = CF_PERCENT(100.0f);
    entry.style.height = CF_PX(FIELD_HEIGHT);
    entry.style.align_items = CF_ALIGN_CENTER;

    cf_node box = cf_checkbox(ctx, "rtl-flip", rtl_page(ctx), NULL, NULL);
    box.name = cf_string_of("Travel the other way");

    /* Three readings of one buffer, only one of which the switch moves: the byte count, the offset
     * the caret stands at, and the edge the paragraph runs from. */
    const int length =
        snprintf(host->rtl_bytes, sizeof host->rtl_bytes,
                 "the value holds %u bytes with its mark at %u, and the paragraph runs to the %s",
                 host->rtl.length, host->rtl.caret, reads_left ? "left" : "right");

    return demo_column(ctx, 8.0f,
                       (cf_node[]){make_reading(host, ctx, rtl_words, reads_left), entry,
                                   make_switch_pair(host, ctx, box, "turn the reading round"),
                                   cf_label(ctx, (cf_string){host->rtl_bytes, (uint32_t)length},
                                            &host->body, host->theme->muted)},
                       4u);
}

/*
 * Chapter twenty-three: the same page, asked louder.
 *
 * A second shipped table is not a new kind of door - one bit names a different design system and
 * the frame that reads it is drawn wholly out of that one - so what the chapter has to show is what
 * the louder table states differently, and why one of its marks is louder in hue rather than in
 * tone. The line under the boxes prints two ratios read off the table in force, which is what makes
 * the claims reviewable as numbers instead of as an opinion about a swatch.
 */
static cf_node make_contrast_demo(gallery_host *host, cf_ctx *ctx) {
    bool *const louder = loud_page(ctx);

    /* Declared with nobody to tell, as chapter seventeen's swap is: the bit belongs to the build,
     * and a handler that also asked for a frame would be a second door to the same act. */
    cf_node ask = cf_checkbox(ctx, "ask louder", louder, NULL, NULL);
    ask.name = cf_string_of("Ask for more contrast");

    cf_node entry = cf_field(ctx, "loud-entry", &host->loud, &host->body, CF_FIELD_SINGLE);
    entry.name = cf_string_of("Field to read in the louder table");
    entry.style.width = CF_PERCENT(100.0f);
    entry.style.height = CF_PX(FIELD_HEIGHT);
    entry.style.align_items = CF_ALIGN_CENTER;

    const cf_node press = make_button(host, ctx, "make it louder", count_click, NULL);

    /* The ask the text clears on the page's own tone, and the mark the keyboard leaves standing in
     * the field: two of the three figures the table is held to, computed as the page is built. */
    const float text = cf_contrast(host->theme->ink, host->theme->page.background.value);
    const float mark = cf_contrast(host->theme->variants[CF_ROLE_FIELD].focused.border_color.value,
                                   host->theme->variants[CF_ROLE_FIELD].base.background.value);

    const int length = snprintf(host->loud_bytes, sizeof host->loud_bytes,
                                "ink reads %.1f on the page and the mark %.1f on its well",
                                (double)text, (double)mark);

    return demo_column(ctx, 8.0f,
                       (cf_node[]){entry, make_switch_pair(host, ctx, ask, "ask for more contrast"),
                                   press,
                                   cf_label(ctx, (cf_string){host->loud_bytes, (uint32_t)length},
                                            &host->body, host->theme->muted)},
                       4u);
}

static cf_node make_header(gallery_host *host, cf_ctx *ctx) {
    const cf_node name =
        cf_label(ctx, cf_string_of("cform gallery"), &host->title, host->theme->ink);
    const cf_node note =
        cf_label(ctx, cf_string_of("twenty-three rules, each with something to try"), &host->body,
                 host->theme->muted);

    cf_style row = cf_style_default();
    row.justify_content = CF_JUSTIFY_SPACE_BETWEEN;
    row.align_items = CF_ALIGN_BASELINE;

    return cf_row(ctx, row, (cf_node[]){name, note}, 2u);
}

/* The page is the document: one scroller over the chapters, in the field's own
 * tone and with no corner. The margins ride the column the chapters sit in
 * rather than the window they scroll through, because the range a scroller
 * walks is its content's height - padding on the viewport would be there at
 * the top of the document and gone at the bottom of it. */
static cf_node make_page(gallery_host *host, cf_ctx *ctx, const cf_node *chapters, uint32_t count) {
    cf_style sheet = inset_style(host->theme->page, PAGE_PADDING, CHAPTER_GAP);
    sheet.width = CF_PERCENT(100.0f);
    sheet.max_width = CF_PX(PAGE_MAX_WIDTH);
    sheet.direction = CF_DIRECTION_COLUMN;

    const cf_node document = cf_col(ctx, sheet, chapters, count);
    cf_node page = cf_scroller(ctx, "page", &document, 1u);

    /* The style is restated whole, so the direction and the clip the widget
     * asked for are restated with it; the wheel handler the scroller installed
     * rides the node rather than the style and stays. */
    page.style = host->theme->page;
    page.style.width = CF_PERCENT(100.0f);
    page.style.height = CF_PERCENT(100.0f);
    page.style.direction = CF_DIRECTION_COLUMN;
    page.style.clips_content = true;
    /* The wrapper caps itself above; this is where the capped column sits in a
     * window wider than it. The wheel's range is the wrapper's height, which no
     * cross-axis placement moves. */
    page.style.align_items = CF_ALIGN_CENTER;

    return page;
}

static cf_node build(cf_ctx *ctx, void *user_data) {
    gallery_host *const host = user_data;

    /* A build with nothing in hand has no faces to measure with and no buffers for the
     * chapters to name themselves from, so it states no page rather than a broken one. */
    if (host == NULL) {
        return (cf_node){0};
    }

    /* The handlers the page installs are handed this block and not the context, so the
     * frame that runs them is the one whose context they will find here. */
    host->ctx = ctx;

    /* The table this frame is built from, taken before a single box is declared: the widget reads
     * the resting box of its family off the context, and the resolver reads the same table over
     * every touched role after the build returns. Naming the theme here rather than in a handler is
     * the whole of what changing one costs - no invalidation, because a resolved style lives in the
     * frame that computed it, so the frame after a bit moved is drawn wholly in one system. Where
     * both bits are on, the contrast ask wins: the dark table is this page's own demonstration of a
     * second system, and the louder one is what a person asks for because they cannot read the
     * other. */
    const bool *const switched = dark_page(ctx);
    const bool *const louder = loud_page(ctx);
    host->theme = (louder != NULL && *louder)       ? cf_theme_high_contrast()
                  : (switched != NULL && *switched) ? &host->dense
                                                    : cf_theme_default();
    cf_use_theme(ctx, host->theme);

    const cf_node chapters[] = {
        make_header(host, ctx),
        make_chapter(
            host, ctx, "01", "Buttons, and the state they keep",
            "A button's whole job is the click it fires: the release that starts inside its "
            "rect and ends inside it. What a click changes goes into a block the name keys, "
            "in the arena that outlives the frame, so the count survives a rebuild - and the "
            "line under the buttons is written again by whichever build shows it.",
            make_buttons_demo(host, ctx)),
        make_chapter(
            host, ctx, "02", "A field that edits a buffer you own",
            "Click the box and type. The press that starts inside it books focus, and what a "
            "focused field is handed after that is what the keyboard wrote rather than which keys "
            "moved: shift, caps lock, the layout and an input method are settled before the bytes "
            "arrive, so a capital lands as the capital that was typed. Backspace drops the last "
            "character, and a run too long for the buffer is refused whole rather than cut in "
            "half - the first of the lines under it counts how often that happened, since a "
            "key that lands nowhere is otherwise indistinguishable from a key nobody sent. The "
            "widget copies the text nowhere, so the same line reads the buffer back. A character "
            "is what a reader sees rather than a byte: paste a flag, which two indicator letters "
            "make, or a family, which is three pictures tied by joiners no font draws, and one "
            "backspace takes the whole of it - an arrow, a word key and a drag of the pointer "
            "move over the same boundary. Hold ctrl "
            "(or the command key) and press c to put a selection on the clipboard, x to put it "
            "there and drop it, v to write what the clipboard holds over the selection; the three "
            "ask the host for its "
            "clipboard, and where a host names none they do nothing at all. The same key with z "
            "hands back what the field's own keys took and y takes it away again, caret and "
            "selection with them. Held with the arrows it steps the word the caret stands in "
            "rather than the character, and shift along with them selects the words it passes; "
            "held with a it reaches both ends of the value, so the next key typed replaces all "
            "of it. Enter is the ask that the value is done with, and it is the page's own "
            "handler on the field that hears it - the line under the first says what was handed "
            "over - while the space bar stays the character it is, so typing a word never reads "
            "as a submission. Every key that moved the bytes is reported to a handler on the "
            "same node before the page is built again, which is where a form validating as you "
            "type looks; the fourth line counts those reports, and an arrow that moves the caret "
            "or a ctrl that selects the value adds nothing to it, because neither of them "
            "changed what the buffer holds. The box under those lines is the same widget named "
            "the other mode: its Enter writes a row rather than asking the page, up and down step "
            "the caret between the rows the box lays, and a run that carries a newline is taken in "
            "whole instead of refused. The mode is the build's word and never a reading of the "
            "box - the memo is two rows tall because it was declared so, and the field above it "
            "would break lines just the same if it had been named this way.",
            make_field_demo(host, ctx)),
        make_chapter(
            host, ctx, "03", "Text that measures itself",
            "The paragraph below is a box that asks its own text how tall it is: the measure walks "
            "the run, and the height it counts is the height the layout books and the paint draws. "
            "Press the button and the one number that changes is the width the grey well is given; "
            "the lines the text breaks into and the height of the box follow from it, so nothing "
            "ends up outside the edge it drew itself - the same rule a window resize runs on.",
            make_text_demo(host, ctx)),
        make_chapter(
            host, ctx, "04", "Eight rules, one row",
            "The strip is four boxes in one row. The chip you press picks which field of the "
            "style the build states differently and nothing else changes: wrap breaks the "
            "line before it squeezes it, gap is the space between, radius past half the "
            "shorter side is a pill, clamp bounds the main size, align stretches what never "
            "stated a height, and overlay takes the last box out of the flow. The well clips "
            "what the row runs past: an overhanging box is cut at its edge rather than drawn "
            "over the chapters below it.",
            make_rules_demo(host, ctx)),
        make_chapter(
            host, ctx, "05", "A pane that scrolls itself",
            "A scroller walks a content box taller than the rect that shows it: the wheel writes "
            "the offset the next declaration reads back. All eight boxes are declared every frame, "
            "on screen or not - this chapter is about the offset itself, and the thumb beside the "
            "pane is the same number drawn a second way, which is why it has to be placed by the "
            "numbers rather than by a layout that has not run. Drag it. Once the pane has run out "
            "of content it stops taking notches, and the ones it cannot spend walk this page "
            "instead - a column that swallowed the wheel would read as a stuck window.",
            make_panel(host, ctx)),
        make_chapter(
            host, ctx, "06", "A list that builds only what shows",
            "What separates this from the pane above is what the frame declares, not what the eye "
            "sees. Forty rows cost it the handful the viewport can show: the list works out which "
            "indices the offset puts on screen and asks the row factory for those alone, so the "
            "line under it stays at a few of forty the whole way down. Each row is held to one "
            "height, so the range is arithmetic and one notch walks one row, and the row the "
            "pointer rests on takes the theme's hover tone.",
            make_list_demo(host, ctx)),
        make_chapter(
            host, ctx, "07", "An image, and a badge that leaves the flow",
            "A texture the backend uploaded draws into the box the measure sized. The badge has to "
            "be a child of the same column as the logo, because an absolute box is placed against "
            "the padding box of the nearest ancestor that is not static - hang it off anything "
            "else and it moves with that instead. Out of the flow it asks for no room: the column "
            "is as tall with the badge as without it, and the negative insets are the half that "
            "hangs past the corner. Put it back in the flow and it takes its own line under the "
            "logo, gap and all.",
            make_badge_demo(host, ctx)),
        make_chapter(
            host, ctx, "08", "Tracks a container declares",
            "A grid is the one layout whose sizes come from the parent rather than from the "
            "children: the style states the column tracks and the cells are placed into them. An "
            "item says only how many tracks it takes - the first cell here claims two columns and "
            "the fourth two rows, and zero on either is the grid's own auto of one track at the "
            "next free cell. Press a plan and only the track array changes: three written out, one "
            "pair repeated by the helper into the same flat array the pass reads, or none, which "
            "leaves a single content-sized column. Two rows are declared and six cells want more, "
            "so the rest land in rows the grid adds as tracks of their own.",
            make_grid_demo(host, ctx)),
        make_chapter(
            host, ctx, "09", "A value that moves between frames",
            "A tween holds one number and the time it was aimed at. The press aims it and the "
            "build steps it by the seconds this frame covers, which is the whole division between "
            "an event and an animation - nothing is left running on the input side once the button "
            "has been let go. The shell's idle rule can only see events and a moved surface, so a "
            "page whose own state is mid-motion asks for the next frame by name, and stops asking "
            "in the frame that lands the value: the line below says which of the two this frame "
            "was. The puck is placed in points inside a lane of stated width; the bar under it is "
            "the same number as a share, so it keeps stretching when the window does. Press less "
            "motion and the same aim lands in the frame that made it, asking for nothing after "
            "it - the preference belongs to the program, since nothing here reads an OS setting, "
            "and the build is where it has to be honoured because the build is what asks.",
            make_motion_demo(host, ctx)),
        make_chapter(
            host, ctx, "10", "The box the keyboard stands on",
            "A box says whether the keyboard can stand on it, because a role paints a control and "
            "does not make it reachable: the button declares the focus for its caller and the "
            "label "
            "inside it never takes it. Tab and Shift-Tab walk the boxes that declare it, in the "
            "order the build wrote them, wrapping at the ends - and a box that is switched off or "
            "hidden is left out of that order, since a control nobody can click is one the "
            "keyboard has no business standing on either. Enter and the space bar then ask the box "
            "the keyboard stands on to do its job, which is the same ask as a release inside its "
            "rect: the chip's handler is never told which door brought it. Press Tab and "
            "watch the border darken on the box that took it; the line below names the last chip "
            "that answered, and the switched-off one never appears in it. The first button in the "
            "row stands a second one beside it, and Tab walks from the opener onto that one, being "
            "the next box the build wrote. Ask it - the plain Enter - and it goes away, and the "
            "keyboard is standing on the opener again rather than on nothing: ask once more with "
            "no "
            "hand on the mouse and the control is back. Where the keyboard came from is remembered "
            "one box deep, so a second control lost the same way leaves the page waiting for a "
            "Tab, "
            "which enters the ring from its start.",
            make_keyboard_demo(host, ctx)),
        make_chapter(
            host, ctx, "11", "The end the page asks for",
            "A run has two endings and the page may name one of them. The window's close "
            "button reaches the shell as an event the tree never sees, while a control inside "
            "the page has no event to send, so it asks through its context - the one thing a "
            "build owns, and why it is handed to the press. The ask is not a close: the frame "
            "that answered the press is laid out, painted and submitted first, because the press "
            "the user made is the one they should see land, and the ask then stands until the "
            "context is freed. A host that runs the pipeline itself reads the same ask and "
            "decides what it is worth - this window leaves, a dialog would be dismissed, and "
            "nothing in the framework closes a window a page has no handle on.",
            make_leaving_demo(host, ctx)),
        make_chapter(
            host, ctx, "12", "The words a box is announced by",
            "A box can say more than it shows: what it is, what it is called, what it holds. The "
            "family the theme paints with and the role a bridge reads are two declarations, so a "
            "box "
            "painted as a plain bar can still be announced as a button - and a box that declares "
            "no "
            "role at all is passed through rather than announced, which is what keeps the wrappers "
            "a "
            "layout needs out of the way a person hears the page. The words come from wherever the "
            "build put them: a name the build stated first, and failing that the label the box "
            "carries, which the walk pairs and hands back as the label's own identity so a bridge "
            "can "
            "follow it. Press F12 to lay the panel over the page, then Tab across the three boxes "
            "below: the panel's last line prints the words the walk handed back for the box the "
            "keyboard stands on. The first is announced by its own face, the second by the longer "
            "name written beside it rather than the word drawn on it, and the third - a control no "
            "one named - by nothing at all. A box keeps its identity across frames rather than its "
            "place in the tree, so a page that rebuilds around a control leaves a bridge looking "
            "at "
            "the same box instead of a different one in the same slot.",
            make_words_demo(host, ctx)),
        make_chapter(
            host, ctx, "13", "The words worth hearing twice",
            "Most of what a page says is worth saying once. A line that reports what just "
            "happened is not, and the person who cannot see it needs it the moment the bytes "
            "move under them - with a word about whether to be interrupted for it. The build "
            "marks the area rather than the sentence: one field on the box holding the status "
            "lines, which the walk hands to every box reported inside it, so a region grows "
            "another line without anything being remarked and the plain wrapper carrying it "
            "stays out of the reading. There are two levels because a screen reader has two: "
            "polite waits for the end of what it was saying, assertive says it now. Press the "
            "button and both lines under it move, so a bridge comparing what it heard "
            "last finds the same two identities carrying different words. The line under the "
            "field in chapter two is marked the other way on purpose - its refused count moves "
            "only when a key did nothing, which is the thing to say before the next one is "
            "tried. Words that move with no event and no dirty box are the page's own news, and "
            "asking for a frame is how it says so: the shell's idle rule cannot see a number "
            "that changed in a block nothing was told about.",
            make_live_demo(host, ctx)),
        make_chapter(
            host, ctx, "14", "The boxes meant to be read together",
            "A walk pairs a control with the words it carries inside itself, and that is as far as "
            "it can go on its own: the line explaining a field sits beside it rather than under "
            "it, "
            "and the area a button opens is nowhere inside the button. So the build names the "
            "other "
            "box with the key that box was given, and the walk resolves the name in the frame it "
            "reads - which is why a relation can point at something that is not there yet and say "
            "so "
            "instead of at whatever stood there last. Two directions are booked because they "
            "answer "
            "two questions: the box whose words explain this one, and the box this one changes. A "
            "name carried by a box the page announces nowhere is passed over, since a bridge "
            "handed "
            "the identity of a wrapper it was never told about would have nothing to read from it. "
            "Press the button under the caption and a note joins the reading: the relation above "
            "it, "
            "which answered no box a moment ago, now answers the note's own identity - and the "
            "field "
            "still names the same caption it did, whatever that line happens to be saying.",
            make_related_demo(host, ctx)),
        make_chapter(
            host, ctx, "15", "The run a method has not finished",
            "What a person types and what a person means are not always the same keystroke. An "
            "input method offers a syllable first and the character later, so it hands the box the "
            "run it is holding through a door of its own: the page rules the bytes from under "
            "without putting them in the value, and the value changes only when a character is "
            "chosen. Giving up on a run leaves nothing - no bytes, and no rule left behind to "
            "watch vanish. What comes back the other way is where the run stands, so a platform "
            "can put its list of candidates beside the letters rather than under the pointer, and "
            "the box follows a page that scrolls while the method is still weighing the same "
            "syllable. Turn on the input method your system has and type a syllable in this box: "
            "the underline the page draws and the strip it lays under the run are the numbers a "
            "platform is handed, so a machine with no method on it can still see the rule hold.",
            make_composed_demo(host, ctx)),
        make_chapter(
            host, ctx, "16", "A switch the page holds",
            "A control's state belongs to whoever built it, not to the control: the box is handed "
            "a bit the page owns, reads when it declares itself and writes back when a hand flips "
            "it. Nothing is asked of the box to find out what it is, so a rebuild paints the same "
            "square and the page can change the bit with no message sent at all. What the theme "
            "says about the bit is what a person sees - the off square is the card's own tone "
            "behind a hairline and the on one wears the accent the buttons do - so the widget "
            "states which of the two this is and never what it looks like, and no glyph has to be "
            "drawn for the difference to be visible. Press the first: the release that starts and "
            "ends inside the square flips it, and so do Enter and the space bar once the box holds "
            "the keyboard through a Tab - the handler is not told which door brought the ask, and "
            "the count under the row is all it knows. The second square moves just the same and "
            "leaves that count where it was, because it was declared with nobody to tell: a "
            "control is reachable before it is reportable. The third answers neither hand, and "
            "that refusal is the node layer's rule rather than the widget's, so a page switching a "
            "box off switches off its keys with it. A bridge hears all three as a checkbox, with "
            "the name the build stated rather than the label beside it, and is offered the ask and "
            "the state but never a value to write.",
            make_switch_demo(host, ctx)),
        make_chapter(
            host, ctx, "17", "The page that changes its mind",
            "A design system is one struct, so a page that reads another table changes wholly "
            "rather than box by box. Nothing has to be torn down first: a resolved style lives in "
            "the frame that computed it, so the swap costs one line before the build and no "
            "invalidation at all - and because the theme is named before a single box is declared, "
            "the frame after the bit moved is drawn in one system or the other, never half in "
            "each. Density rides in the same table: the resting box a widget starts from is its "
            "family's, so the square below is twenty points on this page and sixteen on the other, "
            "and the button beside it sheds the padding the denser system never states. What a "
            "person sees is the page turn over at once - the ink, the cards, the ring a keyboard "
            "leaves, the tone a switch wears when it is on. Press the box and the line under it "
            "is written out of the new table rather than from the bit that chose it: its number is "
            "the size that table says a square is. The bit belongs to the page and not to the "
            "theme, which is why the box is still checked after its own paint changed, and why a "
            "bridge handed the same box before and after hears the same name, the same state and a "
            "different set of pixels.",
            make_theme_demo(host, ctx)),
        make_chapter(
            host, ctx, "18", "A number the page holds between two ends",
            "A range is a bit widened to a whole line of them, and it keeps the arrangement a "
            "switch already had: the number lives in the build's own memory, the box reads it "
            "while it declares itself and writes it back when a hand moves it, so nothing has to "
            "be asked of the bar to find out what it holds and a page may move the number itself "
            "with no message sent at all. What the box draws is the number rather than a word "
            "about it - the filled part, the mark and the space ahead are one row whose widths "
            "are the value, which is why no percentage of the bar is stated anywhere and why the "
            "mark stays inside the bar at both ends. Drag the first: a press jumps to where the "
            "hand landed and keeps the number against the pointer until it is let go, even after "
            "the pointer runs off the end, because a control let go of mid-drag should hold the "
            "last answer rather than undo it. Tab to a bar and the keys take the same route a "
            "platform's own control takes: the arrows move one step and the Page keys ten of them, "
            "or - where the page named no step at all - a twentieth and a fifth of the range, "
            "while "
            "Home and End take the ends. A key that moved something stops there, so the page never "
            "slides out from under the "
            "hand that is setting it. Press an arrow with a shell key in the chord and the host "
            "keeps it, which is the same rule the page's own arrow walking obeys. The second bar "
            "moves just the same and leaves the count where it was, since it was declared with "
            "nobody to tell; the third answers neither hand, and that refusal is the node layer's "
            "rule rather than the widget's. A bridge hears all three as a slider, by the name the "
            "build stated and the number in the words the build chose. The two that answer a hand "
            "are offered a value to write back through the keys they answer for themselves, which "
            "is the one ask a switch never had; the switched-off one offers no ask at all, because "
            "an ask the frame would drop is worse to a bridge than no ask.",
            make_range_demo(host, ctx)),
        make_chapter(
            host, ctx, "19", "One answer with three faces",
            "A group is a number and the options that number can be. The number is the page's own "
            "- "
            "each mark reads it when it declares itself and writes it back when a hand picks it - "
            "so "
            "nothing has to be asked of a box to find out which one is the answer, and a page may "
            "move the number itself with no message sent at all. Only the chosen option takes the "
            "keyboard, which is why one Tab reaches the group and the next leaves it rather than "
            "walking the marks: the arrows do the walking inside, up and left the one before, down "
            "and right the one after, wrapping at either end, Home and End the ends - and each "
            "arrow "
            "moves the answer and the ring together, so the next one continues from where the last "
            "landed. A press picks the mark under the hand; Enter picks the one the ring already "
            "stands on, so nobody is told they changed their mind for hitting it. Switch Standard "
            "off: an option the page disabled answers no press, no key and no focus, so a hand "
            "that "
            "aimed at it books the page instead, while an arrow that lands the answer there moves "
            "the "
            "number and asks for a ring the frame refuses - and with the keyboard standing on a "
            "box "
            "that has stopped taking it too, it goes where a dead holder goes, which is out to "
            "nobody. Press the button and the page moves its own number with no control answering "
            "a "
            "hand: the mark follows, the count does not, and a ring left on a mark that is no "
            "longer "
            "the answer is handed back the same frame. A bridge hears the container as a group "
            "with "
            "the words the build wrote on it and each mark as a radio carrying its own name, "
            "checked "
            "only for the one that answers.",
            make_group_demo(host, ctx)),
        make_chapter(
            host, ctx, "20", "Work a bar reports, not a control a hand moves",
            "A bar is a number with two ends stated, and the only hand it answers is the page's. "
            "Press the button and the page adds a chunk to its own float: the filled part widens "
            "by "
            "the share that number is of its end, the figure a bridge is handed follows it, and "
            "nothing was asked of the box to make either happen. The second bar reads the same "
            "float against a smaller end, so it is drawn whole and announced whole by the third "
            "press while the first is a fifth of the way along - a measurement that ran "
            "past its estimate is still the measurement that ran past it, and the bound is the "
            "bar's reading rather than the page's arithmetic. Press begin again and the number "
            "runs "
            "back to nothing, and the filled part costs no command at all "
            "rather than a fill with no pixels in it. Neither bar takes the keyboard - Tab walks "
            "past them both, an ask to focus one by name is refused, and a press on the track "
            "moves nothing - because a control that could be set to any figure would be offering "
            "an ask the page has no way to honour. A bridge hears all three as a progress carrying "
            "the number as bytes and no ask at all. Switch the reporting off and the third bar "
            "keeps the number where it stood while its well steps back to the tone every stopped "
            "family in the table wears, the dump adds the word, and the walk says it is off: a "
            "page that has stopped trusting a measurement is not a page that has lost it. Nothing "
            "here asks for the next frame, since a bar moves nothing of its own - work that is "
            "still going has to be the thing that asks, which is why the page's own float is the "
            "one number a host has to read.",
            make_work_demo(host, ctx)),
        make_chapter(
            host, ctx, "21", "The mark that keeps its own time",
            "A field the keyboard stands in paints a mark, and the mark does not wait for the page "
            "to be rebuilt in order to change: the engine keeps one clock for the whole screen and "
            "turns every caret over on it, the way a platform's do. A field holding no bytes still "
            "owns the column the mark stands in, which is where a person is about to type - a mark "
            "that appeared only once there was something to write over it would say nothing about "
            "where the writing would land. What a blinking page asks of the shell is not a frame "
            "but "
            "a length: the remainder of the half it is standing in, so a caret costs about two "
            "frames "
            "a second and a page with no field open costs none at all. A person who would rather "
            "it "
            "stood still has said so somewhere a library cannot read - an animation setting, a "
            "media "
            "query - so the word comes in at the config a run opens with or at "
            "cf_set_reduce_motion, "
            "and a page that was told shows a mark that stays lit and a shell it never wakes. "
            "Click "
            "into the box and watch the line: it counts the frames the page has been built in, and "
            "the count moves while the mark turns over. Press the button and the count stops, the "
            "mark stays, and the field takes every key it took before - less motion is not less "
            "keyboard, and a gesture a hand is still holding is not what the word speaks about.",
            make_caret_demo(host, ctx)),
        make_chapter(
            host, ctx, "22", "The edge a line comes from",
            "Which side a paragraph starts from is a word about the text and not about the bytes, "
            "so "
            "flipping it costs one field of the walk a box measures: the value keeps its order, "
            "the "
            "mark keeps its offset and the layout under the line is laid again to the same "
            "numbers, "
            "while the ink inside the box changes hands. The letters themselves keep the order "
            "they "
            "came in - digits and Latin words read forward even inside a paragraph that travels "
            "the "
            "other way, which is why a number in a translated page does not arrive backwards. "
            "Press "
            "the switch and read the sentence above the box: its ink leaves the card's left edge "
            "and "
            "ends at the right one, and the line under the box states the same byte count and the "
            "same mark either way. Click into the box and press the left arrow with the switch on. "
            "The key names a side of the band and the paragraph says which way its letters lie "
            "along "
            "it, so the mark steps toward the end of the value rather than its start, which is the "
            "same rule that makes backspace erase the letter a person has been walking away from. "
            "A "
            "page states the direction because it knows what it is showing: nothing is guessed "
            "from "
            "the letters, because a guess would turn round a page of English that happens to carry "
            "one foreign name. The face this page downloads carries Latin only, so the sentence "
            "here "
            "travels as a unit - a stack that holds the leftward letters sees them move on their "
            "own, "
            "and the tiers are where that walk is checked against numbers rather than against a "
            "font. "
            "What a bridge is handed stays the sentence: the bytes in the order they were written, "
            "with the direction kept for whoever draws them.",
            make_reading_demo(host, ctx)),
        make_chapter(
            host, ctx, "23", "The page asked louder",
            "A second design system is not a new kind of door: one bit the page already holds "
            "names "
            "a different table, and the frame that reads the bit is drawn wholly out of it - the "
            "square a family states, the button it pads, the ink the bytes are drawn in and the "
            "ring "
            "the keyboard leaves. What the louder table states differently is the ask rather than "
            "the "
            "palette: text at 7:1 instead of the 4.5 the shipped scale clears, surfaces edged in "
            "black because a tone a hair apart is no boundary anyone can find, no rounded corner "
            "except the ring that says one of a group, and marks big enough to strike. Press the "
            "switch and read the line under the box: both of its numbers are computed off "
            "whichever "
            "table the frame was built in, so the line cannot disagree with the page it sits on. "
            "Tab "
            "to the field above it and look at the edge the keyboard leaves: it turns blue, and "
            "that "
            "is arithmetic rather than taste. The neutral scale's resting edge is already "
            "near-black "
            "on a near-white well, so no edge louder than that one exists on the same pair - and "
            "no "
            "single tone reads 4.5:1 on a black square, on a white one and on the grey between "
            "them, "
            "which is why the mark takes a hue on the light families and white on the dark accent. "
            "The tier is where that grey is named and shown to fail, so the figure is a "
            "computation "
            "and not a claim. Ask for both systems at once and the contrast one wins, because it "
            "is "
            "the ask made for a reason a hand cannot see around. Nothing guesses any of it: a host "
            "that knows its reader says so with cf_app_config.theme or cf_use_theme, exactly as it "
            "names any other system, and a page that is never asked keeps the table it has.",
            make_contrast_demo(host, ctx)),
        make_note(host, ctx,
                  "F12 lays the frame's numbers over the page - the nodes it built, the slots that "
                  "were dirty, the commands it painted, the offer it laid out against, the "
                  "microseconds the frame took, and the words the box holding the keyboard is "
                  "announced by."),
    };

    return make_page(host, ctx, chapters, (uint32_t)(sizeof chapters / sizeof chapters[0]));
}

#endif /* CF_EXAMPLES_GALLERY_PAGE_H */
