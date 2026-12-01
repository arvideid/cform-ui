#include "cf/build.h"
#include "cf/node.h"
#include "cf/widget.h"

#include "cform_test.h"

/* The box this frame laid for a slot, or a rect of no extent where it laid none. A caller outside
 * src/node cannot index rect storage, so the tier reads the answer the frame gives. */
static cf_rect box_of(const cf_ctx *ctx, uint32_t slot) {
    const cf_rect *box = cf_frame_rect(ctx, slot);

    return box != NULL ? *box : (cf_rect){0.0f, 0.0f, 0.0f, 0.0f};
}

/*
 * The scroller is the first widget that clips: every case lays a viewport
 * over taller content, turns the wheel and reads where the content rides.
 */

static bool context_of(cf_ctx *ctx) {
    if (!cf_ctx_init(ctx, 64u * 1024u)) {
        CF_CHECK(false, "the context starts");
        return false;
    }

    return true;
}

/* One frame of the loop: a pane over content twice the window's height.
 * The widgets are declared inside the frame - the bytes they keep live in
 * the arena cf_frame_begin emptied. */
static void frame_of(cf_ctx *ctx, bool sized) {
    cf_frame_begin(ctx);

    cf_node child = {.style = cf_style_default()};
    child.style.width = CF_PX(100.0f);
    child.style.height = CF_PX(200.0f);
    const cf_node children[] = {child};

    cf_node pane = cf_scroller(ctx, "pane", children, 1u);
    pane.style.width = CF_PX(100.0f);

    if (sized) {
        pane.style.height = CF_PX(100.0f);
    }

    const cf_node roots[] = {pane};
    cf_node root = {.style = cf_style_default()};
    root.style.direction = CF_DIRECTION_COLUMN;
    root.style.width = CF_PX(100.0f);
    root.children = roots;
    root.child_count = 1u;

    cf_diff(ctx, &root);
    cf_frame_resolve(ctx);
    cf_frame_layout(ctx, (cf_available){.width = CF_PX(100.0f), .height = CF_PX(100.0f)},
                    (cf_point){.x = 0.0f, .y = 0.0f});
}

static uint32_t child_of(const cf_ctx *ctx, uint32_t slot, uint32_t index) {
    const cf_tree *tree = cf_frame_tree(ctx);

    if (tree == NULL || slot == CF_NO_LINK) {
        return CF_NO_LINK;
    }

    return tree->child_slots[tree->child_start[slot] + index];
}

/* The wheel lands where the pointer hovers: one move books the pane, one
 * scroll walks it. */
static void wheel(cf_ctx *ctx, float notches) {
    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_MOVE, .position = {.x = 10.0f, .y = 10.0f}});
    cf_input(ctx, (cf_event){.type = CF_EVENT_SCROLL, .wheel = {.x = 0.0f, .y = notches}});
}

static void the_wheel_walks_the_content_and_clamps_at_both_ends(void) {
    cf_ctx ctx;

    if (!context_of(&ctx)) {
        return;
    }

    cf_use_theme(&ctx, cf_theme_default());

    frame_of(&ctx, true);

    const uint32_t pane = child_of(&ctx, cf_frame_root(&ctx), 0u);
    const uint32_t content = child_of(&ctx, pane, 0u);

    CF_NEAR(box_of(&ctx, pane).height, 100.0f);
    CF_NEAR(box_of(&ctx, content).height, 200.0f);
    CF_NEAR(box_of(&ctx, content).y, 0.0f);

    wheel(&ctx, 1.0f);

    CF_NEAR(box_of(&ctx, content).y, 0.0f);

    frame_of(&ctx, true);

    CF_NEAR(box_of(&ctx, content).y, -96.0f);

    wheel(&ctx, 10.0f);
    frame_of(&ctx, true);

    CF_NEAR(box_of(&ctx, content).y, -100.0f);

    wheel(&ctx, -100.0f);
    frame_of(&ctx, true);

    CF_NEAR(box_of(&ctx, content).y, 0.0f);

    cf_ctx_free(&ctx);
}

static void a_scroller_without_a_height_of_its_own_never_walks(void) {
    cf_ctx ctx;

    if (!context_of(&ctx)) {
        return;
    }

    cf_use_theme(&ctx, cf_theme_default());

    frame_of(&ctx, false);

    const uint32_t pane = child_of(&ctx, cf_frame_root(&ctx), 0u);

    CF_NEAR(box_of(&ctx, pane).height, 200.0f);

    wheel(&ctx, 5.0f);
    frame_of(&ctx, false);

    const uint32_t content = child_of(&ctx, pane, 0u);

    CF_NEAR(box_of(&ctx, content).y, 0.0f);

    cf_ctx_free(&ctx);
}

/* A pane inside a page, both of them taller than what they show. The wheel
 * over the inner one reaches two handlers, and which of them moves is
 * everything a reader feels as scroll chaining. */
static void chained_frame(cf_ctx *ctx) {
    cf_frame_begin(ctx);

    cf_node block = {.style = cf_style_default()};
    block.style.width = CF_PX(100.0f);
    block.style.height = CF_PX(200.0f);
    const cf_node inside[] = {block};

    cf_node first = cf_scroller(ctx, "first", inside, 1u);
    first.style.width = CF_PX(100.0f);
    first.style.height = CF_PX(100.0f);

    cf_node second = cf_scroller(ctx, "second", inside, 1u);
    second.style.width = CF_PX(100.0f);
    second.style.height = CF_PX(100.0f);

    const cf_node pages[] = {first, second};
    cf_node root = cf_scroller(ctx, "page", pages, 2u);
    root.style.width = CF_PX(100.0f);
    root.style.height = CF_PX(100.0f);

    cf_diff(ctx, &root);
    cf_frame_resolve(ctx);
    cf_frame_layout(ctx, (cf_available){.width = CF_PX(100.0f), .height = CF_PX(100.0f)},
                    (cf_point){.x = 0.0f, .y = 0.0f});
}

/* The notch that moves the pane is taken there; the one the pane has no room
 * for climbs on to the page around it. */
static void a_notch_the_inner_pane_cannot_take_walks_the_page(void) {
    cf_ctx ctx;

    if (!context_of(&ctx)) {
        return;
    }

    cf_use_theme(&ctx, cf_theme_default());

    chained_frame(&ctx);

    const uint32_t page = cf_frame_root(&ctx);
    const uint32_t page_content = child_of(&ctx, page, 0u);
    const uint32_t pane = child_of(&ctx, page_content, 0u);
    const uint32_t pane_content = child_of(&ctx, pane, 0u);

    wheel(&ctx, 1.0f);
    chained_frame(&ctx);

    CF_NEAR(box_of(&ctx, pane_content).y, -96.0f);
    CF_NEAR(box_of(&ctx, page_content).y, 0.0f);

    /* Two more notches than the pane has left: it still moves, so the notch
     * stays its business and the page has not been asked for anything. */
    wheel(&ctx, 2.0f);
    chained_frame(&ctx);

    CF_NEAR(box_of(&ctx, pane_content).y, -100.0f);
    CF_NEAR(box_of(&ctx, page_content).y, 0.0f);

    /* Now the pane is at its end. A notch it cannot spend is not its to keep,
     * and a page that stood still for it would read as a column that has
     * swallowed the wheel. The rects are absolute, so the pane's content rides
     * the page's ninety-six on top of its own hundred: the pane's offset has not
     * moved, and the notch has been spent once rather than twice. */
    wheel(&ctx, 1.0f);
    chained_frame(&ctx);

    CF_NEAR(box_of(&ctx, pane_content).y, -196.0f);
    CF_NEAR(box_of(&ctx, page_content).y, -96.0f);

    cf_ctx_free(&ctx);
}

/* A pane taller than what it shows, with the only focusable box parked below
 * the fold. Reaching it by keyboard is worth nothing if the eye cannot find it,
 * so the Tab that lands there moves the pane - and the frame after shows the
 * box wholly inside. This is the reveal proven through the real build path: the
 * key writes the offset, the next build reads it back into the content's inset. */
static void reveal_frame(cf_ctx *ctx) {
    cf_frame_begin(ctx);

    cf_node filler = {.style = cf_style_default()};
    filler.style.width = CF_PX(100.0f);
    filler.style.height = CF_PX(150.0f);

    cf_node button = {.style = cf_style_default()};
    button.style.width = CF_PX(100.0f);
    button.style.height = CF_PX(50.0f);
    button.focusable = true;

    const cf_node inside[] = {filler, button};
    cf_node pane = cf_scroller(ctx, "pane", inside, 2u);
    pane.style.width = CF_PX(100.0f);
    pane.style.height = CF_PX(100.0f);

    cf_diff(ctx, &pane);
    cf_frame_resolve(ctx);
    cf_frame_layout(ctx, (cf_available){.width = CF_PX(100.0f), .height = CF_PX(100.0f)},
                    (cf_point){.x = 0.0f, .y = 0.0f});
}

static void tabbing_to_an_offscreen_control_scrolls_it_into_view(void) {
    cf_ctx ctx;

    if (!context_of(&ctx)) {
        return;
    }

    reveal_frame(&ctx);

    const uint32_t pane = cf_frame_root(&ctx);
    const uint32_t content = child_of(&ctx, pane, 0u);
    const uint32_t button = child_of(&ctx, content, 1u);

    CF_NEAR(box_of(&ctx, button).y, 150.0f);

    cf_input(&ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = CF_KEY_TAB});

    CF_CHECK(cf_focused(&ctx, cf_node_id(&ctx, button)), "the only focusable box takes the Tab");

    reveal_frame(&ctx);

    /* The pane rode the 100 points between the box's bottom and the viewport's,
     * no further - it stops where the control's edge meets the fold. */
    CF_NEAR(box_of(&ctx, content).y, -100.0f);
    CF_NEAR(box_of(&ctx, button).y, 50.0f);

    cf_ctx_free(&ctx);
}

/* One key, the way the shell hands it over: nothing held, nothing typed. */
static void key(cf_ctx *ctx, cf_key which) {
    cf_input(ctx, (cf_event){.type = CF_EVENT_KEY_DOWN, .key = (uint32_t)which});
}

/*
 * The six keys a scrolling box is read with, answered by the tree rather than by the
 * widget: the pane the keyboard stands on takes the key, an arrow walks a line, a page
 * keeps a band of the last one in view, and the two ends hold. The fixture is the
 * reveal's - a hundred points of window over two hundred of content, so the range the
 * keys have to walk is a hundred.
 */
static void the_keys_walk_the_pane_the_keyboard_stands_on(void) {
    cf_ctx ctx;

    if (!context_of(&ctx)) {
        return;
    }

    cf_use_theme(&ctx, cf_theme_default());

    reveal_frame(&ctx);

    const uint32_t pane = cf_frame_root(&ctx);
    const uint32_t content = child_of(&ctx, pane, 0u);

    CF_NEAR(box_of(&ctx, content).y, 0.0f);

    key(&ctx, CF_KEY_DOWN);
    CF_CHECK(cf_frame_requested(&ctx), "a pane that moved asks for the frame that shows it");

    reveal_frame(&ctx);
    CF_NEAR(box_of(&ctx, content).y, -40.0f);

    key(&ctx, CF_KEY_UP);
    reveal_frame(&ctx);
    CF_NEAR(box_of(&ctx, content).y, 0.0f);

    key(&ctx, CF_KEY_PAGE_DOWN);
    reveal_frame(&ctx);
    CF_NEAR(box_of(&ctx, content).y, -90.0f);

    key(&ctx, CF_KEY_END);
    reveal_frame(&ctx);
    CF_NEAR(box_of(&ctx, content).y, -100.0f);

    key(&ctx, CF_KEY_HOME);
    reveal_frame(&ctx);
    CF_NEAR(box_of(&ctx, content).y, 0.0f);

    /* Past either end the key is spent, and a frame the pane cannot use is one the
     * shell would be woken for nothing. */
    key(&ctx, CF_KEY_HOME);
    CF_CHECK(!cf_frame_requested(&ctx), "a key at the top of a pane asks for no frame");

    /* A chord is the host's: a pane that ate Ctrl+PageDown would take a binding the
     * shell has already promised somebody else. */
    cf_input(&ctx, (cf_event){.type = CF_EVENT_KEY_DOWN,
                              .key = (uint32_t)CF_KEY_PAGE_DOWN,
                              .mods = (uint32_t)CF_MOD_CONTROL});

    reveal_frame(&ctx);
    CF_NEAR(box_of(&ctx, content).y, 0.0f);

    cf_ctx_free(&ctx);
}

/*
 * A header kept out of the document it walks.
 *
 * That is the only shape a bar which stays put while the prose moves under it can have -
 * declared inside the pane it rides away with the page, declared over it and it buries the
 * words - and the price is that the box the keyboard stands on is no longer a pane. The keys
 * read down as well as up, or a page with a header at the top cannot be read to its end.
 */
static cf_node header_page(cf_ctx *ctx, void *user_data) {
    cf_node block = {.style = cf_style_default()};
    block.style.width = CF_PX(100.0f);
    block.style.height = CF_PX(200.0f);

    const cf_node inside[] = {block};
    cf_node pane = cf_scroller(ctx, "pane", inside, 1u);
    pane.style.width = CF_PX(100.0f);
    pane.style.height = CF_PX(100.0f);

    cf_node head = {.style = cf_style_default()};
    head.style.width = CF_PX(100.0f);
    head.style.height = CF_PX(20.0f);

    const cf_node parts[] = {head, pane};
    cf_node root = {.style = cf_style_default()};
    root.style.direction = CF_DIRECTION_COLUMN;
    root.style.width = CF_PX(100.0f);
    /* The list is copied into the frame rather than pointed at: this tree is read after
     * the callback returns, when an array on its stack is gone. */
    root.children = cf_children(ctx, parts, 2u);
    root.child_count = 2u;

    (void)user_data;

    return root;
}

static void a_key_walks_the_pane_under_a_root_that_is_not_one(void) {
    cf_ctx ctx;
    cf_command_list list = {0};
    const cf_size window = {100.0f, 120.0f};

    if (!context_of(&ctx)) {
        return;
    }

    cf_use_theme(&ctx, cf_theme_default());
    cf_frame_run(&ctx, header_page, NULL, window, 1.0f / 60.0f, &list);

    const uint32_t content = child_of(&ctx, child_of(&ctx, cf_frame_root(&ctx), 1u), 0u);
    const float resting = box_of(&ctx, content).y;

    CF_NEAR(resting, 20.0f);

    key(&ctx, CF_KEY_PAGE_DOWN);
    CF_CHECK(cf_frame_requested(&ctx),
             "the pane under the header took the key the root could not answer");

    cf_frame_run(&ctx, header_page, NULL, window, 1.0f / 60.0f, &list);

    /* Ninety of the pane's own hundred, the same reading the case above gets from a root
     * that is the pane: where the scroller sits in the tree is none of a key's business. */
    CF_NEAR(box_of(&ctx, content).y, resting - 90.0f);

    key(&ctx, CF_KEY_HOME);
    cf_frame_run(&ctx, header_page, NULL, window, 1.0f / 60.0f, &list);
    CF_NEAR(box_of(&ctx, content).y, resting);

    cf_ctx_free(&ctx);
}

/*
 * A pane inside a page, both of them taller than what they show, with the one box the
 * keyboard can stand on inside the inner pane and wholly in view - so the focus that
 * moves onto it reveals nothing and both offsets start where a reader left them.
 */
static void nested_frame(cf_ctx *ctx) {
    cf_frame_begin(ctx);

    cf_node spot = {.style = cf_style_default()};
    spot.style.width = CF_PX(100.0f);
    spot.style.height = CF_PX(20.0f);
    spot.focusable = true;

    cf_node tail = {.style = cf_style_default()};
    tail.style.width = CF_PX(100.0f);
    tail.style.height = CF_PX(180.0f);

    const cf_node inside[] = {spot, tail};
    cf_node inner = cf_scroller(ctx, "inner", inside, 2u);
    inner.style.width = CF_PX(100.0f);
    inner.style.height = CF_PX(100.0f);

    cf_node other = {.style = cf_style_default()};
    other.style.width = CF_PX(100.0f);
    other.style.height = CF_PX(100.0f);

    const cf_node pages[] = {inner, other};
    cf_node page = cf_scroller(ctx, "page", pages, 2u);
    page.style.width = CF_PX(100.0f);
    page.style.height = CF_PX(100.0f);

    cf_diff(ctx, &page);
    cf_frame_resolve(ctx);
    cf_frame_layout(ctx, (cf_available){.width = CF_PX(100.0f), .height = CF_PX(100.0f)},
                    (cf_point){.x = 0.0f, .y = 0.0f});
}

/* The inner pane takes the key while it has room and gives it up to the page once it
 * has none, which is the same chaining the wheel already runs. */
static void a_key_the_inner_pane_has_no_room_for_walks_the_page(void) {
    cf_ctx ctx;

    if (!context_of(&ctx)) {
        return;
    }

    cf_use_theme(&ctx, cf_theme_default());

    nested_frame(&ctx);

    const uint32_t page = cf_frame_root(&ctx);
    const uint32_t page_content = child_of(&ctx, page, 0u);
    const uint32_t inner = child_of(&ctx, page_content, 0u);
    const uint32_t inner_content = child_of(&ctx, inner, 0u);
    const cf_id spot = cf_node_id(&ctx, child_of(&ctx, inner_content, 0u));

    cf_focus(&ctx, spot);
    CF_CHECK(cf_focused(&ctx, spot), "the box that is wholly in view takes the keyboard");

    nested_frame(&ctx);

    /* Bringing a box into view is not the same as moving a pane, and the frame that
     * would show one is not owed the other. */
    CF_NEAR(box_of(&ctx, inner_content).y, 0.0f);
    CF_NEAR(box_of(&ctx, page_content).y, 0.0f);

    key(&ctx, CF_KEY_PAGE_DOWN);
    nested_frame(&ctx);

    /* Ninety of the inner's hundred, and the page around it was never asked. */
    CF_NEAR(box_of(&ctx, inner_content).y, -90.0f);
    CF_NEAR(box_of(&ctx, page_content).y, 0.0f);

    key(&ctx, CF_KEY_PAGE_DOWN);
    nested_frame(&ctx);

    CF_NEAR(box_of(&ctx, inner_content).y, -100.0f);
    CF_NEAR(box_of(&ctx, page_content).y, 0.0f);

    /* Now the inner one is at its end. The rects are absolute, so the inner's content
     * rides the page's ninety along with its own hundred. */
    key(&ctx, CF_KEY_PAGE_DOWN);
    nested_frame(&ctx);

    CF_NEAR(box_of(&ctx, inner_content).y, -190.0f);
    CF_NEAR(box_of(&ctx, page_content).y, -90.0f);

    cf_ctx_free(&ctx);
}

/*
 * The wheel button held down, then the hand moving away from where it went down.
 *
 * These frames go through cf_frame_run rather than the hand-stepped begin-and-layout
 * the other cases use, because the glide is a distance over time and a frame stepped
 * by hand covers no time at all: the interval is the only thing that moves it.
 */
static cf_node glide_pane(cf_ctx *ctx, void *user_data) {
    cf_node block = {.style = cf_style_default()};
    block.style.width = CF_PX(100.0f);
    block.style.height = CF_PX(200.0f);

    const cf_node inside[] = {block};
    cf_node pane = cf_scroller(ctx, "pane", inside, 1u);
    pane.style.width = CF_PX(100.0f);
    pane.style.height = CF_PX(100.0f);

    (void)user_data;

    return pane;
}

static void move_to(cf_ctx *ctx, float y) {
    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_MOVE, .position = {.x = 10.0f, .y = y}});
}

static void the_wheel_button_glides_the_pane_until_the_hand_lets_go(void) {
    cf_ctx ctx;

    if (!context_of(&ctx)) {
        return;
    }

    cf_use_theme(&ctx, cf_theme_default());

    cf_command_list list = {0};
    const cf_size window = {.width = 100.0f, .height = 100.0f};

    cf_frame_run(&ctx, glide_pane, NULL, window, 0.0f, &list);

    const uint32_t pane = cf_frame_root(&ctx);
    const uint32_t content = child_of(&ctx, pane, 0u);

    CF_NEAR(box_of(&ctx, content).y, 0.0f);

    move_to(&ctx, 50.0f);
    cf_input(&ctx, (cf_event){.type = CF_EVENT_POINTER_DOWN,
                              .button = (uint32_t)CF_POINTER_BUTTON_MIDDLE,
                              .position = {.x = 10.0f, .y = 50.0f}});

    /* Three points past the anchor is the hand settling on the button, and a page that
     * glided off that would read as a page that cannot hold still. */
    move_to(&ctx, 53.0f);
    cf_frame_run(&ctx, glide_pane, NULL, window, 0.5f, &list);
    CF_NEAR(box_of(&ctx, content).y, 0.0f);

    /* Sixteen points away is a hundred and twenty a second, and the frame covers half:
     * the pane walks sixty, which is a distance rather than a wheel notch. */
    move_to(&ctx, 66.0f);
    cf_frame_run(&ctx, glide_pane, NULL, window, 0.5f, &list);
    CF_NEAR(box_of(&ctx, content).y, -60.0f);
    CF_CHECK(cf_frame_requested(&ctx), "a pane still gliding asks for the next frame");

    /* The end of the range stops the ask rather than the motion: a glide that has walked
     * all it can would otherwise wake this page forever. */
    cf_frame_run(&ctx, glide_pane, NULL, window, 0.5f, &list);
    CF_NEAR(box_of(&ctx, content).y, -100.0f);

    cf_frame_run(&ctx, glide_pane, NULL, window, 0.5f, &list);
    CF_NEAR(box_of(&ctx, content).y, -100.0f);
    CF_CHECK(!cf_frame_requested(&ctx), "a glide that ran out asks for nothing more");

    /* Letting go ends the session where it stands, and the hand moving on after that
     * moves the pointer and nothing else. */
    cf_input(&ctx, (cf_event){.type = CF_EVENT_POINTER_UP, .position = {.x = 10.0f, .y = 66.0f}});
    move_to(&ctx, 90.0f);
    cf_frame_run(&ctx, glide_pane, NULL, window, 0.5f, &list);

    CF_NEAR(box_of(&ctx, content).y, -100.0f);

    cf_ctx_free(&ctx);
}

int main(void) {
    printf("widget scroll\n");

    CF_RUN(the_wheel_walks_the_content_and_clamps_at_both_ends);
    CF_RUN(a_scroller_without_a_height_of_its_own_never_walks);
    CF_RUN(a_notch_the_inner_pane_cannot_take_walks_the_page);
    CF_RUN(tabbing_to_an_offscreen_control_scrolls_it_into_view);
    CF_RUN(the_keys_walk_the_pane_the_keyboard_stands_on);
    CF_RUN(a_key_walks_the_pane_under_a_root_that_is_not_one);
    CF_RUN(a_key_the_inner_pane_has_no_room_for_walks_the_page);
    CF_RUN(the_wheel_button_glides_the_pane_until_the_hand_lets_go);

    return CF_REPORT();
}
