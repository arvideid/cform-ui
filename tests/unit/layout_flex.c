#include "cf/layout.h"
#include "cform_test.h"

#define MAX_NODES 16u
#define MAX_CHILDREN 4u

typedef struct fixture {
    cf_style styles[MAX_NODES];
    cf_measure_fn measures[MAX_NODES];
    void *measure_data[MAX_NODES];
    uint32_t children[MAX_NODES][MAX_CHILDREN];
    uint32_t child_counts[MAX_NODES];
    uint32_t child_start[MAX_NODES + 1u];
    uint32_t child_slots[MAX_NODES * MAX_CHILDREN];
    cf_rect rects[MAX_NODES];
    uint32_t node_count;
} fixture;

static cf_arena scratch;

/*
 * A text or image node the engine cannot look inside. The two intrinsic sizes
 * are answered separately so a shrink can be bounded by the narrowest the
 * content can be packed into rather than by its natural width.
 */
typedef struct foreign_content {
    cf_size min_content;
    cf_size max_content;
} foreign_content;

static cf_size measure_foreign(void *user_data, cf_available available, cf_intrinsic kind) {
    (void)available;
    const foreign_content *content = user_data;

    return kind == CF_INTRINSIC_MIN_CONTENT ? content->min_content : content->max_content;
}

static uint32_t add_node(fixture *f, cf_style style) {
    const uint32_t slot = f->node_count;
    f->styles[slot] = style;
    f->node_count++;
    return slot;
}

static uint32_t append(fixture *f, uint32_t parent, cf_style style) {
    const uint32_t slot = add_node(f, style);
    f->children[parent][f->child_counts[parent]++] = slot;
    return slot;
}

static uint32_t begin(fixture *f, cf_style root_style) {
    *f = (fixture){0};
    return add_node(f, root_style);
}

/* The usual case: a container whose own box is settled by its caller. */
static uint32_t begin_box(fixture *f, float width, float height) {
    cf_style root = cf_style_default();
    root.width = CF_PX(width);
    root.height = CF_PX(height);
    return begin(f, root);
}

/* The child_start range for a node is written when its children are flattened,
 * so a hand-built tree needs no particular slot order. */
static cf_tree tree_of(fixture *f) {
    uint32_t edge = 0u;
    for (uint32_t slot = 0u; slot < f->node_count; ++slot) {
        f->child_start[slot] = edge;
        for (uint32_t i = 0u; i < f->child_counts[slot]; ++i) {
            f->child_slots[edge++] = f->children[slot][i];
        }
    }
    f->child_start[f->node_count] = edge;

    return (cf_tree){
        .styles = f->styles,
        .measures = f->measures,
        .measure_data = f->measure_data,
        .child_start = f->child_start,
        .child_slots = f->child_slots,
        .node_count = f->node_count,
    };
}

static void arrange_with(cf_arena *arena, fixture *f, cf_available available) {
    const cf_tree tree = tree_of(f);
    cf_layout(arena, &tree, 0u, available, (cf_point){0.0f, 0.0f}, f->rects);
}

static void arrange_in(fixture *f, float width, float height) {
    arrange_with(&scratch, f, (cf_available){.width = CF_PX(width), .height = CF_PX(height)});
}

static cf_style fixed_box(float width, float height) {
    cf_style style = cf_style_default();
    style.width = CF_PX(width);
    style.height = CF_PX(height);
    return style;
}

static void free_space_splits_between_items_by_their_grow_factors(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 300.0f, 100.0f);

    for (uint32_t grow = 1u; grow <= 3u; ++grow) {
        cf_style child = cf_style_default();
        child.width = CF_PX(0.0f);
        child.flex_grow = (float)grow;
        append(&f, root, child);
    }
    arrange_in(&f, 300.0f, 100.0f);

    CF_NEAR(f.rects[1].width, 50.0f);
    CF_NEAR(f.rects[2].width, 100.0f);
    CF_NEAR(f.rects[3].width, 150.0f);
    CF_NEAR(f.rects[1].x, 0.0f);
    CF_NEAR(f.rects[2].x, 50.0f);
    CF_NEAR(f.rects[3].x, 150.0f);
    /* The cross axis is stretched, so a row fills the height it was offered. */
    CF_NEAR(f.rects[1].height, 100.0f);
}

static void items_shrink_by_their_weighted_base_sizes(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 200.0f, 100.0f);

    for (int32_t i = 0; i < 3; ++i) {
        append(&f, root, fixed_box(100.0f, 0.0f));
    }
    arrange_in(&f, 200.0f, 100.0f);

    const float share = 200.0f / 3.0f;
    for (uint32_t i = 1u; i <= 3u; ++i) {
        CF_NEAR(f.rects[i].width, share);
        CF_NEAR(f.rects[i].x, share * (float)(i - 1u));
    }
}

static void a_floored_item_hands_the_space_it_cannot_give_back(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 300.0f, 100.0f);

    cf_style grower = cf_style_default();
    grower.width = CF_PX(0.0f);
    grower.flex_grow = 1.0f;
    const uint32_t wide = append(&f, root, grower);

    grower.max_width = CF_PX(40.0f);
    const uint32_t capped = append(&f, root, grower);

    arrange_in(&f, 300.0f, 100.0f);

    /* The capped item freezes at 40 and the second round hands the 260 the
     * first round had split evenly to the item that can still take it. */
    CF_NEAR(f.rects[wide].width, 260.0f);
    CF_NEAR(f.rects[capped].width, 40.0f);
    CF_NEAR(f.rects[capped].x, 260.0f);
}

static void an_item_clamped_up_by_its_minimum_gives_its_growth_to_the_rest(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 200.0f, 100.0f);

    cf_style child = cf_style_default();
    child.width = CF_PX(30.0f);
    child.min_width = CF_PX(120.0f);
    child.flex_grow = 1.0f;
    const uint32_t raised = append(&f, root, child);

    child.width = CF_PX(20.0f);
    child.min_width = CF_PX(40.0f);
    child.flex_grow = 4.0f;
    const uint32_t flexing = append(&f, root, child);

    arrange_in(&f, 200.0f, 100.0f);

    /* A round books the 30 and 20 the items based on, not the 120 and 40 their
     * minima impose: the first round breaks the first item's floor, freezes it
     * there and the restart hands the rest of the line the room left over. */
    CF_NEAR(f.rects[raised].width, 120.0f);
    CF_NEAR(f.rects[flexing].width, 80.0f);
    CF_NEAR(f.rects[flexing].x, 120.0f);
}

static void grow_factors_below_one_leave_their_space_undistributed(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 100.0f, 50.0f);

    for (uint32_t i = 0u; i < 2u; ++i) {
        cf_style child = cf_style_default();
        child.width = CF_PX(0.0f);
        child.flex_grow = 0.2f;
        append(&f, root, child);
    }
    arrange_in(&f, 100.0f, 50.0f);

    /* Each item takes its 20% of the 100 pixels and the line stops there,
     * rather than normalising the two factors until the box is full. */
    CF_NEAR(f.rects[1].width, 20.0f);
    CF_NEAR(f.rects[2].width, 20.0f);
    CF_NEAR(f.rects[2].x, 20.0f);
}

static void the_automatic_minimum_size_stops_a_shrink_at_the_content(void) {
    foreign_content text = {
        .min_content = {.width = 40.0f, .height = 20.0f},
        .max_content = {.width = 100.0f, .height = 20.0f},
    };

    fixture f;
    const uint32_t root = begin_box(&f, 60.0f, 100.0f);

    for (uint32_t i = 1u; i <= 2u; ++i) {
        append(&f, root, cf_style_default());
        f.measures[i] = measure_foreign;
        f.measure_data[i] = &text;
    }
    arrange_in(&f, 60.0f, 100.0f);

    /* Each item would give 30 of its 100 base pixels, but min-width:auto
     * floors it at the 40 its content needs, so the line overflows by design. */
    CF_NEAR(f.rects[1].width, 40.0f);
    CF_NEAR(f.rects[2].width, 40.0f);
    CF_NEAR(f.rects[2].x, 40.0f);
}

static void a_column_stacks_its_items_vertically(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 100.0f, 300.0f);
    f.styles[root].direction = CF_DIRECTION_COLUMN;

    for (int32_t i = 0; i < 2; ++i) {
        cf_style child = cf_style_default();
        child.height = CF_PX(50.0f);
        child.flex_grow = 1.0f;
        append(&f, root, child);
    }
    arrange_in(&f, 100.0f, 300.0f);

    CF_NEAR(f.rects[1].x, 0.0f);
    CF_NEAR(f.rects[1].y, 0.0f);
    CF_NEAR(f.rects[1].width, 100.0f);
    CF_NEAR(f.rects[1].height, 150.0f);
    CF_NEAR(f.rects[2].y, 150.0f);
    CF_NEAR(f.rects[2].height, 150.0f);
}

static void wrap_breaks_between_items_at_the_container_edge(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 100.0f, 200.0f);
    f.styles[root].wrap = CF_WRAP;
    f.styles[root].align_content = CF_ALIGN_CONTENT_START;

    for (int32_t i = 0; i < 3; ++i) {
        append(&f, root, fixed_box(60.0f, 50.0f));
    }
    arrange_in(&f, 100.0f, 200.0f);

    /* A line never breaks inside an item, so 60 + 60 does not fit and each
     * item lands on a line of its own, stacked at the cross start. */
    CF_NEAR(f.rects[1].y, 0.0f);
    CF_NEAR(f.rects[2].y, 50.0f);
    CF_NEAR(f.rects[3].y, 100.0f);
    CF_NEAR(f.rects[3].x, 0.0f);
    CF_NEAR(f.rects[3].width, 60.0f);

    f.styles[root].wrap = CF_WRAP_REVERSE;
    arrange_in(&f, 100.0f, 200.0f);

    /* wrap-reverse breaks the same lines and stacks them from the cross end,
     * so the first item lands at the bottom of the box. */
    CF_NEAR(f.rects[1].y, 150.0f);
    CF_NEAR(f.rects[2].y, 100.0f);
    CF_NEAR(f.rects[3].y, 50.0f);
}

static void justify_content_distributes_the_leftover_main_space(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 300.0f, 100.0f);

    append(&f, root, fixed_box(100.0f, 0.0f));
    append(&f, root, fixed_box(100.0f, 0.0f));

    f.styles[root].justify_content = CF_JUSTIFY_CENTER;
    arrange_in(&f, 300.0f, 100.0f);
    CF_NEAR(f.rects[1].x, 50.0f);
    CF_NEAR(f.rects[2].x, 150.0f);

    f.styles[root].justify_content = CF_JUSTIFY_SPACE_BETWEEN;
    arrange_in(&f, 300.0f, 100.0f);
    CF_NEAR(f.rects[1].x, 0.0f);
    CF_NEAR(f.rects[2].x, 200.0f);
}

static void an_auto_margin_claims_the_space_before_justify_content_does(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 300.0f, 100.0f);

    append(&f, root, fixed_box(100.0f, 0.0f));

    cf_style pushed = fixed_box(100.0f, 0.0f);
    pushed.margin.left = CF_AUTO;
    append(&f, root, pushed);

    f.styles[root].justify_content = CF_JUSTIFY_CENTER;
    arrange_in(&f, 300.0f, 100.0f);

    /* All 100 pixels of leftover go to the auto margin, so the centring that
     * would have split them lands the second item flush against the end. */
    CF_NEAR(f.rects[1].x, 0.0f);
    CF_NEAR(f.rects[2].x, 200.0f);
}

static void a_cross_end_auto_margin_leaves_the_item_at_cross_start(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 200.0f, 200.0f);
    f.styles[root].direction = CF_DIRECTION_COLUMN;
    f.styles[root].align_items = CF_ALIGN_CENTER;

    cf_style pushed = fixed_box(50.0f, 50.0f);
    pushed.margin.right = CF_AUTO;
    const uint32_t item = append(&f, root, pushed);
    arrange_in(&f, 200.0f, 200.0f);

    /* The claim sits on the side that made it, so the 150 pixels the column
     * leaves over stay behind the box instead of pushing it across the line. */
    CF_NEAR(f.rects[item].x, 0.0f);
    CF_NEAR(f.rects[item].width, 50.0f);
}

static void an_item_wider_than_its_line_overflows_both_edges(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 100.0f, 100.0f);
    f.styles[root].direction = CF_DIRECTION_COLUMN;
    f.styles[root].align_items = CF_ALIGN_CENTER;

    const uint32_t wide = append(&f, root, fixed_box(140.0f, 20.0f));
    arrange_in(&f, 100.0f, 100.0f);

    /* A single line is the cross size the container settled on, and centring
     * reads the shortfall against it: the 40 pixels the item outgrows by split
     * across both edges, the way an over-long item splits along the line. */
    CF_NEAR(f.rects[wide].x, -20.0f);
    CF_NEAR(f.rects[wide].width, 140.0f);
}

static void order_moves_items_without_moving_them_in_the_tree(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 300.0f, 100.0f);

    const int32_t orders[3] = {2, 0, 1};
    for (int32_t i = 0; i < 3; ++i) {
        cf_style child = cf_style_default();
        child.width = CF_PX(0.0f);
        child.flex_grow = 1.0f;
        child.order = orders[i];
        append(&f, root, child);
    }
    arrange_in(&f, 300.0f, 100.0f);

    CF_NEAR(f.rects[1].x, 200.0f);
    CF_NEAR(f.rects[2].x, 0.0f);
    CF_NEAR(f.rects[3].x, 100.0f);
}

static void a_measure_callback_sizes_content_the_engine_cannot_see(void) {
    foreign_content text = {
        .min_content = {.width = 20.0f, .height = 11.0f},
        .max_content = {.width = 37.0f, .height = 11.0f},
    };

    fixture f;
    begin(&f, cf_style_default());
    append(&f, 0u, cf_style_default());
    f.measures[1] = measure_foreign;
    f.measure_data[1] = &text;

    arrange_with(&scratch, &f, (cf_available){.width = CF_PX(200.0f), .height = CF_AUTO});

    /* A node that declares nothing hugs its content instead of filling the
     * width it was offered, and the offer only caps it when content is wider. */
    CF_NEAR(f.rects[0].width, 37.0f);
    CF_NEAR(f.rects[0].height, 11.0f);
    CF_NEAR(f.rects[1].x, 0.0f);
    CF_NEAR(f.rects[1].width, 37.0f);
    CF_NEAR(f.rects[1].height, 11.0f);
}

/* A callback that asks nothing of its caller, so a tree can be handed to it
 * without a measure_data table. */
static cf_size measure_icon(void *user_data, cf_available available, cf_intrinsic kind) {
    (void)user_data;
    (void)available;
    (void)kind;

    return (cf_size){.width = 32.0f, .height = 32.0f};
}

static void a_tree_that_carries_no_measure_tables_still_lays_out(void) {
    const cf_available offer = {.width = CF_PX(200.0f), .height = CF_AUTO};

    fixture f;
    begin(&f, cf_style_default());
    append(&f, 0u, cf_style_default());
    f.measures[1] = measure_icon;

    cf_tree tree = tree_of(&f);
    tree.measure_data = NULL;
    cf_layout(&scratch, &tree, 0u, offer, (cf_point){0.0f, 0.0f}, f.rects);
    CF_NEAR(f.rects[1].width, 32.0f);

    /* A caller that measures nothing carries neither array, which is the shape
     * a leaf-only tree has: the callback lives in the table that is gone. */
    tree.measures = NULL;
    cf_layout(&scratch, &tree, 0u, offer, (cf_point){0.0f, 0.0f}, f.rects);
    CF_NEAR(f.rects[0].width, 0.0f);
    CF_NEAR(f.rects[1].width, 0.0f);
}

/*
 * A run of text the engine cannot see inside: it breaks at the width it is
 * handed and counts the lines that come out, which is the one behaviour every
 * wrapped measure has. Offered no width to break at, it answers the whole run
 * on one line, the way max-content reads.
 */
#define WRAP_RUN 900.0f
#define WRAP_WORD 100.0f
#define WRAP_LINE 10.0f

static cf_size measure_wrapping_run(void *user_data, cf_available available, cf_intrinsic kind) {
    (void)user_data;

    if (kind == CF_INTRINSIC_MIN_CONTENT) {
        return (cf_size){.width = WRAP_WORD, .height = WRAP_LINE};
    }

    float width = 0.0f;

    if (!cf_length_of(available.width, CF_AUTO, &width) || width <= 0.0f) {
        return (cf_size){.width = WRAP_RUN, .height = WRAP_LINE};
    }

    const uint32_t lines = (uint32_t)((WRAP_RUN + width - 1.0f) / width);

    return (cf_size){.width = width < WRAP_RUN ? width : WRAP_RUN,
                     .height = (float)lines * WRAP_LINE};
}

/*
 * The height a box books for itself has to be the height its content reaches at
 * the width the box will really have. A padded box that left its width automatic
 * still fills the width it was offered, so the offer its content is measured at
 * is that width taken inside the frame. Forget the frame and every automatic
 * level hands its children room that does not exist: the lines the paint walk
 * lays run past the box the layout booked, and the last of them sit below the
 * range a scroller can walk.
 */
static void a_wrapping_measure_is_asked_at_the_width_its_box_will_get(void) {
    fixture f;
    cf_style root = cf_style_default();
    root.width = CF_PX(300.0f);
    root.height = CF_PX(400.0f);
    root.direction = CF_DIRECTION_COLUMN;
    begin(&f, root);

    cf_style panel = cf_style_default();
    panel.padding = (cf_box){.left = CF_PX(20.0f), .right = CF_PX(20.0f)};
    const uint32_t framed = append(&f, 0u, panel);

    const uint32_t text = append(&f, framed, cf_style_default());
    f.measures[text] = measure_wrapping_run;

    arrange_in(&f, 300.0f, 400.0f);

    /* 300 taken inside 20 and 20 is 260: four lines of ten, not the three a
     * measure against the raw 300 would have booked. */
    CF_NEAR(f.rects[framed].width, 300.0f);
    CF_NEAR(f.rects[text].width, 260.0f);
    CF_NEAR(f.rects[text].height, 40.0f);
    CF_NEAR(f.rects[framed].height, 40.0f);
}

/*
 * A bound is a promise about the box the content sits in, so it belongs before
 * that content is measured. A column that caps its own width still fills the cap
 * with wrapping text, and the height it reports has to be the height the text
 * needs at the width it will really have: book it at the width the declaration
 * asked for and the box is painted taller than the room it won, past the end of
 * whatever walks the height it reported.
 */
static void a_capped_axis_measures_its_content_at_the_cap(void) {
    fixture f;
    cf_style root = cf_style_default();
    root.width = CF_PX(600.0f);
    root.height = CF_PX(400.0f);
    root.direction = CF_DIRECTION_COLUMN;
    const uint32_t column = begin(&f, root);

    cf_style capped = cf_style_default();
    capped.width = CF_PERCENT(100.0f);
    capped.max_width = CF_PX(300.0f);
    const uint32_t box = append(&f, column, capped);

    const uint32_t text = append(&f, box, cf_style_default());
    f.measures[text] = measure_wrapping_run;

    arrange_in(&f, 600.0f, 400.0f);

    /* Whole percent of 600 is 600 until the cap settles it at 300, and three
     * lines of ten are what the run needs across that. */
    CF_NEAR(f.rects[box].width, 300.0f);
    CF_NEAR(f.rects[text].width, 300.0f);
    CF_NEAR(f.rects[text].height, 30.0f);
    CF_NEAR(f.rects[box].height, 30.0f);
}

/*
 * The automatic minimum size that stops a shrink is there so content is never
 * crushed past what it can be broken at. An item that cuts what does not fit
 * needs no such floor, and refusing it is what makes a narrow window push its
 * scrollers out of the line instead of letting them give ground.
 */
static void a_clipping_item_shrinks_below_its_min_content(void) {
    const foreign_content words = {.min_content = {100.0f, 20.0f}, .max_content = {200.0f, 20.0f}};

    for (uint32_t pass = 0u; pass < 2u; ++pass) {
        fixture f;
        const uint32_t root = begin_box(&f, 60.0f, 50.0f);

        cf_style item = cf_style_default();
        item.clips_content = pass == 1u;

        const uint32_t box = append(&f, root, item);
        f.measures[box] = measure_foreign;
        f.measure_data[box] = (void *)&words;

        arrange_in(&f, 60.0f, 50.0f);

        /* The line is 60 wide and the content wants 200: an item whose content
         * escapes stops at the 100 it cannot break, a clipping one takes the
         * whole shortage and scrolls the rest. */
        CF_NEAR(f.rects[box].width, pass == 1u ? 60.0f : 100.0f);
    }
}

/*
 * A shrink to the width a run of text cannot break has to be measured again at
 * that width, not left at the height the run had when it asked for more. Book
 * the height off the offer the item never got and a button whose caption no
 * longer fits keeps its first line and loses the rest - a box one line tall with
 * words that were never counted in it.
 */
static void a_shrunk_item_is_measured_again_at_the_width_it_got(void) {
    fixture f;
    cf_style box = cf_style_default();
    /* Kept off the cross axis: stretched, the item would be as tall as the line
     * and say nothing about what its own content measured. */
    box.align_items = CF_ALIGN_START;
    box.width = CF_PX(300.0f);
    box.height = CF_PX(400.0f);
    const uint32_t root = begin(&f, box);

    cf_style firm = cf_style_default();
    firm.width = CF_PX(200.0f);
    firm.flex_shrink = 0.0f;
    append(&f, root, firm);

    const uint32_t run = append(&f, root, cf_style_default());
    f.measures[run] = measure_wrapping_run;

    arrange_in(&f, 300.0f, 400.0f);

    /* 900 of run shrinks to the 100 a single word costs, and nine lines of ten
     * are what fits in it at that width. */
    CF_NEAR(f.rects[run].width, WRAP_WORD);
    CF_NEAR(f.rects[run].height, 9.0f * WRAP_LINE);
}

/*
 * The same second measure belongs to the measure pass of a container that was already
 * handed its main size, because that is how the container above it learns the height to
 * book. A column asks each of its rows how tall it is; the row answers from a measure
 * rather than an arrangement, and if that measure shrinks its items without measuring
 * them again, the row reports the height the words had on one unbroken line. The
 * following row is then stacked at a height the text it never asked for - prose that
 * paints on top of prose.
 */
static void a_measured_row_reports_the_height_its_shrunk_child_needs(void) {
    fixture f;
    cf_style root = cf_style_default();
    root.width = CF_PX(300.0f);
    root.height = CF_PX(400.0f);
    root.direction = CF_DIRECTION_COLUMN;
    const uint32_t column = begin(&f, root);

    cf_style row = cf_style_default();
    const uint32_t pair = append(&f, column, row);

    cf_style term = cf_style_default();
    term.width = CF_PX(120.0f);
    term.flex_shrink = 0.0f;
    append(&f, pair, term);

    const uint32_t run = append(&f, pair, cf_style_default());
    f.measures[run] = measure_wrapping_run;

    /* A second row to be placed after the first: the pair's reported height is what
     * decides where this one starts, so an under-measured first line hides in the
     * first row's own box and only shows up as an overlap here. */
    const uint32_t next = append(&f, column, fixed_box(300.0f, 30.0f));

    arrange_in(&f, 300.0f, 400.0f);

    /* The run is squeezed from the 900 it asked for into the 180 left beside the term,
     * and five lines of ten are what it needs across that. */
    CF_NEAR(f.rects[run].width, 180.0f);
    CF_NEAR(f.rects[run].height, 5.0f * WRAP_LINE);
    CF_NEAR(f.rects[pair].height, 5.0f * WRAP_LINE);
    CF_NEAR(f.rects[next].y, 5.0f * WRAP_LINE);
}

static void padding_and_border_inset_the_content_box(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 200.0f, 100.0f);

    cf_style panel = cf_style_default();
    panel.width = CF_PX(100.0f);
    panel.padding = (cf_box){
        .left = CF_PX(10.0f), .top = CF_PX(10.0f), .right = CF_PX(10.0f), .bottom = CF_PX(10.0f)};
    panel.border = (cf_box){
        .left = CF_PX(1.0f), .top = CF_PX(1.0f), .right = CF_PX(1.0f), .bottom = CF_PX(1.0f)};
    const uint32_t framed = append(&f, root, panel);

    append(&f, framed, fixed_box(50.0f, 20.0f));
    arrange_in(&f, 200.0f, 100.0f);

    /* A declared width is the border box: the insets sit inside it, and the
     * child starts 11 in from the panel's edge. */
    CF_NEAR(f.rects[framed].width, 100.0f);
    CF_NEAR(f.rects[framed].height, 100.0f);
    CF_NEAR(f.rects[2].x, 11.0f);
    CF_NEAR(f.rects[2].y, 11.0f);
    CF_NEAR(f.rects[2].width, 50.0f);
    CF_NEAR(f.rects[2].height, 20.0f);
}

static void a_declared_main_size_still_measures_its_cross_from_the_content(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 200.0f, 100.0f);
    f.styles[root].align_items = CF_ALIGN_START;

    cf_style panel = cf_style_default();
    panel.width = CF_PX(60.0f);
    const uint32_t framed = append(&f, root, panel);
    append(&f, framed, fixed_box(40.0f, 30.0f));
    arrange_in(&f, 200.0f, 100.0f);

    /* The panel declared its main size and left the other axis to its content,
     * which still has to be measured before the line it joins has a size
     * across. Nothing stretches here, so the 30 is the content's own answer. */
    CF_NEAR(f.rects[framed].width, 60.0f);
    CF_NEAR(f.rects[framed].height, 30.0f);
}

static void an_auto_box_keeps_the_width_its_content_cannot_break(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 100.0f, 100.0f);

    const uint32_t unwrappable = append(&f, root, cf_style_default());
    append(&f, unwrappable, fixed_box(140.0f, 20.0f));
    arrange_in(&f, 100.0f, 100.0f);

    /* Shrink-to-fit caps the box at the width it was offered, but never below
     * what the content cannot break: the 140 child overflows instead of being
     * clipped, and the automatic minimum size keeps it there. */
    CF_NEAR(f.rects[unwrappable].width, 140.0f);
    CF_NEAR(f.rects[unwrappable].x, 0.0f);
}

static void a_gap_sits_between_items_only(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 300.0f, 100.0f);
    f.styles[root].column_gap = CF_PX(10.0f);

    for (int32_t i = 0; i < 3; ++i) {
        cf_style child = cf_style_default();
        child.width = CF_PX(100.0f);
        child.flex_shrink = 0.0f;
        append(&f, root, child);
    }
    arrange_in(&f, 300.0f, 100.0f);

    /* Nothing shrinks and nothing grows, so the line is 320 wide in a 300 box
     * and the gap counts twice, never at the ends. */
    CF_NEAR(f.rects[1].x, 0.0f);
    CF_NEAR(f.rects[2].x, 110.0f);
    CF_NEAR(f.rects[3].x, 220.0f);
    CF_NEAR(f.rects[3].width, 100.0f);
}

static void refused_scratch_leaves_the_subtree_as_it_was(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 300.0f, 100.0f);
    append(&f, root, fixed_box(100.0f, 0.0f));
    append(&f, root, fixed_box(100.0f, 0.0f));

    const cf_rect untouched = {.x = 7.0f, .y = 7.0f, .width = 7.0f, .height = 7.0f};
    f.rects[1] = untouched;
    f.rects[2] = untouched;

    cf_arena tiny;
    CF_CHECK(cf_arena_init(&tiny, 64u), "the test needs a scratch it can exhaust");
    arrange_with(&tiny, &f, (cf_available){.width = CF_PX(300.0f), .height = CF_PX(100.0f)});

    /* The node whose item table did not fit still gets its own rect; its
     * children keep whatever rect they had rather than being zeroed. */
    CF_NEAR(f.rects[0].width, 300.0f);
    CF_NEAR(f.rects[0].height, 100.0f);
    CF_NEAR(f.rects[1].x, 7.0f);
    CF_NEAR(f.rects[1].width, 7.0f);
    CF_NEAR(f.rects[2].x, 7.0f);

    cf_arena_free(&tiny);
}

static void a_tree_or_rect_array_that_is_not_there_changes_nothing(void) {
    fixture f;
    begin_box(&f, 100.0f, 100.0f);
    append(&f, 0u, fixed_box(50.0f, 50.0f));

    const cf_rect untouched = {.x = 3.0f, .y = 3.0f, .width = 3.0f, .height = 3.0f};
    f.rects[0] = untouched;

    cf_tree tree = tree_of(&f);
    cf_layout(&scratch, &tree, tree.node_count,
              (cf_available){.width = CF_PX(100.0f), .height = CF_PX(100.0f)},
              (cf_point){0.0f, 0.0f}, f.rects);
    CF_NEAR(f.rects[0].width, 3.0f);

    cf_layout(&scratch, NULL, 0u, (cf_available){CF_AUTO, CF_AUTO}, (cf_point){0.0f, 0.0f},
              f.rects);
    CF_NEAR(f.rects[0].width, 3.0f);
}

static void a_broken_line_starts_without_the_gap_it_crossed(void) {
    fixture f;
    cf_style root = cf_style_default();
    root.width = CF_PX(80.0f);
    root.wrap = CF_WRAP;
    root.column_gap = CF_PX(10.0f);
    root.row_gap = CF_PX(20.0f);
    begin(&f, root);

    for (int32_t i = 0; i < 9; ++i) {
        append(&f, 0u, fixed_box(20.0f, 20.0f));
    }
    arrange_in(&f, 80.0f, 100.0f);

    /* Three lines of three, exactly filling the box: the gap belongs between
     * items and between lines, never ahead of a line the break started. */
    CF_NEAR(f.rects[0].height, 100.0f);
    CF_NEAR(f.rects[3].x, 60.0f);
    CF_NEAR(f.rects[4].y, 40.0f);
    CF_NEAR(f.rects[6].x, 60.0f);
    CF_NEAR(f.rects[6].y, 40.0f);
    CF_NEAR(f.rects[7].y, 80.0f);
    CF_NEAR(f.rects[9].x, 60.0f);
    CF_NEAR(f.rects[9].y, 80.0f);
}

static void baseline_group_aligns_on_the_tallest_members_baseline(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 100.0f, 100.0f);
    f.styles[root].align_items = CF_ALIGN_BASELINE;

    append(&f, root, fixed_box(50.0f, 50.0f));
    append(&f, root, fixed_box(50.0f, 20.0f));
    arrange_in(&f, 100.0f, 100.0f);

    /* Both hang from the shared baseline: the taller member's bottom edge is
     * the baseline, and the short one drops below it by the difference. */
    CF_NEAR(f.rects[1].y, 0.0f);
    CF_NEAR(f.rects[2].y, 30.0f);
}

static void a_column_hands_the_baseline_its_first_item_sits_at(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 100.0f, 100.0f);
    f.styles[root].align_items = CF_ALIGN_BASELINE;

    append(&f, root, fixed_box(50.0f, 50.0f));
    const uint32_t column = append(&f, root, fixed_box(50.0f, 20.0f));
    append(&f, column, fixed_box(50.0f, 10.0f));
    arrange_in(&f, 100.0f, 100.0f);

    /* The column's baseline is where its first item's sits, so the column
     * drops until that baseline meets the leaf's bottom edge. */
    CF_NEAR(f.rects[1].y, 0.0f);
    CF_NEAR(f.rects[2].y, 40.0f);
    CF_NEAR(f.rects[3].y, 40.0f);
}

static void a_wrapped_baseline_line_keeps_the_groups_descent(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 100.0f, 100.0f);
    f.styles[root].wrap = CF_WRAP;
    f.styles[root].align_items = CF_ALIGN_BASELINE;

    append(&f, root, fixed_box(50.0f, 50.0f));
    const uint32_t first = append(&f, root, fixed_box(50.0f, 20.0f));
    append(&f, first, fixed_box(50.0f, 10.0f));
    const uint32_t second = append(&f, root, fixed_box(50.0f, 20.0f));
    append(&f, second, fixed_box(50.0f, 10.0f));
    append(&f, root, fixed_box(50.0f, 50.0f));
    arrange_in(&f, 100.0f, 100.0f);

    /* The first line is 60 tall - the tall member's ascent plus the room the
     * column reaches below the baseline - so the second line starts there. */
    CF_NEAR(f.rects[1].y, 0.0f);
    CF_NEAR(f.rects[2].y, 40.0f);
    CF_NEAR(f.rects[3].y, 40.0f);
    CF_NEAR(f.rects[4].y, 100.0f);
    CF_NEAR(f.rects[5].y, 100.0f);
    CF_NEAR(f.rects[6].y, 60.0f);
}

static void baseline_group_counts_margins_into_the_ascent(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 100.0f, 100.0f);
    f.styles[root].align_items = CF_ALIGN_BASELINE;

    const uint32_t framed = append(&f, root, fixed_box(50.0f, 50.0f));
    f.styles[framed].flex_shrink = 0.0f;
    f.styles[framed].margin = (cf_box){
        .left = CF_PX(5.0f), .top = CF_PX(5.0f), .right = CF_PX(5.0f), .bottom = CF_PX(5.0f)};
    const uint32_t column = append(&f, root, fixed_box(50.0f, 20.0f));
    const uint32_t inner = append(&f, column, fixed_box(50.0f, 10.0f));
    f.styles[inner].margin = (cf_box){
        .left = CF_PX(1.0f), .top = CF_PX(1.0f), .right = CF_PX(1.0f), .bottom = CF_PX(1.0f)};
    arrange_in(&f, 100.0f, 100.0f);

    /* The ascent is measured from the margin box, so the framed item's margin
     * lifts the whole group, and the column's inner margin rides inside the
     * baseline the column hands up. */
    CF_NEAR(f.rects[framed].x, 5.0f);
    CF_NEAR(f.rects[framed].y, 5.0f);
    CF_NEAR(f.rects[column].x, 60.0f);
    CF_NEAR(f.rects[column].y, 44.0f);
    CF_NEAR(f.rects[inner].x, 61.0f);
    CF_NEAR(f.rects[inner].y, 45.0f);
}

static void child_percentages_read_the_content_box_inside_the_frame(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 200.0f, 200.0f);
    f.styles[root].direction = CF_DIRECTION_COLUMN;

    const uint32_t framed = append(&f, root, cf_style_default());
    f.styles[framed].width = CF_PERCENT(50);
    f.styles[framed].padding = (cf_box){
        .left = CF_PX(10.0f), .top = CF_PX(10.0f), .right = CF_PX(10.0f), .bottom = CF_PX(10.0f)};
    const uint32_t leaf = append(&f, framed, fixed_box(20.0f, 20.0f));
    f.styles[leaf].margin = (cf_box){.left = CF_PERCENT(5),
                                     .top = CF_PERCENT(5),
                                     .right = CF_PERCENT(5),
                                     .bottom = CF_PERCENT(5)};
    arrange_in(&f, 200.0f, 200.0f);

    /* The leaf's margins are percentages of the box they fill, so the frame
     * the container declares is taken off before the measure hands the box
     * down: the auto height grows inside the frame, never by it. */
    CF_NEAR(f.rects[framed].height, 48.0f);
    CF_NEAR(f.rects[leaf].x, 14.0f);
    CF_NEAR(f.rects[leaf].y, 14.0f);
}

static void an_offer_free_spine_stays_exact_below_a_percent_padded_root(void) {
    fixture f;
    const uint32_t root = begin_box(&f, 300.0f, 100.0f);
    f.styles[root].padding = (cf_box){.left = CF_PERCENT(10),
                                      .top = CF_PERCENT(10),
                                      .right = CF_PERCENT(10),
                                      .bottom = CF_PERCENT(10)};

    const uint32_t middle = append(&f, root, cf_style_default());
    const uint32_t inner = append(&f, middle, cf_style_default());
    const uint32_t first = append(&f, inner, fixed_box(50.0f, 20.0f));
    const uint32_t second = append(&f, inner, fixed_box(50.0f, 20.0f));
    arrange_in(&f, 300.0f, 100.0f);

    /* The chain below the root answers the same whatever room it is offered,
     * so its measures are cached and reused across the passes that re-ask
     * them; the root's percentage padding keeps its own answers keyed by
     * offer. Either way the boxes land where a fresh measure puts them, and
     * the auto boxes stretch to the definite cross the root's content height
     * (100 less the 30 percent padding each way) leaves them. */
    CF_NEAR(f.rects[middle].x, 30.0f);
    CF_NEAR(f.rects[middle].y, 30.0f);
    CF_NEAR(f.rects[middle].width, 100.0f);
    CF_NEAR(f.rects[middle].height, 40.0f);
    CF_NEAR(f.rects[inner].height, 40.0f);
    CF_NEAR(f.rects[first].x, 30.0f);
    CF_NEAR(f.rects[first].y, 30.0f);
    CF_NEAR(f.rects[first].width, 50.0f);
    CF_NEAR(f.rects[first].height, 20.0f);
    CF_NEAR(f.rects[second].x, 80.0f);
    CF_NEAR(f.rects[second].width, 50.0f);
}

/*
 * A wrapping row is offered a different room at every level above it, and a
 * measuring leaf is never offer-free, so one small tree can ask the memo for
 * more cells than it holds. The pass that finds the table full has to answer
 * from the computation rather than probe for a free cell: a table with no empty
 * cell ends no probe, and the gallery hung here on a page of wrapped text.
 */
static void a_full_measure_table_answers_from_the_computation(void) {
    fixture f;
    cf_arena wide;
    CF_CHECK(cf_arena_init(&wide, 65536u), "the fill wants room to spare");

    const foreign_content word = {.min_content = (cf_size){40.0f, 10.0f},
                                  .max_content = (cf_size){90.0f, 10.0f}};

    cf_style wrapping = cf_style_default();
    wrapping.wrap = CF_WRAP;
    wrapping.column_gap = CF_PX(20.0f);

    uint32_t parent = begin(&f, wrapping);
    f.styles[parent].width = CF_PX(100.0f);

    for (uint32_t level = 0u; level < 5u; ++level) {
        for (uint32_t item = 0u; item < 2u; ++item) {
            const uint32_t leaf = append(&f, parent, cf_style_default());
            f.measures[leaf] = measure_foreign;
            f.measure_data[leaf] = (void *)&word;
        }
        /* A frame that shrinks and re-breaks as the spine goes down: the same
         * leaf is then offered a different room by every level above it, which
         * is what the memo runs out of cells on. */
        parent = append(&f, parent, wrapping);
        f.styles[parent].padding.left = CF_PX(6.0f * (float)(level + 1u));
        f.styles[parent].column_gap = CF_PX(28.0f - 4.0f * (float)level);
    }
    arrange_with(&wide, &f, (cf_available){.width = CF_PX(100.0f), .height = CF_AUTO});

    /* Each level breaks its two words onto separate lines and then carries the
     * lines the next level needs, so the spine is a stack of tens all the way
     * down: five levels of two words, and one empty line at the bottom. */
    CF_NEAR(f.rects[0u].height, 100.0f);
    CF_NEAR(f.rects[1u].width, 90.0f);
    CF_NEAR(f.rects[1u].height, 10.0f);
    CF_NEAR(f.rects[2u].y, 10.0f);
    CF_NEAR(f.rects[3u].y, 20.0f);

    cf_arena_free(&wide);
}

/*
 * aspect-ratio fills in the axis the box left automatic, so a 2:1 rectangle
 * sized by its width is 50 tall when the width is 100. The ratio lives on the
 * border box, so a padding on the box adds to what the ratio settles rather
 * than to what it measures - the same rule CSS writes. A row container packs
 * widths along its main axis and stretches its items to its height unless the
 * container says otherwise, so align-items is what a test needs to fix first.
 */
static void an_aspect_ratio_fills_in_the_axis_the_box_left_auto(void) {
    fixture f;
    cf_style stacking = cf_style_default();
    stacking.width = CF_PX(400.0f);
    stacking.height = CF_PX(400.0f);
    stacking.align_items = CF_ALIGN_START;
    const uint32_t root = begin(&f, stacking);

    cf_style wide = cf_style_default();
    wide.width = CF_PX(100.0f);
    wide.aspect_ratio = 2.0f;
    const uint32_t leaf = append(&f, root, wide);

    cf_style tall = cf_style_default();
    tall.height = CF_PX(100.0f);
    tall.aspect_ratio = 2.0f;
    const uint32_t other = append(&f, root, tall);

    arrange_in(&f, 400.0f, 400.0f);

    /* The row packs two items side by side; each axis of each item follows its
     * own rule. The tall item has no width and no aspect rule fires for its
     * main axis because it is the derived one - the ratio needs a settled axis
     * to divide, and the main axis is measured first, not settled. */
    CF_NEAR(f.rects[leaf].width, 100.0f);
    CF_NEAR(f.rects[leaf].height, 50.0f);
    CF_NEAR(f.rects[other].height, 100.0f);
}

/* A ratio on a box whose both axes already read a length says nothing: the
 * declarations are the truth and the box keeps the size it was given. Zero
 * is unset, which is what the fixture that reads 0 for its ratio expects. */
static void an_aspect_ratio_yields_to_both_axes_being_declared(void) {
    fixture f;
    cf_style stacking = cf_style_default();
    stacking.width = CF_PX(400.0f);
    stacking.height = CF_PX(400.0f);
    stacking.align_items = CF_ALIGN_START;
    const uint32_t root = begin(&f, stacking);

    cf_style box = cf_style_default();
    box.width = CF_PX(80.0f);
    box.height = CF_PX(30.0f);
    box.aspect_ratio = 2.0f;
    const uint32_t leaf = append(&f, root, box);

    arrange_in(&f, 400.0f, 400.0f);

    CF_NEAR(f.rects[leaf].width, 80.0f);
    CF_NEAR(f.rects[leaf].height, 30.0f);
}

/* A min on the derived axis still gets the last word when the ratio would put
 * the box below it; the ratio is a suggestion the bounds overrule. */
static void an_aspect_ratio_is_bounded_by_its_axis_minimum(void) {
    fixture f;
    cf_style stacking = cf_style_default();
    stacking.width = CF_PX(400.0f);
    stacking.height = CF_PX(400.0f);
    stacking.align_items = CF_ALIGN_START;
    const uint32_t root = begin(&f, stacking);

    cf_style wide = cf_style_default();
    wide.width = CF_PX(100.0f);
    wide.aspect_ratio = 4.0f; /* would put the height at 25 */
    wide.min_height = CF_PX(40.0f);
    const uint32_t leaf = append(&f, root, wide);

    arrange_in(&f, 400.0f, 400.0f);

    CF_NEAR(f.rects[leaf].height, 40.0f);
    CF_NEAR(f.rects[leaf].width, 100.0f);
}

/*
 * content-box and aspect-ratio compose in the order border_size_of writes:
 * the declaration widens to a border box first, so a 100-point content with
 * 20 points of padding on each side reads 140, and only then does the ratio
 * derive the other axis. 140 at 2:1 lands at 70, not 50 - a rule that puts
 * the ratio on the content extent would answer 50 for the same declaration.
 */
static void a_content_box_aspect_ratio_derives_from_the_border_box(void) {
    fixture f;
    cf_style stacking = cf_style_default();
    stacking.width = CF_PX(400.0f);
    stacking.height = CF_PX(400.0f);
    stacking.align_items = CF_ALIGN_START;
    const uint32_t root = begin(&f, stacking);

    cf_style leaf_style = cf_style_default();
    leaf_style.box_sizing = CF_BOX_CONTENT;
    leaf_style.width = CF_PX(100.0f);
    leaf_style.aspect_ratio = 2.0f;
    leaf_style.padding = (cf_box){CF_PX(20.0f), CF_PX(20.0f), CF_PX(20.0f), CF_PX(20.0f)};
    const uint32_t leaf = append(&f, root, leaf_style);

    arrange_in(&f, 400.0f, 400.0f);

    CF_NEAR(f.rects[leaf].width, 140.0f);
    CF_NEAR(f.rects[leaf].height, 70.0f);
}

/*
 * An axis that states max-content names its own intrinsic size and refuses
 * the shrink-to-fit cap the auto path applies under a definite offer. Three
 * children of 50/100/25 on a wrapping row sum to 175; the 120 the container
 * offers is not the answer, because a max-content declaration says the box
 * keeps the width its content wants even when it overflows. AUTO in the
 * same spot would cap at 120 with a wrapped line.
 */
static void an_axis_that_states_max_content_ignores_the_shrink_to_fit_cap(void) {
    fixture f;
    cf_style stack = cf_style_default();
    stack.direction = CF_DIRECTION_COLUMN;
    stack.align_items = CF_ALIGN_START;
    stack.width = CF_PX(120.0f);
    stack.height = CF_PX(200.0f);
    const uint32_t root = begin(&f, stack);

    cf_style leaf_style = cf_style_default();
    leaf_style.direction = CF_DIRECTION_ROW;
    leaf_style.wrap = CF_WRAP;
    leaf_style.width = CF_MAX_CONTENT;
    const uint32_t leaf = append(&f, root, leaf_style);

    cf_style first = fixed_box(50.0f, 50.0f);
    first.flex_shrink = 0.0f;
    append(&f, leaf, first);
    cf_style second = fixed_box(100.0f, 50.0f);
    second.flex_shrink = 0.0f;
    append(&f, leaf, second);
    cf_style third = fixed_box(25.0f, 50.0f);
    third.flex_shrink = 0.0f;
    append(&f, leaf, third);

    arrange_in(&f, 120.0f, 200.0f);

    CF_NEAR(f.rects[leaf].width, 175.0f);
}

/*
 * A stretched axis fills the definite offer rather than hugging its content,
 * which is what CSS `stretch` and Yoga's WidthStretch both say. The panel
 * sits along a column so its width is the cross axis; align-items is held
 * at start so nothing else on the path fills the box, and the STRETCH
 * declaration is what stretches the leaf across the 500 the panel stated.
 */
static void a_stretched_axis_fills_the_offer_it_is_given(void) {
    fixture f;
    cf_style panel = cf_style_default();
    panel.direction = CF_DIRECTION_COLUMN;
    panel.align_items = CF_ALIGN_START;
    panel.width = CF_PX(500.0f);
    panel.height = CF_PX(200.0f);
    const uint32_t root = begin(&f, panel);

    cf_style filled = cf_style_default();
    filled.width = CF_STRETCH;
    const uint32_t leaf = append(&f, root, filled);

    append(&f, leaf, fixed_box(80.0f, 30.0f));

    arrange_in(&f, 500.0f, 200.0f);

    CF_NEAR(f.rects[leaf].width, 500.0f);
}

/* Nothing can stretch into room that has not been stated: an indefinite offer
 * leaves the axis to read as auto, hugging its content rather than claiming a
 * size nobody has committed to. The root itself carries the STRETCH
 * declaration and the layout call hands it an indefinite width. */
static void a_stretched_axis_under_an_indefinite_offer_reads_as_auto(void) {
    fixture f;
    cf_style root_style = cf_style_default();
    root_style.direction = CF_DIRECTION_ROW;
    root_style.align_items = CF_ALIGN_START;
    root_style.width = CF_STRETCH;
    const uint32_t root = begin(&f, root_style);

    append(&f, root, fixed_box(100.0f, 30.0f));

    arrange_with(&scratch, &f, (cf_available){.width = CF_AUTO, .height = CF_AUTO});

    /* No offer to stretch into, so the axis reads as auto and the root is
     * the 100 its one child measures rather than any unstated room. */
    CF_NEAR(f.rects[root].width, 100.0f);
}

/*
 * The measure memo keeps one answer per slot for a subtree that measures the
 * same whatever room it is offered. A stretch axis answers with the room, so a
 * subtree declaring one is not such a subtree: shrinking the box it sits in
 * moves the width the stretch fills and, through the ratio, the height. Handing
 * the second measure the answer memoed at the first width is what lets a box
 * keep a size it no longer has.
 */
static void a_stretched_axis_is_not_memoized_as_offered_nothing(void) {
    fixture f;
    cf_style row = cf_style_default();
    /* Kept off the cross axis: a stretched cross would be as tall as the line
     * and say nothing about what the item's own content measured. */
    row.align_items = CF_ALIGN_START;
    row.width = CF_PX(400.0f);
    row.height = CF_PX(200.0f);
    const uint32_t root = begin(&f, row);

    /* The automatic minimum is the width the content cannot break, and the
     * content here is the stretch, which fills whatever it is offered: with no
     * floor of its own the item can be shrunk to the room the line leaves.
     */
    cf_style panel_style = cf_style_default();
    panel_style.min_width = CF_PX(0.0f);
    const uint32_t panel = append(&f, root, panel_style);

    cf_style band_style = cf_style_default();
    band_style.width = CF_STRETCH;
    band_style.aspect_ratio = 2.0f;
    const uint32_t band = append(&f, panel, band_style);

    const uint32_t firm = append(&f, root, fixed_box(100.0f, 30.0f));

    arrange_in(&f, 400.0f, 200.0f);

    /* The 500 the two items base on is 100 over the line, and they give it back
     * by their weighted bases: 80 off the panel, 20 off the firm box.
     */
    CF_NEAR(f.rects[panel].width, 320.0f);
    CF_NEAR(f.rects[firm].width, 80.0f);

    /* Measured again at the width it got, the band fills 320 and its ratio
     * settles the height at 160 rather than the 200 the 400 offer first
     * produced. */
    CF_NEAR(f.rects[band].width, 320.0f);
    CF_NEAR(f.rects[band].height, 160.0f);
    CF_NEAR(f.rects[band].height, f.rects[band].width / 2.0f);
    CF_NEAR(f.rects[panel].height, 160.0f);
}

int main(void) {
    printf("layout flex\n");
    CF_CHECK(cf_arena_init(&scratch, 4096u), "layout needs scratch");

    CF_RUN(free_space_splits_between_items_by_their_grow_factors);
    CF_RUN(items_shrink_by_their_weighted_base_sizes);
    CF_RUN(a_floored_item_hands_the_space_it_cannot_give_back);
    CF_RUN(an_item_clamped_up_by_its_minimum_gives_its_growth_to_the_rest);
    CF_RUN(grow_factors_below_one_leave_their_space_undistributed);
    CF_RUN(the_automatic_minimum_size_stops_a_shrink_at_the_content);
    CF_RUN(a_column_stacks_its_items_vertically);
    CF_RUN(wrap_breaks_between_items_at_the_container_edge);
    CF_RUN(a_broken_line_starts_without_the_gap_it_crossed);
    CF_RUN(justify_content_distributes_the_leftover_main_space);
    CF_RUN(an_auto_margin_claims_the_space_before_justify_content_does);
    CF_RUN(a_cross_end_auto_margin_leaves_the_item_at_cross_start);
    CF_RUN(an_item_wider_than_its_line_overflows_both_edges);
    CF_RUN(order_moves_items_without_moving_them_in_the_tree);
    CF_RUN(a_measure_callback_sizes_content_the_engine_cannot_see);
    CF_RUN(a_tree_that_carries_no_measure_tables_still_lays_out);
    CF_RUN(padding_and_border_inset_the_content_box);
    CF_RUN(a_wrapping_measure_is_asked_at_the_width_its_box_will_get);
    CF_RUN(a_capped_axis_measures_its_content_at_the_cap);
    CF_RUN(a_clipping_item_shrinks_below_its_min_content);
    CF_RUN(a_shrunk_item_is_measured_again_at_the_width_it_got);
    CF_RUN(a_measured_row_reports_the_height_its_shrunk_child_needs);
    CF_RUN(a_declared_main_size_still_measures_its_cross_from_the_content);
    CF_RUN(child_percentages_read_the_content_box_inside_the_frame);
    CF_RUN(an_auto_box_keeps_the_width_its_content_cannot_break);
    CF_RUN(a_gap_sits_between_items_only);
    CF_RUN(baseline_group_aligns_on_the_tallest_members_baseline);
    CF_RUN(a_column_hands_the_baseline_its_first_item_sits_at);
    CF_RUN(a_wrapped_baseline_line_keeps_the_groups_descent);
    CF_RUN(baseline_group_counts_margins_into_the_ascent);
    CF_RUN(refused_scratch_leaves_the_subtree_as_it_was);
    CF_RUN(a_tree_or_rect_array_that_is_not_there_changes_nothing);
    CF_RUN(an_offer_free_spine_stays_exact_below_a_percent_padded_root);
    CF_RUN(a_full_measure_table_answers_from_the_computation);
    CF_RUN(an_aspect_ratio_fills_in_the_axis_the_box_left_auto);
    CF_RUN(an_aspect_ratio_yields_to_both_axes_being_declared);
    CF_RUN(an_aspect_ratio_is_bounded_by_its_axis_minimum);
    CF_RUN(a_content_box_aspect_ratio_derives_from_the_border_box);
    CF_RUN(an_axis_that_states_max_content_ignores_the_shrink_to_fit_cap);
    CF_RUN(a_stretched_axis_fills_the_offer_it_is_given);
    CF_RUN(a_stretched_axis_under_an_indefinite_offer_reads_as_auto);
    CF_RUN(a_stretched_axis_is_not_memoized_as_offered_nothing);

    cf_arena_free(&scratch);
    return CF_REPORT();
}
