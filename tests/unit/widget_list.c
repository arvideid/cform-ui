#include <string.h>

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
 * The list is the scroller with a window: only the rows in view are
 * declared, the wheel turns the window by rows, and a row keeps its slot
 * for as long as it stays visible.
 */

static cf_ctx *context_of(void) {
    cf_ctx *ctx = cf_ctx_new((cf_ctx_config){.frame_bytes = 64u * 1024u});

    if (ctx == NULL) {
        CF_CHECK(false, "the context starts");
    }

    return ctx;
}

/* One row: a plain box. The list holds it to the height it dealt and keys
 * it by index under the list's name. */
static cf_node make_row(cf_ctx *ctx, uint32_t index, void *user_data) {
    (void)ctx;
    (void)index;
    (void)user_data;
    return (cf_node){.style = cf_style_default()};
}

/* One frame of the loop: fifty twenty-point rows under a hundred-point
 * window. The list is declared inside the frame, beside the bytes it keeps. */
static void frame_named(cf_ctx *ctx, const char *name) {
    cf_frame_begin(ctx);

    cf_node list = cf_list(ctx, name, 100.0f, 20.0f, 50u, make_row, NULL);
    const cf_node roots[] = {list};
    cf_node root = {.style = cf_style_default()};
    root.style.direction = CF_DIRECTION_COLUMN;
    root.style.width = CF_PX(100.0f);
    root.style.height = CF_PX(100.0f);
    root.children = roots;
    root.child_count = 1u;

    cf_diff(ctx, &root);
    cf_frame_resolve(ctx);
    cf_frame_layout(ctx, (cf_available){.width = CF_PX(100.0f), .height = CF_PX(100.0f)},
                    (cf_point){.x = 0.0f, .y = 0.0f});
}

static void frame_of(cf_ctx *ctx) {
    frame_named(ctx, "rows");
}

static uint32_t child_of(const cf_ctx *ctx, uint32_t slot, uint32_t index) {
    const cf_tree *tree = cf_frame_tree(ctx);

    if (tree == NULL || slot == CF_NO_LINK) {
        return CF_NO_LINK;
    }

    return tree->child_slots[tree->child_start[slot] + index];
}

static uint32_t child_count_of(const cf_ctx *ctx, uint32_t slot) {
    const cf_tree *tree = cf_frame_tree(ctx);

    if (tree == NULL || slot == CF_NO_LINK) {
        return 0u;
    }

    return tree->child_start[slot + 1u] - tree->child_start[slot];
}

/* The wheel lands where the pointer hovers: one move books the list, one
 * scroll walks it. */
static void wheel_at(cf_ctx *ctx, float x, float notches) {
    cf_input(ctx, (cf_event){.type = CF_EVENT_POINTER_MOVE, .position = {.x = x, .y = 10.0f}});
    cf_input(ctx, (cf_event){.type = CF_EVENT_SCROLL, .wheel = {.x = 0.0f, .y = notches}});
}

static void wheel(cf_ctx *ctx, float notches) {
    wheel_at(ctx, 10.0f, notches);
}

static void the_list_declares_only_the_rows_in_view(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_use_theme(ctx, cf_theme_default());

    frame_of(ctx);

    const uint32_t list = child_of(ctx, cf_frame_root(ctx), 0u);
    const uint32_t content = child_of(ctx, list, 0u);
    const uint32_t rows = child_count_of(ctx, content);

    CF_CHECK(rows == 6u, "a hundred-point window over twenty-point rows shows six rows");
    CF_NEAR(box_of(ctx, list).height, 100.0f);
    CF_NEAR(box_of(ctx, content).y, 0.0f);

    for (uint32_t i = 0u; i < rows; ++i) {
        CF_NEAR(box_of(ctx, child_of(ctx, content, i)).height, 20.0f);
    }

    cf_ctx_free(ctx);
}

static void the_wheel_turns_the_window_and_a_row_keeps_its_slot(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_use_theme(ctx, cf_theme_default());

    frame_of(ctx);

    const uint32_t list = child_of(ctx, cf_frame_root(ctx), 0u);
    const uint32_t content = child_of(ctx, list, 0u);
    uint32_t before[6];

    for (uint32_t i = 0u; i < 6u; ++i) {
        before[i] = child_of(ctx, content, i);
    }

    wheel(ctx, 2.0f);
    frame_of(ctx);

    CF_CHECK(child_count_of(ctx, content) == 6u, "the window stays six rows wide");
    CF_NEAR(box_of(ctx, content).y, 0.0f);

    for (uint32_t i = 0u; i < 4u; ++i) {
        CF_CHECK(child_of(ctx, content, i) == before[i + 2u],
                 "the rows that stayed kept the slots they held");
    }

    for (uint32_t i = 4u; i < 6u; ++i) {
        CF_CHECK(child_of(ctx, content, i) != CF_NO_LINK,
                 "the rows the wheel walked onto were declared");
    }

    cf_ctx_free(ctx);
}

static void the_window_clamps_at_the_list_s_end(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_use_theme(ctx, cf_theme_default());

    frame_of(ctx);

    const uint32_t list = child_of(ctx, cf_frame_root(ctx), 0u);

    wheel(ctx, 1000.0f);
    frame_of(ctx);

    const uint32_t content = child_of(ctx, list, 0u);
    const uint32_t last = child_of(ctx, content, 4u);

    CF_CHECK(child_count_of(ctx, content) == 5u,
             "at the end the window shows the rows that remain");
    CF_NEAR(box_of(ctx, content).y, 0.0f);
    CF_NEAR(box_of(ctx, last).y + box_of(ctx, last).height, 100.0f);

    cf_ctx_free(ctx);
}

/*
 * A list named longer than the old row-key buffer once interned every visible row
 * under the same truncated string, so the wheel landed a row on another row's box:
 * the six rows shared one identity and were told apart only by the order they were
 * declared in. A row carries no text at all now, whatever the list is called, so the
 * proof is the ordinary one - the rows the window still shows after a move are the
 * boxes they were.
 */
static void long_name_rows_keep_their_boxes_across_the_wheel(void) {
    static char long_name[200];

    for (size_t i = 0u; i + 1u < sizeof long_name; ++i) {
        long_name[i] = 'x';
    }
    long_name[sizeof long_name - 1u] = '\0';

    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_use_theme(ctx, cf_theme_default());

    frame_named(ctx, long_name);

    const uint32_t list = child_of(ctx, cf_frame_root(ctx), 0u);
    const uint32_t content = child_of(ctx, list, 0u);
    uint32_t before[6];

    CF_CHECK(child_count_of(ctx, content) == 6u, "the long name still shows six rows");

    for (uint32_t i = 0u; i < 6u; ++i) {
        before[i] = child_of(ctx, content, i);
    }

    wheel(ctx, 2.0f);
    frame_named(ctx, long_name);

    /* Rows two through five were in the window before it moved and are in it after: a row that
     * shares a key with its neighbours cannot make that claim, since its place is the only thing
     * holding it up. */
    for (uint32_t i = 0u; i < 4u; ++i) {
        CF_CHECK(child_of(ctx, content, i) == before[i + 2u],
                 "the rows the wheel carried kept the boxes they held");
    }

    cf_ctx_free(ctx);
}

/*
 * A row is one item of its list, and that is an identity a caller can ask about:
 * the list's name beside the row's index finds the box again from any frame, and the
 * box it finds is the one the window is showing at that place - moved up by whatever
 * the wheel carried past the top, not replaced by the row that happens to sit there.
 */
static void a_row_is_the_box_its_list_and_index_name(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_use_theme(ctx, cf_theme_default());

    frame_of(ctx);

    const cf_name list = cf_ctx_key(ctx, "rows");
    const uint32_t third = cf_slot_named(ctx, cf_item_key(list, 3u));

    CF_CHECK(third != CF_NO_LINK, "the row four down answers to its list and index");
    CF_NEAR(box_of(ctx, third).y, 60.0f);

    wheel(ctx, 1.0f);
    frame_of(ctx);

    const uint32_t still = cf_slot_named(ctx, cf_item_key(list, 3u));

    CF_CHECK(still == third, "the same row after the wheel is the same box");
    CF_NEAR(box_of(ctx, still).y, 40.0f);
    CF_NEAR(box_of(ctx, cf_slot_named(ctx, cf_item_key(list, 6u))).y, 100.0f);
    CF_CHECK(cf_slot_named(ctx, cf_item_key(list, 9u)) == CF_NO_LINK,
             "a row the window never reached is nobody's box");

    cf_ctx_free(ctx);
}

/*
 * Turning the wheel used to cost a name per row: every index the window reached was
 * interned and owned by the context until it was destroyed, so an hour with a long
 * list grew the interner one row at a time. A row's key is two numbers now, so the
 * bytes the interner holds do not move however far the window travels - and the
 * boxes it drops on the way are recycled rather than kept, so a window that shows
 * six rows never holds the fifty it has scrolled past.
 */
static void walking_the_whole_list_costs_no_new_names(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_use_theme(ctx, cf_theme_default());

    frame_of(ctx);

    const cf_name list = cf_ctx_key(ctx, "rows");
    const cf_mem_stats shown = cf_memory_of(ctx);
    /* The window is a hundred points tall and a row twenty, so six rows are all the
     * tree can ever be holding for this list plus the boxes wrapped around them. */
    const size_t window = cf_live_nodes(ctx);
    size_t peak = window;
    uint32_t reached = 0u;

    for (uint32_t notch = 0u; notch < 48u; ++notch) {
        wheel(ctx, 1.0f);
        frame_of(ctx);

        if (cf_live_nodes(ctx) > peak) {
            peak = cf_live_nodes(ctx);
        }

        if (cf_slot_named(ctx, cf_item_key(list, 44u)) != CF_NO_LINK) {
            reached++;
        }
    }

    const cf_mem_stats walked = cf_memory_of(ctx);

    CF_CHECK(reached > 0u, "the window travelled as far as the row forty-four down");
    CF_CHECK(walked.names == shown.names, "and fifty rows scrolled past interned nothing new");
    CF_CHECK(peak <= window + 1u,
             "and a row the window left behind was recycled rather than retained");
    CF_CHECK(cf_live_nodes(ctx) <= window,
             "and at the end of the list the tree holds fewer boxes than at the start");

    cf_ctx_free(ctx);
}

/*
 * A key reaches the whole tree rather than the parent under it, so two lists side by
 * side have to be told apart by the owner half of the pair: row one of the inbox is
 * not row one of the archive, and the wheel turned over one leaves the other alone.
 */
static void frame_of_two_lists(cf_ctx *ctx) {
    cf_frame_begin(ctx);

    /* Each list is rebuilt from its own door: the row array and the handler data a
     * cf_list handed out belong to the frame that declared them. */
    cf_node left = cf_list(ctx, "inbox", 100.0f, 20.0f, 50u, make_row, NULL);
    cf_node right = cf_list(ctx, "archive", 100.0f, 20.0f, 50u, make_row, NULL);
    left.style.width = CF_PX(100.0f);
    right.style.width = CF_PX(100.0f);

    const cf_node lists[] = {left, right};
    cf_node root = {.style = cf_style_default()};
    root.style.width = CF_PX(200.0f);
    root.style.height = CF_PX(100.0f);
    root.children = lists;
    root.child_count = 2u;

    cf_diff(ctx, &root);
    cf_frame_resolve(ctx);
    cf_frame_layout(ctx, (cf_available){.width = CF_PX(200.0f), .height = CF_PX(100.0f)},
                    (cf_point){.x = 0.0f, .y = 0.0f});
}

static void two_lists_number_their_rows_apart(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    frame_of_two_lists(ctx);

    const cf_name inbox = cf_ctx_key(ctx, "inbox");
    const cf_name archive = cf_ctx_key(ctx, "archive");

    const uint32_t first_left = cf_slot_named(ctx, cf_item_key(inbox, 0u));
    const uint32_t first_right = cf_slot_named(ctx, cf_item_key(archive, 0u));
    const uint32_t second_right = cf_slot_named(ctx, cf_item_key(archive, 1u));

    CF_CHECK(inbox != CF_NO_NAME && archive != CF_NO_NAME, "each list was given a name");
    CF_CHECK(first_left != CF_NO_LINK && first_right != CF_NO_LINK,
             "and each owns a box for its first row");
    CF_CHECK(first_left != first_right, "and one list's row one is not the other list's row one");
    CF_NEAR(box_of(ctx, first_left).x, 0.0f);
    CF_NEAR(box_of(ctx, first_right).x, 100.0f);
    CF_NEAR(box_of(ctx, second_right).y, 20.0f);

    /* The wheel over the right-hand column moves that list's rows and none of the
     * left's: an offset is held under the list's own name. */
    wheel_at(ctx, 150.0f, 1.0f);
    frame_of_two_lists(ctx);

    CF_NEAR(box_of(ctx, first_left).y, 0.0f);
    CF_NEAR(box_of(ctx, cf_slot_named(ctx, cf_item_key(inbox, 1u))).y, 20.0f);
    CF_CHECK(cf_slot_named(ctx, cf_item_key(archive, 0u)) == CF_NO_LINK,
             "the row the right-hand window left is nobody's box");
    CF_NEAR(box_of(ctx, second_right).y, 0.0f);
    CF_NEAR(box_of(ctx, cf_slot_named(ctx, cf_item_key(archive, 6u))).y, 100.0f);

    cf_ctx_free(ctx);
}

int main(void) {
    printf("widget list\n");

    CF_RUN(the_list_declares_only_the_rows_in_view);
    CF_RUN(the_wheel_turns_the_window_and_a_row_keeps_its_slot);
    CF_RUN(the_window_clamps_at_the_list_s_end);
    CF_RUN(long_name_rows_keep_their_boxes_across_the_wheel);
    CF_RUN(a_row_is_the_box_its_list_and_index_name);
    CF_RUN(walking_the_whole_list_costs_no_new_names);
    CF_RUN(two_lists_number_their_rows_apart);

    return CF_REPORT();
}
