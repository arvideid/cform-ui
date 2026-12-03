#include "cf/node.h"

#include "node/internal.h"

/*
 * The states booked on the context, read by slot. A disabled box keeps its
 * bit whatever the pointer is doing - the resolver's variant order lets the
 * disabled paint win, so the states below it are still read, not masked.
 * The switch a box carries is booked on the record rather than the pointer:
 * it is what the build stated, not something the device is doing to it.
 */
static uint32_t interact_of(const cf_ctx *ctx, const node_record *record, uint32_t slot) {
    uint32_t states = CF_INTERACT_NONE;

    if (record->disabled) {
        states |= (uint32_t)CF_INTERACT_DISABLED;
    }

    if (record->checked) {
        states |= (uint32_t)CF_INTERACT_CHECKED;
    }

    if (slot_hovered(ctx, slot)) {
        states |= (uint32_t)CF_INTERACT_HOVERED;
    }

    if (slot_pressed(ctx, slot)) {
        states |= (uint32_t)CF_INTERACT_PRESSED;
    }

    if (slot_focused(ctx, slot)) {
        states |= (uint32_t)CF_INTERACT_FOCUSED;
    }

    return states;
}

void cf_frame_resolve(cf_ctx *ctx) {
    if (ctx == NULL || ctx->theme == NULL || ctx->layout.styles == NULL) {
        return;
    }

    /* The view's styles are the layout engine's read-only borrow; the
     * resolver is the writer that runs between the diff and the layout, so
     * it takes the one mutable look at the array tree.c filled. */
    cf_style *const styles = (cf_style *)ctx->layout.styles;

    /* Slots the current frame did not claim hold no node: their view styles
     * are stale bytes the resolver must leave alone. */
    const uint32_t extent = (uint32_t)ctx->nodes.extent;

    for (uint32_t slot = 0u; slot < extent; ++slot) {
        const node_record *record = record_of(ctx, slot);

        if (record->touched != ctx->frame_id || record->role == CF_ROLE_NONE) {
            continue;
        }

        const uint32_t states = interact_of(ctx, record, slot);

        styles[slot] = cf_style_varied(styles[slot], &ctx->theme->variants[record->role], states);

        /* A theme states a caret colour for the box holding the keyboard and for no other,
         * so the colour is the fact that a caret belongs on this frame's stream. Half of
         * each blink period takes it back off: the paint's one gate on drawing it is this
         * slot being stated, and nothing else reads it - the offsets the caret stands at
         * stay in the box's own content, where the scroll, the selection band and the
         * words an accessibility tree speaks all read them whether it is lit or not. */
        if (styles[slot].caret.present) {
            ctx->caret_stood = true;

            if (ctx->caret_dark) {
                styles[slot].caret = (cf_opt_color){0};
            }
        }
    }
}
