#ifndef CF_WIDGET_H
#define CF_WIDGET_H

#include "cf/node.h"
#include "cf/paint.h"
#include "cf/text.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The widgets are declaration-filling functions: each returns a cf_node whose
 * fields it has stated, so a build composes them like any other declaration
 * and the diff, resolver and dispatcher see nothing special. Whatever a
 * widget needs beyond the node vocabulary - text, fonts, tones - arrives as
 * an argument, and the per-frame bytes it keeps live in the context's frame
 * arena, which holds from cf_frame_begin until the frame that declared them
 * ends. A widget that takes children copies them into that arena, so a build
 * may hand one over on its own stack.
 */

/*
 * The ask a button answers: the node the button kept, handed as the reference that stays good
 * across a rebuild, so the handler can read this frame's rect and interaction state off the
 * context by `cf_node_slot` and ask the same box again in a later frame. The user pointer is the
 * one the build handed the button. A click and a key are the same ask here, and the callback is not
 * told which one came.
 */
typedef void (*cf_on_press)(cf_ctx *ctx, cf_id node, void *user_data);

/*
 * One line of text, drawn through the fonts the build loaded and toned with
 * the color it states. The bytes are borrowed: they must outlive the frame
 * that declares the label, which a static or an arena string both do. The
 * text caps at one line and closes with the ellipsis when the box cannot
 * hold it. A NULL context or a font stack without fonts answers a
 * declaration that measures and paints nothing.
 */
cf_node cf_label(cf_ctx *ctx, cf_string text, const cf_text_stack *stack, cf_color color);

/*
 * A themed press target. The name keys the button's identity across builds;
 * the children - a label, an icon - sit inside the theme's resting box, and
 * the theme's variants paint hover, press, focus and disabled over it. The ask
 * fires on the release that starts on the button and ends inside its rect, and
 * on Enter or the space bar while the button holds the focus. The button
 * declares that focus for its caller, since a role paints a control and does not
 * make it reachable. A NULL context, name or handler answers a declaration that
 * draws nothing and fires nothing.
 */
cf_node cf_button(cf_ctx *ctx, const char *name, cf_on_press on_press, void *user_data,
                  const cf_node *children, uint32_t child_count);

/*
 * A themed switch: the same box, on or off. `checked` is the build's bit, read when the
 * box is declared and written back when a person flips it - the memory and its lifetime
 * stay the caller's, exactly as a field's buffer does, so a page that decides to switch
 * something off itself has only to move the bit before the next build. `on_toggle` may be
 * NULL: the page that reads its own bit on the next frame needs nobody to tell it, and the
 * one that saves as soon as a box changes does.
 *
 * The ask is the same from either door - the release that starts on the box and ends
 * inside it, and Enter or the space bar while the box holds the focus - and the handler is
 * not told which came. A switched-off box answers neither, which is the node layer's rule
 * rather than this widget's. The theme's checked variant is what paints the difference, so
 * a box that is on and a box that is off differ however the design system says they
 * should; `cf_node.checked` is what a bridge announces, and `cf_semantic_visit` reports a
 * box the build never named by no words at all, so a page gives the box its caption the
 * way it gives a field one.
 *
 * A NULL context, name or bit answers a declaration that draws nothing and fires nothing.
 */
cf_node cf_checkbox(cf_ctx *ctx, const char *name, bool *checked, cf_on_press on_toggle,
                    void *user_data);

/*
 * The ends a number moves between, and the number. `value` is the build's, read when the box is
 * declared and written back when a person moves it - the arrangement a switch keeps with its bit,
 * so a page that decides to move the number itself has only to move it before the next build.
 * `low` and `high` are the bounds the widget clamps to, and a `step` above zero snaps the value to
 * it and makes one arrow one step; a step of zero means the number is continuous and the keyboard
 * takes a twentieth of the range at a time.
 */
typedef struct cf_range {
    float *value;
    float low;
    float high;
    float step;
} cf_range;

/*
 * A themed range: a bar with a mark on it that a person drags or moves with the keys. The control
 * answers the number rather than a word about it, so a page that saves a setting on release, or
 * reads it every frame, gets both from the same pointer.
 *
 * Where the mark stands and how far it travels are the control's shape and stay the same in every
 * design system; the bar's tone, the filled part and the mark's own colour come from the theme's
 * slider family and the design system's ink. A box that is switched off answers no press and no
 * key, and the arrows a person presses with a shell key in their chord belong to the host.
 *
 * The keys are the ones the platform's range controls answer: the right and up arrows raise the
 * number and the left and down lower it, by one step where a step was stated and by a twentieth of
 * the range where it was not. Page Up and Page Down take ten steps, or a fifth of the range, and
 * Home and End go to the ends. A press that starts on the box jumps to where it landed and follows
 * the pointer until it is released, which is also the answer to a drag that leaves the box on the
 * way out - the number stops where the hand went rather than undoing itself.
 *
 * `on_change` may be NULL for a page that reads its own number on the next frame. Every move rings
 * the door a field's typing rings as well - the node's own `change` handler, which the build hangs
 * on the box it was handed - so a page that validates as a number changes is asked once per move
 * rather than once per keystroke, and a live region can say the new number out. A NULL context, a
 * NULL value or a range whose top sits below its bottom answers a declaration that draws nothing
 * and fires nothing.
 */
cf_node cf_slider(cf_ctx *ctx, const char *name, cf_range range, cf_on_press on_change,
                  void *user_data);

/*
 * The group a set of mutually-exclusive options is held under: the name their keys share, the
 * build's number for which of them is chosen, and how many the group has.
 *
 * `chosen` is arranged the way a switch's bit and a range's float are - read when an option is
 * declared, written back when a hand moves the choice - so a page that decides for itself has only
 * to move the number before the next build. The options of a group are numbered from zero to one
 * less than `count`, and a group whose number sits outside them shows no choice at all until the
 * page puts it back: nothing here is clamped behind a caller's back, because a page that lost its
 * answer should see that it did.
 */
typedef struct cf_group {
    const char *name;
    int *chosen;
    uint32_t count;
} cf_group;

/*
 * One option of a group, drawn as a round mark that is filled when it is the chosen one. A page
 * lays its options in a column and writes each caption beside it, exactly as it does for a switch:
 * the mark carries the state, and the words a person reads belong to the page.
 *
 * The group, and not the option, is what the keyboard walks. Only the chosen option declares that
 * it takes focus, so Tab lands on the group at the answer it holds and moves on, which is the shape
 * a person meets on a platform's own radio group: several decisions, one stop. The arrows then walk
 * the options themselves - up and left take the one before, down and right the one after, wrapping
 * at either end, and Home and End go to the ends - and each arrow moves the choice and the keyboard
 * together, so the ring is standing on the answer a person just took. The keys stop there rather
 * than climbing: an arrow that also scrolled the pane would move the page out from under the hand
 * setting it, and a chord with a shell key in it belongs to the host.
 *
 * A press picks the option under it, and Enter or the space bar picks the one the keyboard stands
 * on. Either bring the ring with the choice, so the next arrow continues from what the hand pointed
 * at. Picking the option already chosen writes the same number and rings no door, because a choice
 * that did not change is not a thing to be told about; every pick that did change runs the caller's
 * handler and the node's own `change` ask, which is where a page saves the answer and a live region
 * says it out.
 *
 * The arrows walk the group's numbers rather than its reachability: an option the page switched off
 * answers no press, no key and no focus, as anywhere else in the node layer. An arrow that lands
 * the choice on it moves the answer and asks for a ring the frame refuses, and the option that held
 * the keyboard has stopped taking it as well, so the keyboard goes where a dead holder goes: back
 * to the box the person tabbed in from, or to nobody. A page that means an answer to be unreachable
 * leaves it out of the group.
 *
 * What the options belong to is the box that holds them: a page states `CF_ACCESS_GROUP` and the
 * group's words on that container, which is what a bridge then reads the options against.
 *
 * A NULL context or group name, a missing `chosen`, a group with no options and an option numbered
 * outside them all answer a declaration that draws nothing. The last is the page's mistake rather
 * than the widget's to hide: an option outside its group cannot be drawn as a choice at all. Two
 * options that share a number are the same option declared twice - they key alike, so the keyboard
 * and the arrow walk find the first of them - and a page that means two answers gives them two
 * numbers.
 */
cf_node cf_radio(cf_ctx *ctx, cf_group group, int value, cf_on_press on_pick, void *user_data);

/*
 * A bar that says how far a piece of work has got: the same two ends and number a range carries,
 * read and never written. The page moves the number as its work runs and the bar follows on the
 * frame that declares it, which is the whole of the agreement - there is no handler to hand the
 * widget, because a bar answers no press, no key and no focus, and a person cannot set how far a
 * download has got.
 *
 * `measured.step` is a keyboard rule and this control answers no keyboard, so it is ignored. The
 * number a bridge hears is the clamped one: a page whose value sits past the end it stated is drawn
 * and announced at that end rather than at the arithmetic it wrote.
 *
 * The bar's own depth, tone and corner come from the theme's progress family, and the filled part
 * takes the ink the page reads by - the same tone a range's mark and a ring's dot wear, so the one
 * colour a design system reserves for a person's decisions is also the colour of the work they
 * asked for. A frame with no design system states the box itself, and an empty bar is then a line
 * with no height in it: nothing drawn, which is the honest answer to a page that asked for no look
 * at all.
 *
 * A NULL context, name or number, and a range whose top sits below its bottom, answer a declaration
 * that draws nothing.
 */
cf_node cf_progress(cf_ctx *ctx, const char *name, cf_range measured);

/*
 * A box that paints a texture the backend issued when the app uploaded it.
 * The content is borrowed: it must outlive the frame that declares the
 * image, which a static or a frame-arena block both do. The theme's resting
 * box sits under the texture, and the content's own extent sizes the box
 * unless the build states one. A NULL context, name or content answers a
 * declaration that draws nothing.
 */
cf_node cf_image(cf_ctx *ctx, const char *name, const cf_image_content *content);

/*
 * The bytes a field edits in place: a buffer the build owns, how much of it
 * is in use, and how much it holds, plus where the caret stands and where the
 * selection it extends runs back to. Offsets count bytes from the start of the
 * buffer, and a caret past the end reads as one at the end, so a build that
 * writes the bytes itself needs no call to move the marks.
 *
 * `mark` equal to `caret` selects nothing. The field writes through the whole
 * struct for as long as the build keeps declaring the field - the memory and
 * its lifetime stay the build's.
 *
 * `refusals` counts the runs the field would not take because the buffer had no
 * room for them whole: a typed run, a cut that did not free enough, a pasted one.
 * The field never inserts half a sequence, so a page that means to say "there is no
 * room left" watches this number instead of a caret that stopped moving. A build
 * that writes the bytes itself leaves it alone - it is the field's refusals, not the
 * buffer's history.
 *
 * `direction` is which way the value's letters travel. It moves the caret's steps and the edge the
 * rows begin from; it does not touch the bytes or the offsets, so a build that reads the value back
 * sees the sentence in the order it was written in either way. CF_TEXT_LTR (the zero value) is the
 * field this API shipped with.
 */
typedef struct cf_text_edit {
    char *chars;
    uint32_t length;
    uint32_t capacity;
    uint32_t caret;
    uint32_t mark;
    uint32_t refusals;
    cf_text_direction direction;
} cf_text_edit;

/*
 * Whether a field's Enter breaks a line, and with it what the value asks of its box.
 * The mode is the build's word and never a reading of the box: a field whose box came
 * out one row tall is still a multiline field if that is what was declared, and one
 * that grew past a row is still a single-line one. CF_FIELD_SINGLE (the zero value) is
 * the field this API shipped with - the value refuses to wrap, so it keeps one row's
 * height whatever it holds, and Enter is left unstopped for the node's `activate`.
 * CF_FIELD_MULTILINE lets the value break where it wraps and where a newline puts it:
 * Enter writes that break, a pasted run may carry one, and up and down step the caret
 * between the rows the box lays. Appended, so the modes stay the numbers they are.
 */
typedef enum cf_field_mode { CF_FIELD_SINGLE, CF_FIELD_MULTILINE } cf_field_mode;

/*
 * A themed text box. The field declares that it takes the keyboard, so the press
 * that starts inside books focus on the field itself rather than on a box its role
 * named, and the keys the focused field receives edit the buffer in place: what
 * the keyboard wrote lands at the caret over whatever is selected, backspace and
 * delete take the selection or the character on the side they name, and left, right,
 * home and end move the caret - holding shift extends the selection instead. A
 * character is what a reader sees rather than a byte, so an accent written onto a
 * letter and a family of joined pictures each cross on one keypress
 * (cf_text_next_cluster). A press places the caret under the pointer and a drag from it
 * selects to wherever the pointer went; a single-line field keeps its height whatever it
 * holds, and the box slides along the value to keep the caret in view. Left and
 * right held on either Control or a command key move a word rather than a character:
 * the run of letters and digits the caret stands in, the run of anything else, or
 * the blanks ahead and the run after them. A word is named by its first byte, so
 * anything above ASCII is neither blank nor letter and an unspaced run of it steps as
 * one word.
 *
 * The theme's focused variant hands out the caret and selection tones, so an
 * unfocused field shows its bytes and nothing else. A NULL context, name or
 * buffer answers a declaration that draws nothing and edits nothing; without
 * fonts it still edits and only draws nothing.
 *
 * Beyond the keys that move the caret and the bytes, the field answers three groups
 * of chords on either Control or a command key. C, X and V trade the selection with
 * the host's clipboard, and a host that names none leaves the three to the page. A
 * puts both marks on the ends of the value, which is the state those three and the
 * next key typed are after. Z walks back over the field's own edits, and Y, or shift
 * with Z, walks them forward again. That history is a ring of whole copies of the
 * buffer with its marks, kept for as long as the field is declared. The ring rides under
 * a name built from the field's own rather than under the field's name, so a page that
 * keeps the value under that name is not handed the field's block to edit its bytes in.
 * It holds sixteen copies inside four KiB, so a field over a long value
 * walks back through fewer steps and one over a buffer past about two KiB keeps no
 * history at all, leaving those two keys where it leaves the others it cannot serve.
 *
 * Two keys are left for whoever declared the box. The field keeps a bare space bar as
 * the character the device sends beside it, so no ask to act comes out of the box a
 * person is still typing into, and a single-line field leaves Enter unstopped: the shell
 * asks the node's own `activate` handler, which is where a page puts what to do with a
 * value that is done with. A space held with a chord modifier climbs with the chord, and
 * so does an Enter that a chord rode in on - in either mode.
 *
 * Up and down belong to the mode. A single-line field names no row, so it stops for
 * neither and the arrows climb to the page; a multiline one lays the value into rows and
 * answers the same two keys the way a click is answered - along the rows the box paints,
 * at the distance the caret had travelled across its own.
 *
 * The other door is `change`, and the field reports through it: every key that wrote or
 * took bytes runs it once, on the event that did it, before the page is built again, so a
 * form that validates as you type reads its buffer there. A key that only moved the caret
 * or the selection, a run the buffer had no room for and a step at the end of the history
 * write nothing, so they report nothing.
 *
 * A run an input method is still deciding arrives on `CF_EVENT_COMPOSITION` as the whole text
 * it holds, and never enters the buffer: the field splices those bytes into the rows it lays,
 * over the selection the run began on, in the theme's marked tone, so a reader sees what is
 * being weighed while the value the page owns keeps only what was settled on. The run belongs
 * to the keyboard that opened it. While one stands every key the method may already have spent
 * is answered by giving the run up and stopping - a backspace takes no byte out of a value the
 * person was still choosing - except Tab, which is the tree's move rather than the method's and
 * takes the run with it. The words chosen out of it arrive afterwards as ordinary text over the
 * bytes the run covered, an empty run gives it up whole, and a frame that moves the keyboard to
 * another box hands the run back with it. Where the run stands is `cf_frame_composition_rect`,
 * the box the shell reports to the device; a run longer than the field's own room is refused
 * whole, the way a paste too long for the buffer is.
 */
cf_node cf_field(cf_ctx *ctx, const char *name, cf_text_edit *text, const cf_text_stack *stack,
                 cf_field_mode mode);

/*
 * A viewport that walks its children with the wheel: the offset lives in the
 * block the name keys, the children ride a content box that moves by the
 * offset, and the box clips what it cannot show. The caller sizes the box -
 * a scroller with no height of its own hugs its content and never walks.
 * The walked range is the content box against the viewport's own, so padding
 * on the viewport is spent at the top and lost at the bottom: pad the column
 * the children ride in, not the window. A notch walks the content toward its
 * end. A NULL context or name answers a declaration that draws nothing.
 */
cf_node cf_scroller(cf_ctx *ctx, const char *name, const cf_node *children, uint32_t child_count);

/* The row a list shows: `index` counts the list's rows from its start,
 * whether or not the window is on them. The list sizes and keys the row
 * it gets - the geometry is the virtualization's to keep. */
typedef cf_node (*cf_row_fn)(cf_ctx *ctx, uint32_t index, void *user_data);

/*
 * A scroller over rows of one height, declaring only the rows the viewport
 * can see: `viewport_height` is the box the list gives itself, `row_height`
 * the height every row is held to, and make_row declares one row at a time
 * for the indexes in view. Rows key themselves by index under the list's
 * name, so a row keeps its slot while it stays visible and yields it when
 * it does not. A NULL context, name or row builder, or a row height of
 * nothing, answers a declaration that draws nothing.
 */
cf_node cf_list(cf_ctx *ctx, const char *name, float viewport_height, float row_height,
                uint32_t row_count, cf_row_fn make_row, void *user_data);

#ifdef __cplusplus
}
#endif
#endif
