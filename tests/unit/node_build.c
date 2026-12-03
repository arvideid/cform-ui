#include <string.h>

#include "cf/build.h"
#include "cform_test.h"

/*
 * The declaration sugar is the surface a build touches most, so these cases
 * ask what the sugar promises: the children it lists are counted and copied
 * where the diff still reads them, the direction it states reaches the layout,
 * and a refusal says which boundary refused instead of silently dropping the
 * declaration.
 */
static cf_ctx *context_of(size_t frame_bytes) {
    cf_ctx *ctx = cf_ctx_new((cf_ctx_config){.frame_bytes = frame_bytes});

    if (ctx == NULL) {
        CF_CHECK(false, "the context starts");
    }

    return ctx;
}

static cf_style filled(float width, float height) {
    cf_style box = cf_style_default();
    box.width = CF_PX(width);
    box.height = CF_PX(height);
    box.background = (cf_opt_color){.present = true, .value = CF_COLOR(1, 2, 3)};

    return box;
}

static cf_node leaf(void) {
    cf_node node = {0};
    node.style = filled(10.0f, 10.0f);

    return node;
}

static cf_command *command_at(const cf_command_list *list, uint32_t index) {
    if (list->count <= index) {
        return NULL;
    }

    return &list->commands[index];
}

/* A column of two rows' worth: the row's children sit side by side, the
 * column's stack, and the container boxes themselves paint nothing. */
static cf_node page_of(cf_ctx *ctx, void *user_data) {
    (void)user_data;
    return CF_COL(ctx, cf_style_default(), CF_ROW(ctx, cf_style_default(), leaf(), leaf()), leaf());
}

static void the_macros_count_children_and_state_direction(void) {
    cf_ctx *ctx = context_of(64u * 1024u);

    if (ctx == NULL) {
        return;
    }

    cf_command_list list = {0};
    cf_frame_run(ctx, page_of, NULL, (cf_size){100.0f, 100.0f}, 0.0f, &list);

    CF_CHECK(list.count == 3u, "three leaves fill, two containers paint nothing");
    CF_CHECK(command_at(&list, 0u) != NULL && command_at(&list, 0u)->rect.x == 0.0f &&
                 command_at(&list, 1u)->rect.x == 10.0f,
             "the row places its children along x");
    CF_CHECK(command_at(&list, 2u) != NULL && command_at(&list, 2u)->rect.y == 10.0f,
             "the column places its children along y");

    cf_ctx_free(ctx);
}

/* The array a build lists lives in the build's own frame; the diff reads it
 * after that frame is gone, so the copy is what the view is built from. */
static void the_children_are_copied_not_borrowed(void) {
    cf_ctx *ctx = context_of(64u * 1024u);

    if (ctx == NULL) {
        return;
    }

    cf_frame_begin(ctx);

    cf_node leaves[2] = {leaf(), leaf()};
    const cf_node page = cf_row(ctx, cf_style_default(), leaves, 2u);
    leaves[0].style.width = CF_PX(999.0f);

    const uint32_t root_slot = cf_diff(ctx, &page);
    cf_frame_layout(ctx, (cf_available){.width = CF_PX(100.0f), .height = CF_PX(100.0f)},
                    (cf_point){0.0f, 0.0f});

    const cf_tree *view = cf_frame_tree(ctx);

    CF_CHECK(view != NULL && root_slot != CF_NO_LINK, "the row was declared");

    if (view == NULL || root_slot == CF_NO_LINK) {
        cf_ctx_free(ctx);
        return;
    }

    const uint32_t row_span = view->child_start[root_slot + 1u] - view->child_start[root_slot];
    const uint32_t first = view->child_slots[view->child_start[root_slot]];
    const cf_rect *box = cf_frame_rect(ctx, first);

    CF_CHECK(row_span == 2u, "both children were declared");
    CF_CHECK(box != NULL && box->width == 10.0f,
             "the copied child kept the width it was declared with");

    cf_ctx_free(ctx);
}

static void a_container_without_a_context_declares_nothing(void) {
    const cf_node column = cf_col(NULL, filled(10.0f, 10.0f), NULL, 0u);

    CF_CHECK(column.children == NULL && column.child_count == 0u, "nothing was copied");
    CF_CHECK(!column.style.background.present, "the style did not arrive either");
}

static void children_named_without_an_array_are_dropped(void) {
    cf_ctx *ctx = context_of(64u * 1024u);

    if (ctx == NULL) {
        return;
    }

    cf_frame_begin(ctx);
    CF_CHECK(cf_error_message(ctx) == NULL, "a frame that refused nothing says nothing");

    const cf_node column = cf_col(ctx, cf_style_default(), NULL, 2u);

    CF_CHECK(column.child_count == 0u, "the children the count named are not there");
    CF_CHECK(cf_error_message(ctx) != NULL && strstr(cf_error_message(ctx), "children") != NULL,
             "the refusal names the children it dropped");

    cf_frame_begin(ctx);
    CF_CHECK(cf_error_message(ctx) == NULL, "the refusal belongs to the frame that made it");

    cf_ctx_free(ctx);
}

/* An arena no bigger than the context's own first request cannot hold a
 * child list: the box still carries its style, and the reason is on record. */
static void an_arena_without_room_drops_the_children(void) {
    cf_ctx *ctx = context_of(1024u);

    if (ctx == NULL) {
        return;
    }

    cf_frame_begin(ctx);
    (void)cf_frame_alloc(ctx, 1000u);

    const cf_node column = cf_col(ctx, filled(10.0f, 10.0f), (cf_node[]){leaf(), leaf()}, 2u);

    CF_CHECK(column.child_count == 0u, "the children the arena could not hold are dropped");
    CF_CHECK(column.style.width.value == 10.0f, "the box is still the box it was styled as");
    CF_CHECK(cf_error_message(ctx) != NULL && strstr(cf_error_message(ctx), "arena") != NULL,
             "the refusal names the arena that ran out");

    cf_ctx_free(ctx);
}

int main(void) {
    printf("node build\n");

    CF_RUN(the_macros_count_children_and_state_direction);
    CF_RUN(the_children_are_copied_not_borrowed);
    CF_RUN(a_container_without_a_context_declares_nothing);
    CF_RUN(children_named_without_an_array_are_dropped);
    CF_RUN(an_arena_without_room_drops_the_children);

    return CF_REPORT();
}
