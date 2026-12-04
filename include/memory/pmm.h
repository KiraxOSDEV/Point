#ifndef POINT_MEMORY_PMM_H
#define POINT_MEMORY_PMM_H

#include <stdint.h>

/* Stage 2 stores the E820 map below 4 GiB, where the boot tables map it. */
#define MMAP_ADDR               0x1000u
#define MMAP_COUNT_ADDR         0x051Cu
#define MMAP_MAX_ENTRIES        128u

#define PAGE_SIZE               4096ull
#define HEAP_START              0x100000ull
#define PMM_INITIAL_MAP_LIMIT   0x100000000ull
#define PMM_IDENTITY_MAP_LIMIT  (1ull << 47)

#define MMAP_TYPE_USABLE        1u
#define MMAP_TYPE_RESERVED      2u
#define MMAP_TYPE_ACPI_RECLAIMABLE 3u
#define MMAP_TYPE_ACPI_NVS      4u
#define MMAP_TYPE_BAD           5u

typedef struct __attribute__((packed)) {
    uint64_t base_addr;
    uint64_t length;
    uint32_t type;
    uint32_t extended_attributes;
} mmap_entry_t;

typedef struct {
    uint32_t count;
    mmap_entry_t *entries;
} memory_map_t;

/* Allocations are page-aligned, contiguous, identity-mapped and zero-filled. */
memory_map_t get_mmap(void);
void init_pmm(void);
void pmm_map_high_memory(void);
void *pmm_malloc(uint64_t size);
void *pmm_calloc(uint64_t size);
void pmm_free(void *ptr);
void pmm_print_stats(void);
void pmm_defragment(void);
uint64_t pmm_get_total_memory(void);
uint64_t pmm_get_free_memory(void);
uint64_t pmm_get_used_memory(void);
uint64_t pmm_get_unmapped_memory(void);
uint64_t pmm_get_phys_addr(const void *ptr);

#endif
