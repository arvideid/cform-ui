#include "cf/node.h"

#include "cform_test.h"

/*
 * cf_frame_run is the pipeline the shell and the golden scenes play by hand:
 * these cases hand it a build and read the stream, the interval and the ask for
 * another frame that the whole pass leaves behind.
 */
static cf_ctx *context_of(void) {
    cf_ctx *ctx = cf_ctx_new((cf_ctx_config){.frame_bytes = 64u * 1024u});

    if (ctx == NULL) {
        CF_CHECK(false, "the context starts");
    }

    return ctx;
}

/* A leaf build: the answer is a value, so nothing here needs the arena. */
static cf_node one_box(cf_ctx *ctx, void *user_data) {
    (void)ctx;
    (void)user_data;

    cf_node root = {0};
    root.style = cf_style_default();
    root.style.width = CF_PX(40.0f);
    root.style.height = CF_PX(20.0f);
    root.style.background = (cf_opt_color){.present = true, .value = CF_COLOR(9, 9, 9)};

    return root;
}

static cf_node nothing(cf_ctx *ctx, void *user_data) {
    (void)ctx;
    (void)user_data;
    return (cf_node){0};
}

/* What one frame read of its own clock, so a case can state what the build was
 * handed rather than what it did with it. */
static float seconds_seen;

static cf_node ticking(cf_ctx *ctx, void *user_data) {
    (void)user_data;
    seconds_seen = cf_frame_seconds(ctx);
    cf_request_frame(ctx);

    return one_box(ctx, user_data);
}

/* What a build was shown beside its context. The pipeline's whole job with the
 * pointer is to hand it across: the page that reads its own state off the host's
 * struct is why the argument exists, and a run that kept a pointer of its own
 * would be a second owner of data it cannot see. */
static const void *handed_over;

static cf_node reaching(cf_ctx *ctx, void *user_data) {
    handed_over = user_data;

    return one_box(ctx, user_data);
}

static void the_build_is_handed_what_the_host_kept(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    int kept = 5;
    cf_command_list list = {0};
    handed_over = NULL;
    cf_frame_run(ctx, reaching, &kept, (cf_size){200.0f, 100.0f}, 0.0f, &list);

    CF_CHECK(handed_over == &kept, "the number the host kept is the one the build was shown");
    CF_CHECK(list.count == 1u, "and the page it declared was painted");

    /* The next frame states its own host: a run handed nothing shows nothing, so a
     * caller stepping the pipeline twice cannot read the first one's data through the
     * second one's page. */
    cf_frame_run(ctx, reaching, NULL, (cf_size){200.0f, 100.0f}, 0.0f, &list);
    CF_CHECK(handed_over == NULL, "a host that keeps nothing hands NULL, not the last pointer");
    CF_CHECK(list.count == 1u, "and the page still arrives without one");

    cf_ctx_free(ctx);
}

static void a_frame_runs_the_whole_pipeline_in_one_call(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_command_list list = {0};
    cf_frame_run(ctx, one_box, NULL, (cf_size){200.0f, 100.0f}, 0.0f, &list);

    CF_CHECK(cf_frame_tree(ctx) != NULL, "the diff built a view");
    CF_CHECK(list.count == 1u, "the box's fill is the whole stream");
    CF_CHECK(list.count == 1u && list.commands[0].kind == CF_COMMAND_FILL,
             "the stream opens with the fill");
    CF_CHECK(list.count == 1u && list.commands[0].rect.width == 40.0f &&
                 list.commands[0].rect.height == 20.0f,
             "the fill sits where layout placed the box");

    cf_ctx_free(ctx);
}

static void a_build_that_answers_nothing_paints_nothing(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_command_list list = {0};
    cf_frame_run(ctx, nothing, NULL, (cf_size){200.0f, 100.0f}, 0.0f, &list);

    CF_CHECK(list.count == 0u, "a page that states nothing paints nothing");
    CF_CHECK(cf_error_message(ctx) == NULL, "declaring nothing is not a refusal");

    cf_ctx_free(ctx);
}

static void a_run_without_a_build_or_a_list_is_a_no_op(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_command_list list = {0};
    cf_frame_run(ctx, NULL, NULL, (cf_size){200.0f, 100.0f}, 0.0f, &list);
    CF_CHECK(list.count == 0u && cf_frame_tree(ctx) == NULL, "no build declares nothing");

    cf_frame_run(NULL, one_box, NULL, (cf_size){200.0f, 100.0f}, 0.0f, &list);
    cf_frame_run(ctx, one_box, NULL, (cf_size){200.0f, 100.0f}, 0.0f, NULL);
    CF_CHECK(list.count == 0u && cf_frame_tree(ctx) == NULL, "the guards sit idle");

    cf_ctx_free(ctx);
}

static void a_frame_carries_its_seconds_and_may_ask_for_another(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_command_list list = {0};
    seconds_seen = -1.0f;
    cf_frame_run(ctx, ticking, NULL, (cf_size){200.0f, 100.0f}, 0.25f, &list);

    CF_NEAR(seconds_seen, 0.25f);
    CF_CHECK(cf_frame_requested(ctx), "the ask outlives the build that made it");

    /* The ask is one frame's answer rather than a switch a build leaves on: the
     * next begin clears it, so a page that stops moving stops being drawn for. */
    cf_frame_run(ctx, one_box, NULL, (cf_size){200.0f, 100.0f}, 0.0f, &list);
    CF_CHECK(!cf_frame_requested(ctx), "a build that never asked leaves no ask standing");
    CF_CHECK(cf_frame_seconds(ctx) == 0.0f, "a frame handed no interval covers none");

    CF_CHECK(cf_frame_seconds(NULL) == 0.0f, "no context covers no interval");
    CF_CHECK(!cf_frame_requested(NULL), "no context asked for nothing");

    cf_ctx_free(ctx);
}

/* The other ask a build makes is not one frame's business: wanting out does not
 * wear off, so a host that reads the answer when it feels like it cannot miss the
 * frame that asked. */
static cf_node leaving(cf_ctx *ctx, void *user_data) {
    (void)user_data;
    cf_request_quit(ctx);

    return one_box(ctx, user_data);
}

static void an_ask_to_leave_stands_across_the_frames_after_it(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_command_list list = {0};
    CF_CHECK(!cf_quit_requested(ctx), "a context that never asked has asked for nothing");

    cf_frame_run(ctx, leaving, NULL, (cf_size){200.0f, 100.0f}, 0.0f, &list);
    CF_CHECK(cf_quit_requested(ctx), "the ask is readable once the frame is run");
    CF_CHECK(list.count == 1u, "and the frame that asked still painted its page");

    cf_frame_run(ctx, one_box, NULL, (cf_size){200.0f, 100.0f}, 0.0f, &list);
    CF_CHECK(cf_quit_requested(ctx), "a later frame did not wipe the ask out");

    CF_CHECK(!cf_quit_requested(NULL), "no context asked for nothing");

    cf_ctx_free(ctx);
}

/* cf_frame_run replaces the stream rather than adding to it: one list handed
 * to two identical frames must answer with a single fill each time, and an
 * empty frame after a full one must leave nothing standing. bench_memory
 * reuses a list this way, so the run owns the reset the old code skipped. */
static void a_reused_list_is_replaced_not_appended(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_command_list list = {0};
    cf_frame_run(ctx, one_box, NULL, (cf_size){200.0f, 100.0f}, 0.0f, &list);
    CF_CHECK(list.count == 1u, "the first run paints one fill");

    cf_frame_run(ctx, one_box, NULL, (cf_size){200.0f, 100.0f}, 0.0f, &list);
    CF_CHECK(list.count == 1u, "the second run on the same list still paints one fill");

    cf_frame_run(ctx, nothing, NULL, (cf_size){200.0f, 100.0f}, 0.0f, &list);
    CF_CHECK(list.count == 0u, "a run that paints nothing empties the reused list");

    cf_ctx_free(ctx);
}

/*
 * The store's extent is the historical peak, so a shrunk declaration leaves
 * slots behind that no claim fills. The view arrays cover the whole extent,
 * and measure_cache_init reads every style row it holds; a stale byte there
 * would show as a random width or an unexpected clip. Zeroing the rows at
 * tree_rebuild is what keeps a shrunk tree laying out like one that never
 * grew. */
#define SHRINK_LEAVES 12u

static uint32_t leaves_wanted;

static cf_node leaves_build(cf_ctx *ctx, void *user_data) {
    (void)ctx;
    (void)user_data;

    static cf_node leaves[SHRINK_LEAVES];
    static cf_style leaf_styles[SHRINK_LEAVES];

    for (uint32_t i = 0u; i < leaves_wanted; ++i) {
        leaf_styles[i] = cf_style_default();
        leaf_styles[i].width = CF_PX(10.0f);
        leaf_styles[i].height = CF_PX(10.0f);
        leaf_styles[i].background = (cf_opt_color){.present = true, .value = CF_COLOR(1, 1, 1)};
        leaves[i] = (cf_node){.style = leaf_styles[i]};
    }

    cf_node root = {0};
    root.style = cf_style_default();
    root.style.width = CF_PX(200.0f);
    root.style.height = CF_PX(200.0f);
    root.style.background = (cf_opt_color){.present = true, .value = CF_COLOR(9, 9, 9)};
    root.children = leaves;
    root.child_count = leaves_wanted;

    return root;
}

static void a_shrunk_declaration_zeroes_the_view_rows_it_leaves_behind(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    leaves_wanted = SHRINK_LEAVES;
    cf_command_list big_list = {0};
    cf_frame_run(ctx, leaves_build, NULL, (cf_size){200.0f, 200.0f}, 0.0f, &big_list);

    /* The big frame's view row count is the store's extent: a view runs to the last slot the
     * store has handed out, live or not, which is what makes it the number to watch shrink. */
    const cf_tree *grown = cf_frame_tree(ctx);
    const uint32_t peak = grown != NULL ? grown->node_count : 0u;

    leaves_wanted = 2u;
    cf_command_list small_list = {0};
    cf_frame_run(ctx, leaves_build, NULL, (cf_size){200.0f, 200.0f}, 0.0f, &small_list);

    const cf_tree *view = cf_frame_tree(ctx);

    CF_CHECK(peak > 2u, "the big tree pushed the store past the small one");
    CF_CHECK(view != NULL, "the frame answers with a view");
    CF_CHECK(view->node_count == peak, "the view covers the store, not just the live slots");

    /* Walk preorder from the root to name the live slots; every slot outside
     * the walk is one the current claim did not fill. */
    bool live[SHRINK_LEAVES + 2u] = {0};
    uint32_t live_count = 0u;

    for (uint32_t edge = 0u; edge < view->child_start[view->node_count]; ++edge) {
        const uint32_t child = view->child_slots[edge];
        CF_CHECK(child < view->node_count, "a child edge stays inside the view");

        if (!live[child]) {
            live[child] = true;
            ++live_count;
        }
    }

    if (!live[cf_frame_root(ctx)]) {
        live[cf_frame_root(ctx)] = true;
        ++live_count;
    }

    CF_CHECK(live_count == cf_live_nodes(ctx), "the CSR walk visits exactly the live slots");

    /* Every unclaimed row must read as a documented start, not as what the
     * big tree left behind. A zeroed length is CF_LENGTH_AUTO, and the two
     * callbacks become NULL; that is what keeps measure_cache_init safe. */
    for (uint32_t slot = 0u; slot < view->node_count; ++slot) {
        if (live[slot]) {
            continue;
        }

        CF_CHECK(view->styles[slot].width.kind == CF_LENGTH_AUTO &&
                     view->styles[slot].height.kind == CF_LENGTH_AUTO,
                 "a retired style row reads as AUTO lengths");
        CF_CHECK(view->measures[slot] == NULL, "a retired measure callback is NULL");
        CF_CHECK(view->measure_data[slot] == NULL, "a retired measure datum is NULL");
    }

    /* Layout of the small tree after the big one must match the small tree
     * run alone: the holes the shrunk claim leaves behind must not shift
     * anything the walk from the root actually reads. */
    cf_ctx *fresh = context_of();

    if (fresh == NULL) {
        cf_ctx_free(ctx);
        return;
    }

    leaves_wanted = 2u;
    cf_command_list fresh_list = {0};
    cf_frame_run(fresh, leaves_build, NULL, (cf_size){200.0f, 200.0f}, 0.0f, &fresh_list);

    CF_CHECK(small_list.count == fresh_list.count, "a shrunk view paints the same stream");

    for (uint32_t i = 0u; i < small_list.count && i < fresh_list.count; ++i) {
        CF_CHECK(small_list.commands[i].kind == fresh_list.commands[i].kind &&
                     small_list.commands[i].rect.x == fresh_list.commands[i].rect.x &&
                     small_list.commands[i].rect.y == fresh_list.commands[i].rect.y &&
                     small_list.commands[i].rect.width == fresh_list.commands[i].rect.width &&
                     small_list.commands[i].rect.height == fresh_list.commands[i].rect.height,
                 "one command matches the fresh-run answer");
    }

    leaves_wanted = 0u;
    cf_ctx_free(ctx);
    cf_ctx_free(fresh);
}

/* The seconds clamp: a host handing a negative interval or a NaN from an
 * uninitialized clock must not propagate garbage into cf_frame_seconds. */
static void a_negative_or_nan_interval_clamps_to_zero(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_command_list list = {0};
    cf_frame_run(ctx, ticking, NULL, (cf_size){200.0f, 100.0f}, -1.0f, &list);
    CF_NEAR(seconds_seen, 0.0f);

    /* IEEE-754 NaN: !(NaN >= 0.0f) is true, so the clamp catches it. The divide is
     * written with a volatile operand rather than as literals because MSVC refuses
     * a constant division by zero outright; the answer it leaves at run time is the
     * quiet NaN either way. */
    volatile float zero = 0.0f;
    const float nan = zero / zero;
    cf_frame_run(ctx, ticking, NULL, (cf_size){200.0f, 100.0f}, nan, &list);
    CF_NEAR(seconds_seen, 0.0f);

    cf_ctx_free(ctx);
}

/*
 * The deadline a build states is the shell's to spend and nobody else's, so what this tier can hold
 * it to are the two rules the shell stands on: the shortest ask made in a frame is the one handed
 * over, and an ask that names no length to wait names nothing at all.
 */
static float asked_first;
static float asked_second;

static cf_node two_clocks(cf_ctx *ctx, void *user_data) {
    (void)user_data;
    cf_request_frame_after(ctx, asked_first);
    cf_request_frame_after(ctx, asked_second);

    return one_box(ctx, NULL);
}

static void a_deadline_ask_keeps_the_shortest_and_refuses_the_rest(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_command_list list = {0};
    asked_first = 0.6f;
    asked_second = 0.2f;
    cf_frame_run(ctx, two_clocks, NULL, (cf_size){200.0f, 100.0f}, 0.05f, &list);
    cf_opt_seconds shortest = cf_frame_deadline(ctx);
    CF_CHECK(shortest.present, "a frame that asked is a frame with a deadline");
    CF_NEAR(shortest.value, 0.2f);

    /* The order the asks come in is not the rule, so the pair is run the other way
     * round: a page that ticks twice a second is not held out to the slower clock. */
    asked_first = 0.2f;
    asked_second = 0.6f;
    cf_frame_run(ctx, two_clocks, NULL, (cf_size){200.0f, 100.0f}, 0.05f, &list);
    CF_NEAR(cf_frame_deadline(ctx).value, 0.2f);

    volatile float zero = 0.0f;
    const float nan = zero / zero;

    asked_first = 0.0f;
    asked_second = -1.0f;
    cf_frame_run(ctx, two_clocks, NULL, (cf_size){200.0f, 100.0f}, 0.05f, &list);
    CF_CHECK(!cf_frame_deadline(ctx).present,
             "a length of nothing and a length behind it ask for no wait");

    /* The NaN is the case the guard is written for: a comparison the other way round
     * would let it through and hand a shell a deadline it cannot sit out. */
    asked_first = nan;
    asked_second = 0.0f;
    cf_frame_run(ctx, two_clocks, NULL, (cf_size){200.0f, 100.0f}, 0.05f, &list);
    CF_CHECK(!cf_frame_deadline(ctx).present, "a number that is not a number sets no deadline");

    /* And the deadline is one frame's answer, the way the frame ask is: a build that
     * states none leaves none standing for a shell to wake for twice. */
    asked_first = 0.0f;
    asked_second = 0.0f;
    cf_frame_run(ctx, two_clocks, NULL, (cf_size){200.0f, 100.0f}, 0.05f, &list);
    CF_CHECK(!cf_frame_deadline(ctx).present, "the frame after an ask holds no deadline");

    CF_CHECK(!cf_frame_deadline(NULL).present, "no context asked to be waited on");
    cf_request_frame_after(NULL, 1.0f);

    cf_ctx_free(ctx);
}

/*
 * A `display: none` box and its whole subtree leave the paint stream: only the
 * container and the one child that stayed visible come back as fills.
 */
static cf_node hidden_page(cf_ctx *ctx, void *user_data) {
    (void)ctx;
    (void)user_data;

    static cf_node deep_child;
    static cf_node hidden_child;
    static cf_node visible_child;
    static cf_node kids[2];

    cf_style fill = cf_style_default();
    fill.width = CF_PX(50.0f);
    fill.height = CF_PX(50.0f);
    fill.background = (cf_opt_color){.present = true, .value = CF_COLOR(3, 3, 3)};

    deep_child = (cf_node){.style = fill};

    hidden_child = (cf_node){.style = fill};
    hidden_child.style.display = CF_DISPLAY_NONE;
    hidden_child.children = &deep_child;
    hidden_child.child_count = 1u;

    visible_child = (cf_node){.style = fill};

    kids[0] = hidden_child;
    kids[1] = visible_child;

    cf_node root = {0};
    root.style = cf_style_default();
    root.style.width = CF_PX(200.0f);
    root.style.height = CF_PX(200.0f);
    root.style.background = (cf_opt_color){.present = true, .value = CF_COLOR(9, 9, 9)};
    root.children = kids;
    root.child_count = 2u;

    return root;
}

static void a_hidden_subtree_paints_nothing(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_command_list list = {0};
    cf_frame_run(ctx, hidden_page, NULL, (cf_size){200.0f, 200.0f}, 0.0f, &list);

    CF_CHECK(list.count == 2u, "the hidden box and its filled child paint no fills");

    for (uint32_t i = 0u; i < list.count; ++i) {
        CF_CHECK(list.commands[i].kind == CF_COMMAND_FILL, "the stream is only fills");
    }

    cf_ctx_free(ctx);
}

/*
 * A scratch too small to complete a wide layout: cf_frame_layout refuses the
 * whole pass once cf_layout reports an exhausted arena. The frame is turned
 * away with a message, no commands are emitted (cf_paint sees a NULL rect
 * array), and hit-testing refuses every point. The next frame begins with a
 * fresh arena cursor and a cleared refusal, so a page small enough for the
 * scratch works again.
 */
#define REFUSAL_LEAVES 32u

static cf_node wide_page(cf_ctx *ctx, void *user_data) {
    (void)ctx;
    (void)user_data;

    static cf_node leaves[REFUSAL_LEAVES];
    static cf_node kids[REFUSAL_LEAVES];

    cf_style leaf = cf_style_default();
    leaf.width = CF_PX(20.0f);
    leaf.height = CF_PX(20.0f);
    leaf.background = (cf_opt_color){.present = true, .value = CF_COLOR(4, 4, 4)};

    for (uint32_t i = 0u; i < REFUSAL_LEAVES; ++i) {
        leaves[i] = (cf_node){.style = leaf};
        kids[i] = leaves[i];
    }

    cf_node root = {0};
    root.style = cf_style_default();
    root.style.width = CF_PX(2000.0f);
    root.style.height = CF_PX(2000.0f);
    root.style.background = (cf_opt_color){.present = true, .value = CF_COLOR(9, 9, 9)};
    root.children = kids;
    root.child_count = REFUSAL_LEAVES;

    return root;
}

static void a_scratch_that_refuses_a_wide_layout_paints_no_stale_box(void) {
    cf_ctx *ctx = cf_ctx_new((cf_ctx_config){.frame_bytes = 16u * 1024u});

    /* Enough room for the walk, the retained view arrays and the layout
     * rects of a 33-node tree, but not enough for cf_layout's measure cache
     * and flex item tables on top of them. cf_layout bails below the
     * container, the exhausted flag trips, and cf_frame_layout refuses the
     * whole pass. */
    if (ctx == NULL) {
        CF_CHECK(false, "the frame starts");
        return;
    }

    cf_command_list list = {0};
    cf_frame_run(ctx, wide_page, NULL, (cf_size){100.0f, 100.0f}, 0.0f, &list);

    CF_CHECK(cf_error_message(ctx) != NULL, "the refusal names itself");
    CF_CHECK(list.count == 0u, "a refused frame emits no commands");
    CF_CHECK(cf_frame_rect(ctx, cf_frame_root(ctx)) == NULL,
             "a frame that refused its layout hands out no box for its root");
    CF_CHECK(cf_frame_rect(ctx, REFUSAL_LEAVES - 1u) == NULL,
             "and none for a slot the view declares but never laid");
    CF_CHECK(cf_id_is_none(cf_hit_test(ctx, (cf_point){10.0f, 10.0f})),
             "a refused view answers no point");

    /* The context outlives the refusal: a fresh one that has enough scratch
     * paints every leaf, showing the arena's peak cost tracks the request
     * rather than the earlier verdict. */
    cf_ctx *plenty = context_of();

    if (plenty == NULL) {
        cf_ctx_free(ctx);
        return;
    }

    cf_command_list plenty_list = {0};
    cf_frame_run(plenty, wide_page, NULL, (cf_size){2000.0f, 2000.0f}, 0.0f, &plenty_list);

    CF_CHECK(cf_error_message(plenty) == NULL, "a scratch that fits completes the pass");
    CF_CHECK(plenty_list.count == REFUSAL_LEAVES + 1u,
             "the container and every leaf reach the stream");

    cf_ctx_free(plenty);
    cf_ctx_free(ctx);
}

/*
 * A reader's text size is a preference the host owns rather than a style the page re-declares: the
 * diff borrows measure_data and never reads the bytes behind it, so a swapped face is invisible to
 * every dirty bit in the frame. The pipeline has to follow it anyway, because a page that grew its
 * letters and kept its boxes is a page that clips them.
 */
static cf_text_metrics small_metrics(void *font) {
    (void)font;
    return (cf_text_metrics){.line_height = 20.0f};
}

static float small_advance(void *font, uint32_t codepoint, uint32_t previous) {
    (void)font;
    (void)codepoint;
    (void)previous;
    return 10.0f;
}

static bool any_glyph(void *font, uint32_t codepoint) {
    (void)font;
    (void)codepoint;
    return true;
}

static cf_text_metrics large_metrics(void *font) {
    (void)font;
    return (cf_text_metrics){.line_height = 32.0f};
}

static float large_advance(void *font, uint32_t codepoint, uint32_t previous) {
    (void)font;
    (void)codepoint;
    (void)previous;
    return 16.0f;
}

static const cf_text_ops small_ops = {
    .metrics = small_metrics, .advance = small_advance, .has_glyph = any_glyph};
static const cf_text_ops large_ops = {
    .metrics = large_metrics, .advance = large_advance, .has_glyph = any_glyph};

typedef struct face_host {
    cf_font faces[2];
    cf_text_stack stack;
} face_host;

/* One word, one line, no ellipsis: the box it needs is the box the face measures. */
static cf_node sized_word(cf_ctx *ctx, void *user_data) {
    face_host *const host = user_data;
    cf_node node = {.style = cf_style_default()};
    cf_text_content *content = cf_frame_alloc(ctx, sizeof *content);

    if (content == NULL) {
        return node;
    }

    *content = (cf_text_content){
        .stack = host->stack,
        .text = cf_string_of("abcd"),
        .max_lines = (cf_opt_u32){.present = true, .value = 1u},
    };
    node.measure = cf_text_measure;
    node.measure_data = content;
    node.style.color = (cf_opt_color){.present = true, .value = CF_COLOR(9, 9, 9)};

    return node;
}

static void a_face_the_host_swapped_reaches_the_frame_that_follows(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    face_host host = {0};
    host.faces[0] = (cf_font){.handle = NULL, .ops = &small_ops};
    host.faces[1] = (cf_font){.handle = NULL, .ops = &large_ops};
    host.stack = (cf_text_stack){.fonts = &host.faces[0], .count = 1u};

    cf_command_list small_list = {0};
    cf_frame_run(ctx, sized_word, &host, (cf_size){200.0f, 100.0f}, 0.0f, &small_list);

    const cf_rect *small = cf_frame_rect(ctx, cf_frame_root(ctx));

    CF_CHECK(small != NULL, "the word's box is there to read");
    CF_NEAR(small->width, 40.0f); /* four letters at the small face's ten */
    CF_NEAR(small->height, 20.0f);
    CF_CHECK(small_list.count == 1u && small_list.commands[0].kind == CF_COMMAND_TEXT,
             "and it reaches the stream as one line of text");
    CF_CHECK(small_list.commands[0].font.ops == &small_ops,
             "drawn with the face whose advance placed the letters");

    /* The reader asks for bigger letters. Nothing about the declaration changes: the same measure
     * slot, the same style, the same bytes, and a signature the diff cannot see through. */
    host.stack = (cf_text_stack){.fonts = &host.faces[1], .count = 1u};

    cf_command_list large_list = {0};
    cf_frame_run(ctx, sized_word, &host, (cf_size){200.0f, 100.0f}, 0.0f, &large_list);

    const cf_rect *grown = cf_frame_rect(ctx, cf_frame_root(ctx));

    CF_NEAR(grown->width, 64.0f);
    CF_NEAR(grown->height, 32.0f);
    CF_NEAR(large_list.commands[0].rect.width, 64.0f);
    CF_CHECK(large_list.commands[0].font.ops == &large_ops,
             "the command carries the face the line was measured with, not the one it opened on");

    /* And the preference is a route rather than a door that only opens one way. */
    host.stack = (cf_text_stack){.fonts = &host.faces[0], .count = 1u};

    cf_command_list back_list = {0};
    cf_frame_run(ctx, sized_word, &host, (cf_size){200.0f, 100.0f}, 0.0f, &back_list);

    CF_NEAR(cf_frame_rect(ctx, cf_frame_root(ctx))->width, 40.0f);
    CF_NEAR(back_list.commands[0].rect.width, 40.0f);

    cf_ctx_free(ctx);
}

int main(void) {
    printf("node frame run\n");
    CF_RUN(a_frame_runs_the_whole_pipeline_in_one_call);
    CF_RUN(a_build_that_answers_nothing_paints_nothing);
    CF_RUN(a_run_without_a_build_or_a_list_is_a_no_op);
    CF_RUN(a_frame_carries_its_seconds_and_may_ask_for_another);
    CF_RUN(the_build_is_handed_what_the_host_kept);
    CF_RUN(an_ask_to_leave_stands_across_the_frames_after_it);
    CF_RUN(a_reused_list_is_replaced_not_appended);
    CF_RUN(a_shrunk_declaration_zeroes_the_view_rows_it_leaves_behind);
    CF_RUN(a_negative_or_nan_interval_clamps_to_zero);
    CF_RUN(a_deadline_ask_keeps_the_shortest_and_refuses_the_rest);
    CF_RUN(a_hidden_subtree_paints_nothing);
    CF_RUN(a_scratch_that_refuses_a_wide_layout_paints_no_stale_box);
    CF_RUN(a_face_the_host_swapped_reaches_the_frame_that_follows);

    return CF_REPORT();
}
