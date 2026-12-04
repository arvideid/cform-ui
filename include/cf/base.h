#ifndef CF_BASE_H
#define CF_BASE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cf/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * A public symbol a caller should stop reaching for. The mark is a promise
 * rather than a hint: a deprecated symbol stays for one MAJOR and is named in
 * that release's notes, so a caller has a build that warns before a build that
 * fails. The spelling is the compiler's; the message a caller writes after it
 * says what to call instead.
 */
#if defined(_MSC_VER)
#define CF_DEPRECATED __declspec(deprecated)
#elif defined(__has_attribute)
#if __has_attribute(deprecated)
#define CF_DEPRECATED __attribute__((deprecated))
#else
#define CF_DEPRECATED
#endif
#else
#define CF_DEPRECATED
#endif

/*
 * Bump allocator. Everything the engine builds per frame comes from an arena
 * that is cleared, not freed, so a frame's memory cost is its high-water mark
 * and the reset itself is the only deallocation step.
 *
 * `exhausted` flips the first time a request cannot be served. A caller that
 * can complete partial work from a refused allocation still leaves the flag
 * standing, so the frame above it can decide whether the result is safe to
 * present - cf_frame_layout refuses the whole pass when a walk bailed out
 * midway, because a half-laid-out view would otherwise hand paint and hit
 * geometry only some of it wrote.
 */
typedef struct cf_arena {
    uint8_t *memory;
    size_t capacity;
    size_t used;
    size_t peak;
    bool exhausted;
} cf_arena;

bool cf_arena_init(cf_arena *arena, size_t capacity);
void cf_arena_clear(cf_arena *arena);
void cf_arena_free(cf_arena *arena);

/* NULL when the request does not fit; the caller decides what that means. */
void *cf_alloc(cf_arena *arena, size_t size);

/*
 * Recursion uses the arena as a stack: a mark remembers where a call began, so
 * its scratch can be handed back once it returns while anything still live
 * above it stays put. Rewinds must happen in the reverse order of the marks,
 * which is what a call that marks, recurses and rewinds does by construction.
 */
size_t cf_arena_mark(const cf_arena *arena);
void cf_arena_rewind(cf_arena *arena, size_t mark);

/*
 * Bytes a caller owns until it hands them back. An arena serves what dies with
 * the frame that built it; anything that outlives one - a state block a build
 * keeps asking for, a name the interner holds - needs an allocation that can be
 * released, and this is the only seam in the tree that asks the heap for it.
 */
void *cf_alloc_block(size_t size);

/*
 * The block at `size` bytes, the `held` it carried kept and the rest zeroed, so
 * a grown block is still a valid start. NULL leaves the original whole and still
 * the caller's.
 */
void *cf_resize_block(void *block, size_t held, size_t size);
void cf_free_block(void *block);

/*
 * Fixed-stride slots addressed by cf_id, growing by capacity doubling so no
 * element is ever relocated one at a time. Element pointers are invalidated by
 * the next cf_store_add — hold cf_id, not void *.
 */
typedef struct cf_store {
    size_t element_size;
    size_t capacity;
    size_t extent;
    size_t alive;
    uint32_t free_head;
    uint8_t *elements;
    uint32_t *generations;
    uint32_t *next_free;
    bool *live;
} cf_store;

bool cf_store_init(cf_store *store, size_t element_size, size_t initial_capacity);
void cf_store_free(cf_store *store);

/* out_id is CF_NO_ID when the store cannot grow. */
void *cf_store_add(cf_store *store, cf_id *out_id);

/* NULL for a slot that is free, recycled or never was. */
void *cf_store_get(const cf_store *store, cf_id id);
void cf_store_remove(cf_store *store, cf_id id);

/* Iteration walks live slots in index order; live[] is the predicate. */
void *cf_store_at(const cf_store *store, size_t slot);
cf_id cf_store_id(const cf_store *store, size_t slot);

/* Bytes owned by the store's four parallel arrays: retired slots still cost
 * them, so the number a caller watches for a plateau across a long session. */
size_t cf_store_bytes(const cf_store *store);

uint32_t cf_hash_bytes(const void *bytes, size_t length);

/*
 * FNV-1a continued from a seed, so several buffers fold into one identity
 * without staging a concatenation. Folding nothing (NULL, or zero length)
 * returns the seed unchanged; cf_hash_bytes is the seed-from-basis case.
 */
uint32_t cf_hash_fold(uint32_t seed, const void *bytes, size_t length);

/*
 * Identity by value. A name is what the tree matches a box on, what cf_state
 * hands a block back under, and what a scroll offset, a tween and a composition
 * are held by. Two kinds exist, and every door takes either: an interned
 * string's index, or the pair cf_item_key composes from an owner and one of its
 * values. A name survives the caller rebuilding its string - the
 * pointer-identity key it replaces silently missed on every rebuild - and an
 * item key survives the value it names never being spelled out at all.
 *
 * Zero names nothing and the interner issues names from one, so a zeroed
 * structure holds no key. Names stay inside the range a uint32 can count, and an
 * item key always sets a bit above it, so the two kinds never read as each
 * other and neither is ever mistaken for the other's bytes.
 */
typedef uint64_t cf_name;

#define CF_NO_NAME 0u

/*
 * The key of one value inside one owner: the row of a list, the entry of a
 * table, whatever a build can name by number rather than by text. Composing it
 * costs nothing and retains nothing, so a virtualized list that walks a
 * thousand data items keys a thousand boxes without minting a thousand strings
 * the interner would own until it was destroyed.
 *
 * `owner` is the key of the box that holds the values - a list's own name - and
 * `item` is whichever number the build uses to tell two of them apart. CF_NO_NAME
 * answers an owner that names nothing, because a value with nobody holding it is
 * not an identity any frame could find again.
 */
cf_name cf_item_key(cf_name owner, uint32_t item);

/*
 * buckets[] and chains[] both hold a storage index + 1, and 0 ends a chain. An
 * interned name is one above the index that holds it, so doubling the table or
 * rehashing the buckets never invalidates one a caller is holding. The storage
 * stays counted in uint32s whatever a key can name, which is why the interner
 * refuses a name it could not still reach rather than issuing a wide one.
 */
typedef struct cf_interner {
    cf_string *texts;
    uint32_t *buckets;
    uint32_t *chains;
    size_t count;
    size_t capacity;
    size_t bucket_count;
} cf_interner;

bool cf_interner_init(cf_interner *interner, size_t initial_capacity);
void cf_interner_free(cf_interner *interner);

/* CF_NO_NAME if the bytes could not be copied. */
cf_name cf_intern(cf_interner *interner, cf_string text);
cf_name cf_intern_text(cf_interner *interner, const char *chars);

/* The bytes an interned name was made from. A key cf_item_key composed names no
 * text, so it answers empty - as does a name this table never issued. */
cf_string cf_interned(const cf_interner *interner, cf_name name);

/* Bytes the interner owns until destruction: every issued name's characters
 * plus the arrays that index them. State GC does not reclaim these, so a
 * caller measuring a plateau pays for them alongside cf_state_bytes. */
size_t cf_interner_bytes(const cf_interner *interner);

cf_string cf_string_of(const char *chars);

typedef enum cf_log_channel {
    CF_LOG_CORE,
    CF_LOG_LAYOUT,
    CF_LOG_TEXT,
    CF_LOG_PAINT,
    CF_LOG_ASSET,
    CF_LOG_BACKEND
} cf_log_channel;

typedef void (*cf_log_sink)(cf_log_channel channel, const char *message, void *user_data);

/* A NULL sink silences everything; the library never formats into the void. */
void cf_log_install(cf_log_sink sink, void *user_data);
void cf_logf(cf_log_channel channel, const char *format, ...);

#ifdef __cplusplus
}
#endif
#endif
