#ifndef CFORM_NODE_INTERNAL_H
#define CFORM_NODE_INTERNAL_H

#include "cf/node.h"

/*
 * The frame a context starts with when its host named no capacity: a few hundred boxes'
 * worth of declarations, views and commands, which is what a host that has never measured
 * its own page wants. A page that needs more than this is refused whole rather than painted
 * in pieces, so the number is a starting point and not a limit - naming a bigger one is
 * what the config's field is for.
 */
#define CTX_FRAME_BYTES (256u * 1024u)

/*
 * The context itself, with the members nothing outside src/node reads or moves. The public header
 * says only that the type exists, so a field can be added, reordered or dropped here without
 * changing what a compiled caller means.
 *
 * The frame arena holds everything one frame builds and reads - the view the
 * diff hands cf_layout, the walk's scratch - and is emptied when the next
 * frame begins.
 *
 * The node store holds the retained tree across frames, its slots addressed
 * by cf_id, so an id held past a rebuild reads as absent rather than as
 * someone else's node. The state store holds one record per state block, and
 * each block is a heap allocation the record gives back when it retires: a
 * page that has been open for an hour holds the state it is using, not every
 * size it ever asked for.
 *
 * The pointer and keyboard state is held the same way, as generational ids
 * rather than slot bits: a slot the store recycles inherits nothing from the
 * interaction the node before it was having. The rects cf_frame_layout
 * writes live in the frame arena beside the view they were computed from.
 */
struct cf_ctx {
    cf_arena frame;
    cf_interner names;
    cf_store nodes;
    cf_store states;
    /* The design system cf_frame_resolve reads. Borrowed, never copied; a
     * build that styles every box itself leaves it NULL. cf_use_theme is the
     * only writer outside src/node. */
    const cf_theme *theme;
    /*
     * What a widget reaches when it is asked to move bytes out of the page: the
     * host's copy, cut and paste. NULL is a page with no such place to put them, which
     * a field answers by keeping its selection rather than by failing. Borrowed the way
     * the theme is, and for as long as the context reads it; cf_use_clipboard is the only
     * writer outside src/node.
     */
    const cf_clipboard *clipboard;
    /* The view cf_layout reads, rebuilt by every diff into the frame arena. */
    cf_tree layout;
    cf_id hover_id;
    cf_id press_id;
    cf_id capture_id;
    cf_id focus_id;
    /* The box the keyboard moved away from to get where it stands. The diff hands
     * the keyboard back to it when that box is retired, hidden or switched off, and
     * one box is all it remembers: after a hand-back the remembered box is the one
     * that just went, so a second death leaves the keyboard with nobody. */
    cf_id prior_id;
    uint32_t root_slot;
    uint32_t frame_id;
    /* The interval cf_frame_run was handed for the frame being run, and
     * whether the build running now asked for the next one. Both belong to
     * one frame: the begin of the next clears them. */
    float frame_seconds;
    bool frame_requested;
    /* The soonest a build wants to be looked at again, in seconds from the frame that
     * asked - the shortest of every ask made during it, since the page that needs
     * waking first is the page a late wake would show stale. A frame that named no
     * length leaves it at zero, which is the state no nameable ask can reach, and
     * cf_frame_deadline is the tagged read of it. The next begin clears it, the way
     * the frame ask is cleared. */
    float frame_deadline;
    /*
     * The caret's clock, one for the whole page rather than one per box: a platform's
     * caret blinks at a single rate and every caret on the screen moves together, so two
     * fields on one page disagreeing would read as a fault rather than as a style.
     * `caret_clock` counts the seconds run into the half it is in, and each half that
     * passes turns `caret_dark` over - the clock never grows, whatever the page does with
     * its idle time. A context that was only zeroed has a lit caret, which is what a
     * person who just typed expects to see.
     */
    float caret_clock;
    bool caret_dark;
    /* Whether a box reached for a caret during the frame being run. The ask to be woken
     * for the next half belongs to a page that has a caret to blink and to no other, and
     * like the frame ask it lives one frame. */
    bool caret_stood;
    /* Asked for by a build that wants the run over. Unlike the frame ask, which
     * the next begin wipes, this one stands: a page that has asked to close has
     * not un-asked by the frame after, and a host that reads it late must not
     * miss it. Only freeing the context puts it back. */
    bool quit_requested;
    /*
     * The keyboard's run an input method is still deciding, named by the field that is
     * holding it: the name is the claim, and no field shows a preedit the claim is not
     * pointing at. A move of the keyboard hands the claim back (a run the box never got to
     * commit is the previous box's to forget), and a field clears it when the method ends the
     * run or the person cancels it. The run's place inside its box is `composition_box`, in
     * logical points, and `composition_id` is the box that was standing when the claim was
     * taken: together they let a platform put its candidate window beside the text rather than
     * beside a caret the preedit has already pushed past it, and let the window follow a page
     * that scrolls under a run the method has not finished. The claim belongs to the keyboard
     * rather than to one frame, which is what `cf_frame_composition_rect` answers the shell
     * with.
     */
    cf_name composing;
    cf_rect composition_box;
    cf_id composition_id;
    /* The reason the last boundary refused since this frame began, or NULL.
     * Every message is a literal the library owns, so the answer outlives the
     * call that recorded it. */
    const char *rejection;
    bool layout_ready;
    /* Absolute rects, or nothing before cf_frame_layout ran this frame. */
    cf_rect *rects;
    /*
     * The key of a box a build asked to see before this frame had been measured, or CF_NO_NAME.
     * The layout pass at the end of that same frame brings it in, which is the first moment there
     * are numbers to measure it against: the ask is kept by key rather than by slot because the
     * diff running between the two is free to hand the slot to another box.
     */
    cf_name reveal_key;
    /*
     * The key of a box a widget asked to be handed the keyboard, kept until the diff that follows
     * has read the declaration that says whether it takes it. Held by key for the reason
     * `reveal_key` is: the reconciliation between the ask and the honour may land the box on
     * another slot, or not declare it at all. One ask is kept, and the next diff spends it -
     * honoured, or dropped because the box refused it - so an ask is answered by the frame after it
     * and never by one after that.
     */
    cf_name focus_key;
    /*
     * Whether the person on this page has asked for less motion. The engine cannot look it up -
     * a library reading an OS setting would be a dependency and a surprise - so the host that can
     * see one says so here: at the door cf_app_config opens, at the one cf_ctx_config opens, or
     * later with cf_set_reduce_motion. It is the page's standing rather than one frame's, so
     * nothing clears it but the setter.
     */
    bool reduce_motion;
};

/*
 * One retained node, addressed by store slot. Identity is the (depth, key)
 * pair - or, without a key, the ordinal under the parent - so depth strictly
 * increases along every parent chain and the root's parent is CF_NO_LINK: a
 * cycle would need a depth that does not increase, which this tree cannot
 * express.
 *
 * `ordinal` is the slot's place among the records that share its depth and
 * key, fixed when the slot joined the group: a declaration's n-th occurrence
 * meets the member with ordinal n, so duplicates keep the slots they kept
 * however the group grows.
 *
 * `touched` is the frame id of the last diff that claimed the slot. A slot
 * the current frame did not claim is dead or stale, and the store makes
 * removing either a no-op.
 *
 * `handlers` is the declaration's current pair, refreshed by every diff
 * that claims the slot and read by dispatch alone.
 *
 * `role` and `disabled` ride the same refresh: the theme resolver reads
 * them off the retained record after the diff, when the declaration that
 * stated them is already gone.
 *
 * `signature` hashes what the last claim declared - style, measure, handler
 * pointers, role, disabled, the child count, the announced role and
 * focusability, the live-region level, the boxes named as related and the grid
 * track arrays by value (a borrowed array whose in-place edits the style bytes
 * alone would miss) - so a diff sees a change without keeping the declaration. The announced words
 * are hashed by value too, because a build that assembles a name into one steady buffer every frame
 * changes the bytes without changing the pointer. `dirty` says this frame changed the node, by that
 * comparison or by hand, and lives until the next frame begins.
 */
typedef struct node_record {
    cf_name key;
    uint32_t depth;
    uint32_t parent;
    uint32_t child_first;
    uint32_t next_sibling;
    uint32_t subtree_size;
    uint32_t ordinal;
    uint32_t touched;
    uint32_t signature;
    bool dirty;
    cf_handlers handlers;
    cf_role role;
    bool disabled;
    /* Booked from the declaration for the bridge walk: what the box is called, in the
     * build's own UTF-8 bytes, borrowed for the frame that declared them the way the
     * measured text beside them is. */
    cf_access access;
    cf_string name;
    cf_string description;
    /* Booked from the declaration: the level a live region covers this box with, as the build
     * stated it. The walk inherits it downward, so only the region's own box carries a level here.
     */
    cf_announce announce;
    /* Booked from the declaration: the keys of the boxes this one is read with. They name boxes
     * rather than point at them, so the walk resolves them against the tree it is already in. */
    cf_name described_by;
    cf_name controls;
    /* Booked from the declaration: the keyboard reaches the boxes that say so,
     * and neither the role nor a handler is the question. */
    bool focusable;
    /* Booked from the declaration: a switch's own state, read by the resolver for the
     * theme's checked variant and by the bridge walk for the state it announces. */
    bool checked;
    /* Booked from the declaration: what the box says it holds, in the build's words. The walk
     * prefers these bytes to the text laid under the box, because a control that carries a
     * number is not carrying the sentence beside it. */
    cf_string value;
} node_record;

/* The record a store slot holds. Slots below the store's extent always
 * address memory; whether it belongs to a live node is the store's answer. */
static inline node_record *record_of(const cf_ctx *ctx, uint32_t slot) {
    return cf_store_at(&ctx->nodes, slot);
}

/* A slot whose record the store still hands out: one removed since the last
 * diff keeps its bytes until the arena dies, and answers no lookup. */
static inline bool slot_is_live(const cf_ctx *ctx, uint32_t slot) {
    return cf_store_get(&ctx->nodes, cf_store_id(&ctx->nodes, slot)) != NULL;
}

/*
 * The retained keyed members indexed by their full (depth, key, ordinal)
 * identity, rebuilt from the store at the start of every diff. An ordinal
 * is unique inside its (depth, key) group, so the triple names one record
 * and a take answers in one probe. The consumed count per (depth, key)
 * lives in its own probed array - a group with no members yet has no cell
 * to keep it on - and every take consumes one ordinal, hit or miss.
 */
typedef struct member_cell {
    cf_name key; /* CF_NO_NAME ends a probe */
    uint32_t depth;
    uint32_t ordinal;
    uint32_t slot;
} member_cell;

typedef struct match_table {
    uint32_t member_capacity;
    member_cell *members;
    uint32_t counter_capacity;
    uint32_t counter_used;
    cf_name *counter_keys; /* CF_NO_NAME ends a probe */
    uint32_t *counter_depths;
    uint32_t *counter_consumed;
} match_table;

/* Indexes every live keyed record. False when the frame arena cannot hold the
 * table, which leaves the frame without a tree. */
bool match_index(cf_ctx *ctx, match_table *table);

/*
 * The slot a declaration of this depth and key matches: the kept member whose
 * ordinal is the group's consumed count, or CF_NO_LINK - the caller then
 * claims a fresh member at that ordinal, which `out_ordinal` reports either
 * way.
 */
uint32_t match_take(cf_ctx *ctx, match_table *table, cf_name key, uint32_t depth,
                    uint32_t *out_ordinal);

/* One declared node resolved to the slot it keeps this frame, in preorder. */
typedef struct claim_entry {
    uint32_t slot;
    const cf_node *decl;
} claim_entry;

/*
 * Writes the structure the claimed declaration describes: sibling chains,
 * subtree sizes, the borrowed styles, and the compressed child rows
 * cf_layout reads. False when the frame arena cannot hold the view; the
 * frame then yields none.
 */
bool tree_rebuild(cf_ctx *ctx, const claim_entry *flat, uint32_t declared);

/*
 * Brings the box at this slot inside every scrolling pane above it, measured against the rects
 * the frame last laid out. The keyboard's walk calls it where it lands, and the layout pass
 * honours a reveal a build asked for with it. The rects have to exist: cf_reveal is the public
 * door that waits for them.
 */
void cf_reveal_slot(cf_ctx *ctx, uint32_t slot);

/*
 * Puts the keyboard back where it came from when the box holding it left the view -
 * retired, hidden or switched off - so a diff that ends a dialog does not end the
 * page's ability to answer a key. Called once the new view exists, because the
 * box's reachability is read from it.
 */
void cf_focus_repair(cf_ctx *ctx);

/*
 * The booked interaction state, read by this frame's array slot. The resolver walks every node of
 * the view and asks about each in turn, so it reads the state where it is held instead of turning
 * each slot into a reference on the way past; anyone outside the frame asks the public query by id.
 */
bool slot_hovered(const cf_ctx *ctx, uint32_t slot);
bool slot_pressed(const cf_ctx *ctx, uint32_t slot);
bool slot_focused(const cf_ctx *ctx, uint32_t slot);

/*
 * One state block, addressed by store slot. The block's bytes are the heap's and
 * the entry owns them: retiring the record hands the bytes back, and the store
 * gives the slot to the next request.
 */
typedef struct state_entry {
    cf_name key;
    void *block;
    size_t size;
    uint32_t touched;
} state_entry;

/* Drops every entry the frame that just ended did not request. */
void state_gc(cf_ctx *ctx);

/* Hands back every block the context dies holding. */
void state_free(cf_ctx *ctx);

/*
 * States why this frame could not be completed: the console reads it as it
 * happens, and `cf_error_message` answers it to the program that has to decide
 * what to draw instead. The message is a literal naming the refused request.
 */
void reject_frame(cf_ctx *ctx, const char *message);

#endif
