#include <stdlib.h>
#include <string.h>

#include "cf/base.h"

#define INTERNER_LOAD_FACTOR_PERCENT 70

/* Roughly the number of distinct property and node names one screen uses, so a
 * typical UI never pays for the first doubling. */
#define INTERNER_INITIAL_CAPACITY 64

/* The first number an item key holds, and one past the last name this can
 * issue: the two kinds of key therefore never read as each other. */
#define ITEM_NAME_LIMIT 0x100000000ull

/* Marks a lookup that started at the bucket head; the storage indices it
 * walks from there begin at zero, so none of them can double as the mark. */
#define NO_PREVIOUS SIZE_MAX

static bool text_equal(cf_string stored, cf_string other) {
    if (stored.length != other.length) {
        return false;
    }
    if (stored.length == 0) {
        return true;
    }

    return memcmp(stored.chars, other.chars, other.length) == 0;
}

cf_string cf_string_of(const char *chars) {
    if (chars == NULL) {
        return (cf_string){0};
    }

    return (cf_string){.chars = chars, .length = (uint32_t)strlen(chars)};
}

static bool interned_reserve(cf_interner *interner, size_t needed) {
    cf_string *texts = realloc(interner->texts, needed * sizeof *interner->texts);
    if (texts == NULL) {
        return false;
    }
    interner->texts = texts;

    uint32_t *chains = realloc(interner->chains, needed * sizeof *interner->chains);
    if (chains == NULL) {
        return false;
    }
    interner->chains = chains;

    interner->capacity = needed;
    return true;
}

/*
 * Bucket count never affects correctness — a full chain still resolves by
 * value — so a failed allocation here leaves the table deep but valid.
 */
static void interned_rehash(cf_interner *interner, size_t bucket_count) {
    uint32_t *buckets = calloc(bucket_count, sizeof *buckets);
    if (buckets == NULL) {
        return;
    }

    for (size_t index = 0; index < interner->count; ++index) {
        const uint32_t hash =
            cf_hash_bytes(interner->texts[index].chars, interner->texts[index].length);
        uint32_t *slot = &buckets[hash % bucket_count];

        interner->chains[index] = *slot;
        *slot = (uint32_t)(index + 1u);
    }

    free(interner->buckets);
    interner->buckets = buckets;
    interner->bucket_count = bucket_count;
}

bool cf_interner_init(cf_interner *interner, size_t initial_capacity) {
    if (interner == NULL) {
        return false;
    }

    *interner = (cf_interner){0};

    const size_t capacity = initial_capacity == 0 ? INTERNER_INITIAL_CAPACITY : initial_capacity;
    interner->texts = calloc(capacity, sizeof *interner->texts);
    interner->chains = calloc(capacity, sizeof *interner->chains);
    interner->buckets = calloc(capacity, sizeof *interner->buckets);

    if (interner->texts == NULL || interner->chains == NULL || interner->buckets == NULL) {
        cf_interner_free(interner);
        return false;
    }

    interner->capacity = capacity;
    interner->bucket_count = capacity;

    return true;
}

void cf_interner_free(cf_interner *interner) {
    if (interner == NULL) {
        return;
    }

    for (size_t index = 0; index < interner->count; ++index) {
        free((void *)interner->texts[index].chars);
    }

    free(interner->texts);
    free(interner->chains);
    free(interner->buckets);
    *interner = (cf_interner){0};
}

cf_name cf_intern(cf_interner *interner, cf_string text) {
    if (interner == NULL || interner->buckets == NULL || text.chars == NULL) {
        return CF_NO_NAME;
    }

    const uint32_t hash = cf_hash_bytes(text.chars, text.length);
    const size_t head = hash % interner->bucket_count;

    size_t previous = NO_PREVIOUS;
    uint32_t *link = &interner->buckets[head];

    while (*link != 0u) {
        const size_t existing = *link - 1u;
        if (text_equal(interner->texts[existing], text)) {
            return (cf_name)existing + 1u;
        }
        previous = existing;
        link = &interner->chains[existing];
    }

    /* A name is one above the storage index that holds it, and an item key
     * begins at the first number past a uint32, so the last name the table can
     * issue is the one below that range. Beyond it the two kinds would start
     * reading as each other, which is a refusal rather than a collision. */
    if (interner->count >= ITEM_NAME_LIMIT) {
        return CF_NO_NAME;
    }

    if (interner->count == interner->capacity &&
        !interned_reserve(interner, interner->capacity * 2)) {
        return CF_NO_NAME;
    }

    char *owned = malloc(text.length + 1u);
    if (owned == NULL) {
        return CF_NO_NAME;
    }

    memcpy(owned, text.chars, text.length);
    owned[text.length] = '\0';

    const size_t fresh = interner->count;
    interner->texts[fresh] = (cf_string){.chars = owned, .length = text.length};
    interner->chains[fresh] = 0u;
    interner->count++;

    /* The doubling above moved the chain array, so the tail of the chain is
     * found again by index rather than through the pointer held before it. */
    uint32_t *slot =
        previous == NO_PREVIOUS ? &interner->buckets[head] : &interner->chains[previous];
    *slot = (uint32_t)(fresh + 1u);

    if (interner->count * 100u > interner->bucket_count * INTERNER_LOAD_FACTOR_PERCENT) {
        interned_rehash(interner, interner->bucket_count * 2);
    }

    /* The storage indexes names from zero, so the name a caller holds sits
     * one above its storage index and zero stays free to name nothing. */
    return (cf_name)fresh + 1u;
}

cf_name cf_item_key(cf_name owner, uint32_t item) {
    if (owner == CF_NO_NAME || owner >= ITEM_NAME_LIMIT) {
        return CF_NO_NAME;
    }

    /* The owner is an interned name, so it fits under the shift and every key
     * this returns sits at or above the range the interner can reach: the pair
     * is exact, needs no table, and no two owners share a value. */
    return ((cf_name)owner << 32) | item;
}

cf_name cf_intern_text(cf_interner *interner, const char *chars) {
    return cf_intern(interner, cf_string_of(chars));
}

cf_string cf_interned(const cf_interner *interner, cf_name name) {
    if (interner == NULL || name == CF_NO_NAME || name - 1u >= interner->count) {
        return (cf_string){0};
    }

    return interner->texts[name - 1u];
}

size_t cf_interner_bytes(const cf_interner *interner) {
    if (interner == NULL) {
        return 0u;
    }

    /* Every issued name owns a copy of its bytes until the interner is
     * destroyed, and the three parallel arrays grow with it. A long session
     * that churns fresh names pays for all of them, so a caller watching for
     * a plateau has to include this alongside cf_state_bytes. */
    size_t owned_text = 0u;

    for (size_t i = 0u; i < interner->count; ++i) {
        owned_text += interner->texts[i].length + 1u;
    }

    const size_t arrays = interner->capacity * (sizeof(cf_string) + sizeof(uint32_t)) +
                          interner->bucket_count * sizeof(uint32_t);

    return owned_text + arrays;
}
