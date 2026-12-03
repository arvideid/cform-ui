#include "cf/node.h"

#include <string.h>

#include "node/internal.h"

/*
 * Fills a block the caller has already cut. It is private because the block's size is
 * this layer's business: cf_ctx_new is the only door, and the one context it makes is the
 * one this function is ever handed.
 */
static bool cf_ctx_init(cf_ctx *ctx, size_t frame_bytes) {
    if (ctx == NULL || frame_bytes == 0u) {
        return false;
    }

    *ctx = (cf_ctx){0};

    if (!cf_arena_init(&ctx->frame, frame_bytes)) {
        return false;
    }

    if (!cf_interner_init(&ctx->names, 0u)) {
        cf_arena_free(&ctx->frame);
        *ctx = (cf_ctx){0};
        return false;
    }

    if (!cf_store_init(&ctx->nodes, sizeof(node_record), 0u)) {
        cf_interner_free(&ctx->names);
        cf_arena_free(&ctx->frame);
        *ctx = (cf_ctx){0};
        return false;
    }

    if (!cf_store_init(&ctx->states, sizeof(state_entry), 0u)) {
        cf_store_free(&ctx->nodes);
        cf_interner_free(&ctx->names);
        cf_arena_free(&ctx->frame);
        *ctx = (cf_ctx){0};
        return false;
    }

    /* An id of zeroed bytes is a valid slot; the interaction state starts
     * naming nothing. */
    ctx->hover_id = CF_NO_ID;
    ctx->press_id = CF_NO_ID;
    ctx->capture_id = CF_NO_ID;
    ctx->focus_id = CF_NO_ID;
    ctx->prior_id = CF_NO_ID;

    return true;
}

cf_ctx *cf_ctx_new(cf_ctx_config config) {
    cf_ctx *ctx = cf_alloc_block(sizeof *ctx);

    if (ctx == NULL) {
        cf_logf(CF_LOG_CORE, "node: the heap refused a context");
        return NULL;
    }

    const size_t frame_bytes = config.frame_bytes != 0u ? config.frame_bytes : CTX_FRAME_BYTES;

    if (!cf_ctx_init(ctx, frame_bytes)) {
        /* The refusal already zeroed the storage, so nothing is left holding a half-started
         * arena whose bytes this call never took back. */
        cf_free_block(ctx);
        return NULL;
    }

    /* After the init, which zeroes the storage and would wipe anything set beside it. */
    ctx->theme = config.theme;
    ctx->clipboard = config.clipboard;
    cf_set_reduce_motion(ctx, config.reduce_motion);

    return ctx;
}

void cf_ctx_free(cf_ctx *ctx) {
    if (ctx == NULL) {
        return;
    }

    /* The blocks outlive the store that indexes them, so they go first: after
     * cf_store_free the records are gone and nothing remembers them. */
    state_free(ctx);
    cf_store_free(&ctx->states);
    cf_store_free(&ctx->nodes);
    cf_interner_free(&ctx->names);
    cf_arena_free(&ctx->frame);
    *ctx = (cf_ctx){0};

    /* Last, because writing to freed memory is not giving it back. */
    cf_free_block(ctx);
}

cf_mem_stats cf_memory_of(const cf_ctx *ctx) {
    cf_mem_stats stats = {0};

    if (ctx == NULL) {
        return stats;
    }

    stats.frame = ctx->frame.used;
    stats.frame_peak = ctx->frame.peak;
    stats.names = cf_interner_bytes(&ctx->names);
    stats.nodes = cf_store_bytes(&ctx->nodes);
    stats.states = cf_store_bytes(&ctx->states);

    return stats;
}

size_t cf_live_nodes(const cf_ctx *ctx) {
    return ctx == NULL ? 0u : ctx->nodes.alive;
}

void cf_frame_begin(cf_ctx *ctx) {
    if (ctx == NULL) {
        return;
    }

    cf_arena_clear(&ctx->frame);
    ctx->frame_id++;
    state_gc(ctx);
    ctx->layout_ready = false;
    /* The frame's own answers start fresh: no interval until the run states one, no
     * ask and no deadline until a build makes one, and no caret until a box reaches for
     * one. The clock itself is not frame state - it is the page's, and it turns between
     * frames rather than at them. */
    ctx->frame_seconds = 0.0f;
    ctx->frame_requested = false;
    ctx->frame_deadline = 0.0f;
    ctx->caret_stood = false;
    /* A refusal belongs to the frame that made it; the rects lived in the
     * arena just cleared. */
    ctx->rejection = NULL;
    ctx->rects = NULL;
    /* So does an ask: a build that wanted a box seen and never got a layout pass
     * for it is not owed a move two frames later. */
    ctx->reveal_key = CF_NO_NAME;

    /* The keyboard's ask is deliberately not cleared here. A build's reveal is made mid-frame and
     * is worthless if the frame never measured anything, so the next frame begins by dropping it;
     * a widget's hand-off is made while the events are being pumped, which is before the run that
     * can honour it, so clearing it on the way in would lose the only ask this field ever carries.
     * It is spent by `cf_focus_repair` at the end of the next diff instead - honoured or dropped -
     * so it still cannot move the keyboard a frame later than the page that asked.
     */

    /* The dirty bits answer one frame's changes; the coming build's diff
     * sets them again where the declaration moved. */
    for (uint32_t slot = 0; slot < ctx->nodes.extent; ++slot) {
        record_of(ctx, slot)->dirty = false;
    }
}

cf_name cf_ctx_key(cf_ctx *ctx, const char *chars) {
    if (ctx == NULL || chars == NULL || chars[0] == '\0') {
        return CF_NO_NAME;
    }

    return cf_intern_text(&ctx->names, chars);
}

void *cf_frame_alloc(cf_ctx *ctx, size_t size) {
    if (ctx == NULL) {
        return NULL;
    }

    return cf_alloc(&ctx->frame, size);
}

const cf_tree *cf_frame_tree(const cf_ctx *ctx) {
    if (ctx == NULL || !ctx->layout_ready) {
        return NULL;
    }

    return &ctx->layout;
}

uint32_t cf_frame_root(const cf_ctx *ctx) {
    if (ctx == NULL || !ctx->layout_ready) {
        return CF_NO_LINK;
    }

    return ctx->root_slot;
}

const cf_rect *cf_frame_rect(const cf_ctx *ctx, uint32_t slot) {
    if (ctx == NULL || ctx->rects == NULL || slot >= ctx->layout.node_count) {
        return NULL;
    }

    return &ctx->rects[slot];
}

uint32_t cf_slot_named(const cf_ctx *ctx, cf_name name) {
    if (ctx == NULL || name == CF_NO_NAME) {
        return CF_NO_LINK;
    }

    /* The store, not this frame's view: a build asks while it is still declaring, and the boxes
     * it can name are the ones the frame before it left behind. A slot the store has let go is
     * not answered even though its bytes are still addressable, so a key from a page nobody is
     * showing reads as absent rather than as a slot someone else now holds. */
    for (uint32_t slot = 0u; slot < ctx->nodes.extent; ++slot) {
        const node_record *record = record_of(ctx, slot);

        if (record != NULL && record->key == name && slot_is_live(ctx, slot)) {
            return slot;
        }
    }

    return CF_NO_LINK;
}

void cf_use_theme(cf_ctx *ctx, const cf_theme *theme) {
    if (ctx == NULL) {
        return;
    }

    ctx->theme = theme;
}

void cf_use_clipboard(cf_ctx *ctx, const cf_clipboard *clipboard) {
    if (ctx == NULL) {
        return;
    }

    ctx->clipboard = clipboard;
}

const cf_theme *cf_theme_of(const cf_ctx *ctx) {
    return ctx == NULL ? NULL : ctx->theme;
}

const cf_clipboard *cf_clipboard_of(const cf_ctx *ctx) {
    return ctx == NULL ? NULL : ctx->clipboard;
}

void cf_set_reduce_motion(cf_ctx *ctx, bool reduce) {
    if (ctx == NULL) {
        return;
    }

    ctx->reduce_motion = reduce;

    if (reduce) {
        /* A mark caught mid-blink is put back rather than left away: the ask was for less motion,
         * not for a caret that has disappeared, and the half the clock had already run belongs to
         * the motion nobody is asking for any more. */
        ctx->caret_clock = 0.0f;
        ctx->caret_dark = false;
    }
}

bool cf_reduces_motion(const cf_ctx *ctx) {
    return ctx != NULL && ctx->reduce_motion;
}

void cf_frame_layout(cf_ctx *ctx, cf_available available, cf_point origin) {
    if (ctx == NULL || !ctx->layout_ready || ctx->root_slot == CF_NO_LINK) {
        return;
    }

    /* One rect per store slot. The array is zeroed before cf_layout writes
     * into it because a scratch refusal inside a container leaves the subtrees
     * under it unwritten, and a paint or an input walk reading a stale rect
     * would otherwise reach whatever the last frame had there. A zeroed
     * cf_rect is a valid empty box - it paints nothing and hits nothing - so
     * an incomplete pass still answers with a walk the caller can use. */
    cf_rect *rects = cf_alloc(&ctx->frame, ctx->layout.node_count * sizeof *rects);

    if (rects == NULL) {
        reject_frame(ctx, "the frame arena could not hold the layout rects");
        return;
    }

    memset(rects, 0, ctx->layout.node_count * sizeof *rects);
    cf_layout(&ctx->frame, &ctx->layout, ctx->root_slot, available, origin, rects);

    /* A walk that bailed out below a container wrote its own rect and left
     * the descendants at zero: safe to render but not a full answer. Refuse
     * the frame so cf_paint sees a NULL rect array (its documented no-op),
     * cf_hit_test refuses every point, and the shell's error message names
     * what happened. */
    if (ctx->frame.exhausted) {
        reject_frame(ctx, "scratch refused the layout pass");
        return;
    }

    ctx->rects = rects;

    /* The first moment this frame's boxes have places to be, which is when a reveal asked for
     * during the build can be measured. Finding the box by key rather than holding the slot is
     * what makes this safe: the diff between the ask and here may have moved it. */
    if (ctx->reveal_key != CF_NO_NAME) {
        const uint32_t asked = cf_slot_named(ctx, ctx->reveal_key);
        ctx->reveal_key = CF_NO_NAME;

        if (asked != CF_NO_LINK) {
            cf_reveal_slot(ctx, asked);
        }
    }
}

const char *cf_error_message(const cf_ctx *ctx) {
    return ctx == NULL ? NULL : ctx->rejection;
}

void reject_frame(cf_ctx *ctx, const char *message) {
    ctx->rejection = message;
    cf_logf(CF_LOG_CORE, "node: %s", message);
}

bool cf_dirty(const cf_ctx *ctx, uint32_t slot) {
    if (ctx == NULL) {
        return false;
    }

    const node_record *record = cf_store_get(&ctx->nodes, cf_store_id(&ctx->nodes, slot));

    return record != NULL && record->dirty;
}

/* Marks the subtree under the slot; records cannot cycle, so the walk
 * visits each descendant once. */
static void dirty_walk(cf_ctx *ctx, uint32_t slot) {
    node_record *record = record_of(ctx, slot);

    record->dirty = true;

    for (uint32_t child = record->child_first; child != CF_NO_LINK;
         child = record_of(ctx, child)->next_sibling) {
        dirty_walk(ctx, child);
    }
}

void cf_dirty_subtree(cf_ctx *ctx, uint32_t slot) {
    if (ctx == NULL || cf_store_get(&ctx->nodes, cf_store_id(&ctx->nodes, slot)) == NULL) {
        return;
    }

    dirty_walk(ctx, slot);
}
