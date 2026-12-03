#include "cf/node.h"
#include "cform_test.h"

/* Every case builds in its own context so a leak or a bad state in one does
 * not dress up as a state bug in another. */
static cf_ctx *context_of(void) {
    cf_ctx *ctx = cf_ctx_new((cf_ctx_config){.frame_bytes = 64u * 1024u});

    if (ctx == NULL) {
        CF_CHECK(false, "the context starts");
    }

    return ctx;
}

static cf_node node_of(cf_name key) {
    return (cf_node){.key = key};
}

static cf_node sized(float width, float height) {
    cf_node node = {.style = cf_style_default()};
    node.style.width = CF_PX(width);
    node.style.height = CF_PX(height);
    return node;
}

static void a_requested_block_starts_zeroed(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    const cf_name tab = cf_ctx_key(ctx, "tab");

    cf_frame_begin(ctx);

    const int *block = cf_state(ctx, tab, sizeof(int));
    CF_CHECK(block != NULL, "the block is served");
    CF_CHECK(block != NULL && *block == 0, "a fresh block reads as zero");

    cf_ctx_free(ctx);
}

static void the_same_key_answers_the_same_memory(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    const cf_name tab = cf_ctx_key(ctx, "tab");

    cf_frame_begin(ctx);

    const int *first = cf_state(ctx, tab, sizeof(int));
    const int *second = cf_state(ctx, tab, sizeof(int));
    CF_CHECK(first != NULL && first == second, "two requests under one name share one block");

    cf_ctx_free(ctx);
}

static void a_block_survives_rebuilds(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    const cf_name tab = cf_ctx_key(ctx, "tab");

    cf_frame_begin(ctx);
    int *block = cf_state(ctx, tab, sizeof(int));

    if (block != NULL) {
        *block = 7;
    }

    cf_frame_begin(ctx);
    int *again = cf_state(ctx, tab, sizeof(int));
    CF_CHECK(again == block, "the block keeps its address across frames");
    CF_CHECK(again != NULL && *again == 7, "the block keeps its value");

    cf_frame_begin(ctx);
    int *third = cf_state(ctx, tab, sizeof(int));
    CF_CHECK(third == block && third != NULL && *third == 7, "the block outlives any single frame");

    cf_ctx_free(ctx);
}

static void a_block_outlives_the_node_that_requested_it(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    const cf_name tab = cf_ctx_key(ctx, "tab");
    const cf_node with_it = node_of(tab);

    cf_frame_begin(ctx);
    int *block = cf_state(ctx, tab, sizeof(int));

    if (block != NULL) {
        *block = 7;
    }

    cf_diff(ctx, &with_it);

    /* The node retires; the name is still being requested, so its state is
     * none of the diff's business. */
    cf_frame_begin(ctx);
    int *kept = cf_state(ctx, tab, sizeof(int));
    cf_diff(ctx, NULL);

    CF_CHECK(kept == block && kept != NULL && *kept == 7,
             "a retired node does not retire the state requested under its name");

    cf_ctx_free(ctx);
}

static void an_unrequested_block_retires(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    const cf_name tab = cf_ctx_key(ctx, "tab");

    cf_frame_begin(ctx);
    int *block = cf_state(ctx, tab, sizeof(int));

    if (block != NULL) {
        *block = 7;
    }

    /* One frame that never asks for it, then one more: the first begin
     * keeps the entry, the second drops it. */
    cf_frame_begin(ctx);
    cf_frame_begin(ctx);

    int *fresh = cf_state(ctx, tab, sizeof(int));

    /* Which address a retired name answers with is the allocator's to decide,
     * and reusing the one it just took back is legal. What the engine owes is a
     * block with nothing left in it, which the seven above cannot survive. */
    CF_CHECK(fresh != NULL && *fresh == 0, "the retired name answers a block that starts empty");

    cf_ctx_free(ctx);
}

static void a_grown_block_keeps_its_contents(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    const cf_name tab = cf_ctx_key(ctx, "tab");

    cf_frame_begin(ctx);
    int *small = cf_state(ctx, tab, sizeof(int));

    if (small != NULL) {
        *small = 7;
    }

    cf_frame_begin(ctx);
    int *pair = cf_state(ctx, tab, 2u * sizeof(int));
    CF_CHECK(pair != NULL, "the block grows");
    CF_CHECK(pair != NULL && pair[0] == 7, "the grown block keeps the old bytes");
    CF_CHECK(pair != NULL && pair[1] == 0, "the grown tail starts zeroed");

    cf_ctx_free(ctx);
}

static void a_retired_block_returns_its_bytes(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    const cf_name first = cf_ctx_key(ctx, "first");
    const cf_name second = cf_ctx_key(ctx, "second");

    cf_frame_begin(ctx);
    CF_CHECK(cf_state(ctx, first, 256u) != NULL, "the first block is served");
    CF_CHECK(cf_state(ctx, second, 256u) != NULL, "the second block is served");
    CF_CHECK(cf_state_bytes(ctx) == 512u, "both blocks are counted");

    /* One frame that asks for neither keeps them, since a pointer into state
     * is good through the frame after the one that obtained it; the next
     * frame is the one that gives the bytes back. */
    cf_frame_begin(ctx);
    CF_CHECK(cf_state_bytes(ctx) == 512u, "a frame that did not ask yet keeps the block");

    cf_frame_begin(ctx);
    CF_CHECK(cf_state_bytes(ctx) == 0u, "a retired name hands its bytes back");

    cf_ctx_free(ctx);
}

/* A page open for an hour asks for state under names it never asked under
 * before - a chat thread, a document list, a wizard with a step per record.
 * What matters is not the count of names it ever minted but the count it is
 * holding now, so the bytes stay inside two rounds no matter how many rounds
 * have run. */
static void state_does_not_accrue_as_a_page_runs(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    bool served = true;
    size_t held_peak = 0u;

    for (uint32_t round = 0u; round < 200u; ++round) {
        cf_frame_begin(ctx);

        for (uint32_t i = 0u; i < 40u; ++i) {
            char name[16];
            snprintf(name, sizeof name, "r%u-%u", round, i);

            if (cf_state(ctx, cf_ctx_key(ctx, name), 64u) == NULL) {
                served = false;
            }
        }

        const size_t held = cf_state_bytes(ctx);

        if (held > held_peak) {
            held_peak = held;
        }
    }

    CF_CHECK(served, "every round's fresh names are served");
    CF_CHECK(held_peak <= 2u * 40u * 64u, "8 000 names minted never held past two rounds");

    cf_frame_begin(ctx);
    cf_frame_begin(ctx);
    CF_CHECK(cf_state_bytes(ctx) == 0u, "a page that stops asking holds nothing");

    cf_ctx_free(ctx);
}

/* A block wants the bytes it asked for, not a share of a budget settled when
 * the context began: the state a page keeps is bounded by what it uses. */
static void a_block_larger_than_the_context_starts_with_is_served(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_frame_begin(ctx);
    char *block = cf_state(ctx, cf_ctx_key(ctx, "buffer"), 1024u * 1024u);
    CF_CHECK(block != NULL, "a state block is not capped by the arena a context began with");

    if (block != NULL) {
        block[0] = 'x';
        block[1024u * 1024u - 1u] = 'y';
        CF_CHECK(block[1024u * 1024u - 1u] == 'y', "the whole block is the caller's to write");
    }

    cf_ctx_free(ctx);
}

static void a_nameless_request_is_refused(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_frame_begin(ctx);

    CF_CHECK(cf_state(ctx, CF_NO_NAME, sizeof(int)) == NULL, "CF_NO_NAME names no block");
    CF_CHECK(cf_state(ctx, cf_ctx_key(ctx, "zero"), 0u) == NULL, "a zero size asks for no block");

    cf_ctx_free(ctx);
}

/* A grow that moves the block must still hand back what the page wrote first:
 * the copy that used to trail realloc read the address realloc had just
 * released. Each step is far larger than the block it replaces, so stretching
 * the same chunk in place is not on the table and relocation is the only
 * answer - which is exactly the move the old memcpy read past. */
static void a_growth_that_moves_the_block_keeps_its_contents(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    const cf_name tab = cf_ctx_key(ctx, "tab");

    cf_frame_begin(ctx);
    uint32_t *block = cf_state(ctx, tab, sizeof(uint32_t));
    CF_CHECK(block != NULL, "the first block is served");

    if (block != NULL) {
        *block = 0xDEADBEEFu;
    }

    const size_t steps[] = {1024u, 128u * 1024u, 768u * 1024u};

    for (size_t i = 0u; i < 3u; ++i) {
        uint32_t *grown = cf_state(ctx, tab, steps[i]);
        CF_CHECK(grown != NULL, "the block grows to the next size");
        CF_CHECK(grown != NULL && grown[0] == 0xDEADBEEFu, "the moved block keeps its first word");
    }

    cf_ctx_free(ctx);
}

/* The two ways a build reaches what the context owns without holding it: a name the
 * context knows a string by, and bytes the next frame wipes. Both refuse the way every
 * other boundary here does - a key that names nothing, a block that was not asked for. */
static void the_context_answers_its_own_key_and_frame_bytes(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    cf_frame_begin(ctx);

    const cf_name clicks = cf_ctx_key(ctx, "clicks");
    CF_CHECK(clicks != CF_NO_NAME, "a named string is given a key");
    CF_CHECK(cf_ctx_key(ctx, "clicks") == clicks,
             "the same characters in the same context are one key");
    CF_CHECK(cf_ctx_key(ctx, "counts") != clicks, "and different characters are another");

    CF_CHECK(cf_ctx_key(ctx, "") == CF_NO_NAME, "an empty string names nothing");
    CF_CHECK(cf_ctx_key(NULL, "clicks") == CF_NO_NAME,
             "and a context that was not given answers no key");

    /* The key is what cf_state is asked with, so the accessor has to answer the name the
     * store keeps - a key that named nothing the frame after would retire a page's state. */
    uint32_t *held = cf_state(ctx, clicks, sizeof(uint32_t));
    CF_CHECK(held != NULL, "the key the context gave opens a state block");

    if (held != NULL) {
        *held = 7u;
        cf_frame_begin(ctx);
        const uint32_t *again = cf_state(ctx, cf_ctx_key(ctx, "clicks"), sizeof(uint32_t));
        CF_CHECK(again != NULL && *again == 7u, "and a frame later the same word is still there");
    }

    float *box = cf_frame_alloc(ctx, 4u * sizeof *box);
    CF_CHECK(box != NULL, "the frame hands out the bytes it will wipe");
    CF_CHECK(cf_frame_alloc(ctx, 0u) == NULL, "a request for nothing is answered with nothing");
    CF_CHECK(cf_frame_alloc(NULL, 16u) == NULL,
             "and a context that was not given hands out nothing");

    /* Past the frame's size the arena refuses rather than running off its end, which is the
     * answer every build here already knows how to give. */
    CF_CHECK(cf_frame_alloc(ctx, 64u * 1024u) == NULL,
             "a request larger than the context was sized for is refused");

    cf_ctx_free(ctx);
}

/* What a frame answers about itself: the root its diff settled on, the box its layout measured,
 * and the run a field staged. Before the work is done each one is answered with nothing, because a
 * number read out of storage nobody wrote is indistinguishable from a real one by the host that
 * gets it. */
static void the_frame_answers_its_root_its_box_and_its_claim(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    CF_CHECK(cf_frame_root(ctx) == CF_NO_LINK, "a context that has diffed nothing names no root");
    CF_CHECK(cf_frame_rect(ctx, 0u) == NULL, "and a frame that laid nothing hands out no box");
    CF_CHECK(cf_theme_of(ctx) == NULL, "a page that set no theme styles every box it declares");
    CF_CHECK(cf_clipboard_of(ctx) == NULL, "and a host that offered no board trades nothing");
    CF_CHECK(cf_composing(ctx) == CF_NO_NAME, "with nothing staged the page is deciding nothing");
    CF_CHECK(cf_composition_run(ctx).width == 0.0f, "so there is no run for a band to stand on");
    CF_CHECK(cf_frame_root(NULL) == CF_NO_LINK, "a context that was not given answers no root");
    CF_CHECK(cf_frame_rect(NULL, 0u) == NULL, "no box and no theme and no board");
    CF_CHECK(cf_theme_of(NULL) == NULL, "a context that was not given hands out no theme");
    CF_CHECK(cf_clipboard_of(NULL) == NULL, "and points at no clipboard");
    CF_CHECK(cf_composing(NULL) == CF_NO_NAME, "and decides nothing for a page it was not given");
    CF_CHECK(cf_composition_run(NULL).width == 0.0f, "so a run asked of nothing has no extent");

    cf_node kids[] = {sized(60.0f, 20.0f)};
    cf_node root = sized(200.0f, 100.0f);
    root.children = kids;
    root.child_count = 1u;

    cf_frame_begin(ctx);
    const uint32_t answered = cf_diff(ctx, &root);

    CF_CHECK(cf_frame_root(ctx) == answered, "the root the diff answered is the frame's root");
    CF_CHECK(cf_frame_rect(ctx, answered) == NULL, "and before the layout there is still no box");

    cf_frame_layout(ctx, (cf_available){.width = CF_PX(200.0f), .height = CF_PX(100.0f)},
                    (cf_point){0.0f, 0.0f});

    const cf_rect *page = cf_frame_rect(ctx, answered);
    CF_CHECK(page != NULL, "the laid frame hands out its root's box");
    CF_CHECK(page != NULL && page->width == 200.0f && page->height == 100.0f,
             "and the box is the one the layout measured");
    CF_CHECK(cf_frame_rect(ctx, answered + 8u) == NULL,
             "a slot the frame never declared is answered as no box");

    /* The claim a field stages, read back the way a second box and the shell read it. */
    const cf_name entry = cf_ctx_key(ctx, "entry");
    const cf_id held = cf_node_id(ctx, answered);

    /* Staged at no context, both doors leave this page as they found it. */
    cf_mark_composition(NULL, entry, held, (cf_rect){0.0f, 0.0f, 1.0f, 1.0f});
    cf_release_composition(NULL, entry);
    CF_CHECK(cf_composing(ctx) == CF_NO_NAME, "a claim written to no context is not this page's");

    cf_mark_composition(ctx, entry, held, (cf_rect){4.0f, 2.0f, 50.0f, 18.0f});

    CF_CHECK(cf_composing(ctx) == entry, "the staged run is held under the field's own name");
    CF_CHECK(cf_composition_run(ctx).x == 4.0f && cf_composition_run(ctx).width == 50.0f,
             "and where it sits inside its box is what was staged");

    cf_release_composition(ctx, cf_ctx_key(ctx, "other"));
    CF_CHECK(cf_composing(ctx) == entry, "somebody else's name cannot cancel this claim");

    cf_release_composition(ctx, entry);
    CF_CHECK(cf_composing(ctx) == CF_NO_NAME, "the field that holds it hands it back");
    CF_CHECK(cf_composition_run(ctx).width == 0.0f, "and the run is gone along with the claim");

    cf_mark_composition(ctx, entry, held, (cf_rect){1.0f, 1.0f, 9.0f, 9.0f});
    CF_CHECK(cf_composing(ctx) == entry, "a run staged again is held again");

    /* A commit that arrived with no bytes left has no key to answer with, and the run that was
     * staged under a name nobody holds goes with the name - the numbers mean nothing once no
     * field is deciding them. */
    cf_mark_composition(ctx, CF_NO_NAME, held, (cf_rect){7.0f, 7.0f, 30.0f, 12.0f});
    CF_CHECK(cf_composing(ctx) == CF_NO_NAME, "a name that was not given ends the run");
    CF_CHECK(cf_composition_run(ctx).width == 0.0f, "and the numbers staged with no name go too");

    cf_ctx_free(ctx);
}

/*
 * The two things a context borrows are named, replaced and given back through the context's own
 * door, and a name handed to no context is thrown away rather than crashing: a host that walks
 * possible contexts cannot be the one that has to know which of them is real.
 */
static void a_borrowed_pair_is_named_through_the_context(void) {
    cf_ctx *ctx = cf_ctx_new((cf_ctx_config){.frame_bytes = 64u * 1024u});

    if (ctx == NULL) {
        CF_CHECK(false, "the context starts");
        return;
    }

    const cf_clipboard nowhere = {0};
    const cf_clipboard board = {0};
    /* Two design systems the page could be wearing, so "replaced" is something this case can
     * see rather than a claim about which theme the library ships with. */
    static const cf_theme plain = {0};
    static const cf_theme other = {0};

    CF_CHECK(cf_theme_of(ctx) == NULL, "a context starts with no design system named");
    CF_CHECK(cf_clipboard_of(ctx) == NULL, "and nowhere to send a copy");

    cf_use_theme(ctx, &plain);
    cf_use_clipboard(ctx, &board);
    CF_CHECK(cf_theme_of(ctx) == &plain, "the theme named is the theme answered");
    CF_CHECK(cf_clipboard_of(ctx) == &board, "and so is the board");

    cf_use_theme(ctx, &other);
    CF_CHECK(cf_theme_of(ctx) == &other, "naming a second theme replaces the first");

    cf_use_theme(NULL, &plain);
    cf_use_clipboard(NULL, &nowhere);
    CF_CHECK(cf_theme_of(ctx) == &other, "a name handed to no context leaves this one's");
    CF_CHECK(cf_clipboard_of(ctx) == &board, "and this one's board where it was");

    cf_use_theme(ctx, NULL);
    cf_use_clipboard(ctx, NULL);
    CF_CHECK(cf_theme_of(ctx) == NULL, "a named theme can be given back");
    CF_CHECK(cf_clipboard_of(ctx) == NULL, "and so can a named board");

    cf_ctx_free(ctx);
}

/*
 * The door for a host that does not want to know the context's size: a config names what the
 * page starts with, the context comes back cut from the heap the base layer owns, and every
 * field of the config is answered from the context rather than being remembered beside it.
 *
 * The frame the context serves is the real proof - the store, the interner and the arena all
 * have to have been started inside the block for a diff to answer a root, a key to open a
 * state block and a layout to hand out a box. And nothing the caller did not name is filled
 * in: a context that came back with someone else's bytes in it would report a box under every
 * point and a keyboard standing somewhere.
 */
static void a_context_created_from_a_config_answers_what_it_was_given(void) {
    static const cf_theme plain = {0};
    static const cf_clipboard board = {0};

    cf_ctx *ctx = cf_ctx_new((cf_ctx_config){
        .frame_bytes = 64u * 1024u, .theme = &plain, .clipboard = &board, .reduce_motion = true});

    CF_CHECK(ctx != NULL, "a config that names a capacity makes a context");

    if (ctx == NULL) {
        return;
    }

    CF_CHECK(cf_theme_of(ctx) == &plain,
             "the design system the config named is the one the page wears");
    CF_CHECK(cf_clipboard_of(ctx) == &board, "and so is the board the copy chords reach for");
    CF_CHECK(cf_reduces_motion(ctx), "and the ask for less motion stands from the first frame");

    CF_CHECK(cf_frame_root(ctx) == CF_NO_LINK, "a context that has diffed nothing names no root");
    CF_CHECK(cf_id_is_none(cf_hit_test(ctx, (cf_point){10.0f, 10.0f})),
             "and no point is over a box before a page has been declared");

    /* A whole frame through the pipeline, which is the only way to see that what the block was
     * filled with is a started context rather than the heap's leftovers. */
    cf_node kids[] = {sized(60.0f, 20.0f)};
    cf_node root = sized(200.0f, 100.0f);
    root.children = kids;
    root.child_count = 1u;

    cf_frame_begin(ctx);
    const cf_name clicks = cf_ctx_key(ctx, "clicks");
    uint32_t *held = cf_state(ctx, clicks, sizeof *held);
    CF_CHECK(held != NULL, "the interner and the state store inside the block both serve a frame");

    if (held != NULL) {
        *held = 3u;
    }

    const uint32_t answered = cf_diff(ctx, &root);
    cf_frame_layout(ctx, (cf_available){.width = CF_PX(200.0f), .height = CF_PX(100.0f)},
                    (cf_point){0.0f, 0.0f});

    const cf_rect *page = cf_frame_rect(ctx, answered);
    CF_CHECK(page != NULL && page->width == 200.0f,
             "and a page declared into it is laid out and answered like any other");

    /* The frame after, the block the key opened is still the page's own: the context the door
     * made retains across frames rather than being one frame's storage with a longer name. */
    cf_frame_begin(ctx);
    const uint32_t *again = cf_state(ctx, cf_ctx_key(ctx, "clicks"), sizeof *again);
    CF_CHECK(again != NULL && *again == 3u,
             "the state a created context opened outlives its frame");

    /* The capacity is the config's, not a number the door picked for itself. */
    cf_frame_begin(ctx);
    CF_CHECK(cf_frame_alloc(ctx, 32u * 1024u) != NULL, "the frame is as big as the config said");
    cf_frame_begin(ctx);
    CF_CHECK(cf_frame_alloc(ctx, 64u * 1024u + 1024u) == NULL,
             "and a page past the named size is refused at the same door as any other");

    cf_ctx_free(ctx);
}

/* The other end of the door: a host that decided nothing. The capacity is the library's own,
 * no design system styles the page, no board answers a copy, and the caret blinks - each one
 * the absence of the ask rather than an answer the config was made to give. */
static void a_context_from_a_config_of_nothing_is_a_valid_start(void) {
    cf_ctx *ctx = cf_ctx_new((cf_ctx_config){0});

    CF_CHECK(ctx != NULL, "a config of nothing still makes a context");

    if (ctx == NULL) {
        return;
    }

    CF_CHECK(cf_theme_of(ctx) == NULL, "no design system was named, so every box styles itself");
    CF_CHECK(cf_clipboard_of(ctx) == NULL, "no board was named, so a copy is asked for nowhere");
    CF_CHECK(!cf_reduces_motion(ctx), "and no motion was asked less of");

    cf_frame_begin(ctx);
    CF_CHECK(cf_frame_alloc(ctx, 4u * 1024u) != NULL,
             "the capacity the host did not name serves a frame");
    cf_frame_begin(ctx);
    CF_CHECK(cf_ctx_key(ctx, "page") != CF_NO_NAME, "and the page can name its boxes");

    cf_ctx_free(ctx);
}

/*
 * A row of a list is data rather than a word the build spelled, so its key is the
 * list's name beside the row's index. The state door takes that pair the way it
 * takes a name: the value holds its own block, its neighbours hold theirs, and the
 * bytes outlive the frame that wrote them.
 */
static void a_value_holds_a_block_of_its_own(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    const cf_name list = cf_ctx_key(ctx, "mail");
    const cf_name third = cf_item_key(list, 3u);

    cf_frame_begin(ctx);

    int *owner = cf_state(ctx, list, sizeof *owner);
    int *row = cf_state(ctx, third, sizeof *row);
    const int *again = cf_state(ctx, third, sizeof *again);

    CF_CHECK(owner != NULL && row != NULL, "the owner and one of its values are each served");
    CF_CHECK(row == again, "two requests under one value answer the same bytes");
    CF_CHECK(row != owner, "and a value is not a block holding its owner's bytes");

    if (row != NULL) {
        *row = 11;
    }
    if (owner != NULL) {
        *owner = 5;
    }

    cf_frame_begin(ctx);

    const int *kept = cf_state(ctx, third, sizeof *kept);
    int *fourth = cf_state(ctx, cf_item_key(list, 4u), sizeof *fourth);

    CF_CHECK(kept != NULL && *kept == 11, "the value's block carries what its frame wrote");
    CF_CHECK(fourth != NULL && *fourth == 0, "the row below it starts empty, not carrying it");
    CF_CHECK(cf_state(ctx, cf_item_key(CF_NO_NAME, 3u), sizeof *fourth) == NULL,
             "a value with no owner is refused at the same door as no name at all");

    /* The value's number is allowed to read as the owner's own - a list interned as
     * the first name and a row asked for by that same number - and a key is still a
     * whole value rather than one half of one compared on its own. */
    const cf_name shadow = cf_item_key(list, (uint32_t)list);
    const int *shadowed = cf_state(ctx, shadow, sizeof *shadowed);

    CF_CHECK(shadow != list, "a pair is never the number of the name it is under");
    CF_CHECK(shadowed != NULL && shadowed != owner,
             "and it is served its own block rather than its owner's");

    cf_ctx_free(ctx);
}

/*
 * The count of values a page walks through is not a count of names it owns: the pair
 * costs nothing to make and nothing to keep, so scrolling through five thousand rows
 * leaves the interner holding exactly what it held before the wheel was turned.
 */
static void walking_many_values_interns_nothing(void) {
    cf_ctx *ctx = context_of();

    if (ctx == NULL) {
        return;
    }

    const cf_name list = cf_ctx_key(ctx, "mail");
    const cf_mem_stats started = cf_memory_of(ctx);
    size_t held_peak = 0u;
    bool served = true;

    for (uint32_t round = 0u; round < 250u; ++round) {
        cf_frame_begin(ctx);

        for (uint32_t i = 0u; i < 20u; ++i) {
            if (cf_state(ctx, cf_item_key(list, round * 20u + i), 32u) == NULL) {
                served = false;
            }
        }

        const size_t held = cf_state_bytes(ctx);

        if (held > held_peak) {
            held_peak = held;
        }
    }

    const cf_mem_stats ended = cf_memory_of(ctx);

    CF_CHECK(served, "every value is served a block");
    CF_CHECK(ended.names == started.names, "five thousand values interned no text at all");
    CF_CHECK(held_peak <= 2u * 20u * 32u, "and no round held past the two still on screen");

    cf_ctx_free(ctx);
}

int main(void) {
    printf("node state\n");

    CF_RUN(a_requested_block_starts_zeroed);
    CF_RUN(the_same_key_answers_the_same_memory);
    CF_RUN(a_block_survives_rebuilds);
    CF_RUN(a_block_outlives_the_node_that_requested_it);
    CF_RUN(an_unrequested_block_retires);
    CF_RUN(a_grown_block_keeps_its_contents);
    CF_RUN(a_growth_that_moves_the_block_keeps_its_contents);
    CF_RUN(a_retired_block_returns_its_bytes);
    CF_RUN(state_does_not_accrue_as_a_page_runs);
    CF_RUN(a_block_larger_than_the_context_starts_with_is_served);
    CF_RUN(a_nameless_request_is_refused);
    CF_RUN(the_context_answers_its_own_key_and_frame_bytes);
    CF_RUN(the_frame_answers_its_root_its_box_and_its_claim);
    CF_RUN(a_borrowed_pair_is_named_through_the_context);
    CF_RUN(a_context_created_from_a_config_answers_what_it_was_given);
    CF_RUN(a_context_from_a_config_of_nothing_is_a_valid_start);
    CF_RUN(a_value_holds_a_block_of_its_own);
    CF_RUN(walking_many_values_interns_nothing);

    return CF_REPORT();
}
