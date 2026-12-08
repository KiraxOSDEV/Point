#include "../include/memory/slub.h"

#include <stdint.h>

#include "../include/memory/pmm.h"
#include "../include/graphics/text.h"

#define SLUB_MAGIC        0x42554C53u
#define SLUB_CACHE_COUNT  12u
#define SLUB_ALIGNMENT    16u

typedef struct slub_cache slub_cache_t;
typedef struct slub_slab slub_slab_t;

struct slub_slab {
    uint32_t magic;
    uint32_t inuse;
    uint32_t capacity;
    uint32_t in_partial;
    slub_cache_t *cache;
    void *freelist;
    slub_slab_t *next;
    slub_slab_t *prev;
};

struct slub_cache {
    uint32_t object_size;
    uint32_t objects_per_slab;
    uint32_t first_offset;
    uint32_t slab_count;
    uint64_t active_objects;
    uint64_t total_allocs;
    uint64_t total_frees;
    slub_slab_t *partial;
};

static const uint32_t cache_sizes[SLUB_CACHE_COUNT] = {
    16, 32, 48, 64, 96, 128, 192, 256, 384, 512, 768, 1024
};

static slub_cache_t caches[SLUB_CACHE_COUNT];
static volatile uint32_t slub_lock;
static uint64_t large_allocations;
static uint64_t large_active;
static uint8_t slub_ready;

static uint32_t align_size(uint32_t value) {
    return (value + SLUB_ALIGNMENT - 1) & ~(SLUB_ALIGNMENT - 1);
}

static void lock_slub(void) {
    while (__sync_lock_test_and_set(&slub_lock, 1)) {
        while (slub_lock != 0) {
            __asm__ volatile ("pause");
        }
    }
}

static void unlock_slub(void) {
    __sync_lock_release(&slub_lock);
}

static void partial_push(slub_cache_t *cache, slub_slab_t *slab) {
    slab->prev = 0;
    slab->next = cache->partial;
    if (cache->partial != 0) {
        cache->partial->prev = slab;
    }
    cache->partial = slab;
    slab->in_partial = 1;
}

static void partial_remove(slub_cache_t *cache, slub_slab_t *slab) {
    if (slab->prev != 0) {
        slab->prev->next = slab->next;
    } else {
        cache->partial = slab->next;
    }
    if (slab->next != 0) {
        slab->next->prev = slab->prev;
    }
    slab->next = 0;
    slab->prev = 0;
    slab->in_partial = 0;
}

static slub_cache_t *select_cache(uint64_t size) {
    for (uint32_t i = 0; i < SLUB_CACHE_COUNT; ++i) {
        if (size <= caches[i].object_size) {
            return &caches[i];
        }
    }
    return 0;
}

static slub_slab_t *slab_create(slub_cache_t *cache) {
    void *page = pmm_malloc(PAGE_SIZE);
    if (page == 0) {
        return 0;
    }

    slub_slab_t *slab = (slub_slab_t *)page;
    slab->magic = SLUB_MAGIC;
    slab->inuse = 0;
    slab->capacity = cache->objects_per_slab;
    slab->in_partial = 0;
    slab->cache = cache;
    slab->next = 0;
    slab->prev = 0;
    slab->freelist = 0;

    uint8_t *base = (uint8_t *)page + cache->first_offset;
    for (uint32_t i = cache->objects_per_slab; i > 0; --i) {
        void **object = (void **)(base + (uint64_t)(i - 1) * cache->object_size);
        *object = slab->freelist;
        slab->freelist = object;
    }

    ++cache->slab_count;
    partial_push(cache, slab);
    return slab;
}

static void slab_destroy(slub_cache_t *cache, slub_slab_t *slab) {
    if (slab->in_partial) {
        partial_remove(cache, slab);
    }
    slab->magic = 0;
    --cache->slab_count;
    pmm_free(slab);
}

static void zero_bytes(void *memory, uint64_t length) {
    volatile uint8_t *bytes = (volatile uint8_t *)memory;
    for (uint64_t i = 0; i < length; ++i) {
        bytes[i] = 0;
    }
}

void slub_init(void) {
    slub_lock = 0;
    large_allocations = 0;
    large_active = 0;

    const uint32_t header_size = align_size((uint32_t)sizeof(slub_slab_t));
    for (uint32_t i = 0; i < SLUB_CACHE_COUNT; ++i) {
        slub_cache_t *cache = &caches[i];
        cache->object_size = align_size(cache_sizes[i]);
        cache->first_offset = header_size;
        cache->objects_per_slab =
            ((uint32_t)PAGE_SIZE - header_size) / cache->object_size;
        cache->slab_count = 0;
        cache->active_objects = 0;
        cache->total_allocs = 0;
        cache->total_frees = 0;
        cache->partial = 0;
    }
    slub_ready = 1;
}

void *kmalloc(uint64_t size) {
    if (!slub_ready || size == 0) {
        return 0;
    }

    slub_cache_t *cache = select_cache(size);
    if (cache == 0) {
        void *large = pmm_malloc(size);
        if (large != 0) {
            lock_slub();
            ++large_allocations;
            ++large_active;
            unlock_slub();
        }
        return large;
    }

    lock_slub();
    slub_slab_t *slab = cache->partial;
    if (slab == 0) {
        slab = slab_create(cache);
        if (slab == 0) {
            unlock_slub();
            return 0;
        }
    }

    void *object = slab->freelist;
    slab->freelist = *(void **)object;
    ++slab->inuse;
    if (slab->inuse == slab->capacity) {
        partial_remove(cache, slab);
    }
    ++cache->active_objects;
    ++cache->total_allocs;
    unlock_slub();
    return object;
}

void *kzalloc(uint64_t size) {
    void *object = kmalloc(size);
    if (object == 0) {
        return 0;
    }
    if (size <= SLUB_MAX_OBJECT_SIZE) {
        zero_bytes(object, size);
    }
    return object;
}

void kfree(void *ptr) {
    if (!slub_ready || ptr == 0) {
        return;
    }

    const uint64_t address = (uint64_t)(uintptr_t)ptr;
    if ((address & (PAGE_SIZE - 1)) == 0) {
        if (pmm_free(ptr)) {
            lock_slub();
            if (large_active != 0) {
                --large_active;
            }
            unlock_slub();
        }
        return;
    }

    slub_slab_t *slab = (slub_slab_t *)(uintptr_t)(address & ~(PAGE_SIZE - 1));
    if (slab->magic != SLUB_MAGIC) {
        return;
    }

    lock_slub();
    slub_cache_t *cache = slab->cache;
    const uint64_t offset = address - (uint64_t)(uintptr_t)slab;
    if (slab->inuse == 0 || offset < cache->first_offset ||
        (offset - cache->first_offset) % cache->object_size != 0) {
        unlock_slub();
        return;
    }

    *(void **)ptr = slab->freelist;
    slab->freelist = ptr;
    const uint32_t was_full = slab->inuse == slab->capacity;
    --slab->inuse;
    --cache->active_objects;
    ++cache->total_frees;

    if (slab->inuse == 0) {
        if (!was_full && cache->partial != 0 &&
            (cache->partial != slab || slab->next != 0)) {
            slab_destroy(cache, slab);
        } else if (was_full) {
            partial_push(cache, slab);
        }
    } else if (was_full) {
        partial_push(cache, slab);
    }
    unlock_slub();
}

uint64_t slub_get_active_objects(void) {
    lock_slub();
    uint64_t total = large_active;
    for (uint32_t i = 0; i < SLUB_CACHE_COUNT; ++i) {
        total += caches[i].active_objects;
    }
    unlock_slub();
    return total;
}

uint64_t slub_get_slab_pages(void) {
    lock_slub();
    uint64_t total = 0;
    for (uint32_t i = 0; i < SLUB_CACHE_COUNT; ++i) {
        total += caches[i].slab_count;
    }
    unlock_slub();
    return total;
}

void slub_print_stats(void) {
    lock_slub();
    uint64_t pages = 0;
    uint64_t active = large_active;
    for (uint32_t i = 0; i < SLUB_CACHE_COUNT; ++i) {
        pages += caches[i].slab_count;
        active += caches[i].active_objects;
    }
    const uint64_t large_total = large_allocations;
    unlock_slub();

    text_write("SLUB: SLAB PAGES ");
    text_write_dec(pages);
    text_write(", ACTIVE OBJECTS ");
    text_write_dec(active);
    text_write(", LARGE ALLOCS ");
    text_write_dec(large_total);
    text_putc('\n');
}