#include "../../include/memory/pmm.h"

#include <stdint.h>

#include "../../drivers/graphics/text.h"

#define PMM_MAX_FREE_REGIONS 2048u
#define PMM_MAX_ALLOCATIONS  2048u
#define PMM_PML4_ADDR        0x70000ull
#define PMM_LARGE_PAGE_SIZE  (2ull * 1024ull * 1024ull)
#define PAGE_PRESENT         0x001ull
#define PAGE_WRITABLE        0x002ull
#define PAGE_LARGE           0x080ull
#define PAGE_ADDRESS_MASK    0x000FFFFFFFFFF000ull

typedef struct {
    uint64_t base;
    uint64_t length;
} pmm_region_t;

typedef struct {
    uint64_t base;
    uint64_t length;
    uint8_t active;
} pmm_allocation_t;

static memory_map_t memory_map;
static pmm_region_t free_regions[PMM_MAX_FREE_REGIONS];
static pmm_allocation_t allocations[PMM_MAX_ALLOCATIONS];
static uint32_t free_region_count;
static uint32_t allocation_count;
static uint64_t total_memory;
static uint64_t used_memory;
static uint64_t unmapped_memory;
static uint64_t physical_map_limit;
static volatile uint32_t pmm_lock;

extern uint8_t __stage3_start[];
extern uint8_t __bss_end[];

static uint64_t align_up(uint64_t value) {
    if (value > UINT64_MAX - (PAGE_SIZE - 1)) {
        return UINT64_MAX;
    }
    return (value + PAGE_SIZE - 1) & ~(PAGE_SIZE - 1);
}

static uint64_t align_down(uint64_t value) {
    return value & ~(PAGE_SIZE - 1);
}

static uint64_t range_end(uint64_t base, uint64_t length) {
    if (length > UINT64_MAX - base) {
        return UINT64_MAX;
    }
    return base + length;
}

static void cpuid(uint32_t leaf, uint32_t *eax, uint32_t *ebx,
                  uint32_t *ecx, uint32_t *edx) {
    uint32_t a = leaf;
    uint32_t b;
    uint32_t c = 0;
    uint32_t d;
    __asm__ volatile ("cpuid"
                      : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    *eax = a;
    *ebx = b;
    *ecx = c;
    *edx = d;
}

static uint64_t get_physical_map_limit(void) {
    uint32_t eax;
    uint32_t ebx;
    uint32_t ecx;
    uint32_t edx;
    cpuid(0x80000000u, &eax, &ebx, &ecx, &edx);

    uint32_t physical_bits = 36;
    if (eax >= 0x80000008u) {
        cpuid(0x80000008u, &eax, &ebx, &ecx, &edx);
        physical_bits = eax & 0xFFu;
        if (physical_bits < 32 || physical_bits > 52) {
            physical_bits = 36;
        }
    }

    uint64_t limit = 1ull << physical_bits;
    if (limit > PMM_IDENTITY_MAP_LIMIT) {
        limit = PMM_IDENTITY_MAP_LIMIT;
    }
    return limit;
}

static uint32_t read_physical_u32(uintptr_t address) {
    uint32_t value;
    __asm__ volatile ("movl (%1), %0"
                      : "=r"(value)
                      : "r"(address)
                      : "memory");
    return value;
}

static void lock_pmm(void) {
    while (__sync_lock_test_and_set(&pmm_lock, 1)) {
        while (pmm_lock != 0) {
            __asm__ volatile ("pause");
        }
    }
}

static void unlock_pmm(void) {
    __sync_lock_release(&pmm_lock);
}

static void remove_region(uint32_t index) {
    if (index >= free_region_count) {
        return;
    }
    for (uint32_t i = index + 1; i < free_region_count; ++i) {
        free_regions[i - 1] = free_regions[i];
    }
    --free_region_count;
}

/*
 * Insert a free range in address order, joining overlap and adjacency.
 * E820 maps normally do not overlap, but merging here prevents double counts
 * if firmware reports adjacent or overlapping usable entries.
 */
static int insert_region(uint64_t base, uint64_t length) {
    if (length == 0 || base >= physical_map_limit ||
        length > physical_map_limit - base) {
        return 0;
    }

    uint64_t end = base + length;
    uint32_t index = 0;
    while (index < free_region_count &&
           range_end(free_regions[index].base, free_regions[index].length) < base) {
        ++index;
    }

    while (index < free_region_count && free_regions[index].base <= end) {
        if (free_regions[index].base < base) {
            base = free_regions[index].base;
        }
        const uint64_t existing_end =
            range_end(free_regions[index].base, free_regions[index].length);
        if (existing_end > end) {
            end = existing_end;
        }
        remove_region(index);
    }

    if (free_region_count >= PMM_MAX_FREE_REGIONS) {
        return 0;
    }
    for (uint32_t i = free_region_count; i > index; --i) {
        free_regions[i] = free_regions[i - 1];
    }
    free_regions[index].base = base;
    free_regions[index].length = end - base;
    ++free_region_count;
    return 1;
}

/*
 * Remove a reservation from the free ranges. Both ends are rounded out to
 * page boundaries so no page overlapping reserved memory can be allocated.
 */
static void subtract_reserved_range(uint64_t base, uint64_t length) {
    if (length == 0 || base > UINT64_MAX - length) {
        return;
    }

    uint64_t cut_start = align_down(base);
    uint64_t cut_end = align_up(base + length);
    if (cut_end == UINT64_MAX || cut_start >= physical_map_limit) {
        return;
    }
    if (cut_end > physical_map_limit) {
        cut_end = physical_map_limit;
    }

    uint32_t i = 0;
    while (i < free_region_count) {
        const uint64_t region_start = free_regions[i].base;
        const uint64_t region_end_value =
            region_start + free_regions[i].length;

        if (cut_end <= region_start || cut_start >= region_end_value) {
            ++i;
            continue;
        }

        if (cut_start <= region_start && cut_end >= region_end_value) {
            remove_region(i);
            continue;
        }

        if (cut_start <= region_start) {
            if (cut_end >= region_end_value) {
                remove_region(i);
                continue;
            }
            free_regions[i].base = cut_end;
            free_regions[i].length = region_end_value - cut_end;
            ++i;
            continue;
        }

        if (cut_end >= region_end_value) {
            free_regions[i].length = cut_start - region_start;
            ++i;
            continue;
        }

        /* The reservation splits one range into a left and a right range. */
        const uint64_t right_length = region_end_value - cut_end;
        free_regions[i].length = cut_start - region_start;
        if (free_region_count < PMM_MAX_FREE_REGIONS) {
            for (uint32_t j = free_region_count; j > i + 1; --j) {
                free_regions[j] = free_regions[j - 1];
            }
            free_regions[i + 1].base = cut_end;
            free_regions[i + 1].length = right_length;
            ++free_region_count;
            i += 2;
        } else {
            /* Fail closed: keep the left side, never expose reserved pages. */
            ++i;
        }
    }
}

static void zero_memory(void *memory, uint64_t length) {
    volatile uint8_t *bytes = (volatile uint8_t *)memory;
    for (uint64_t i = 0; i < length; ++i) {
        bytes[i] = 0;
    }
}

memory_map_t get_mmap(void) {
    memory_map_t result;
    result.count = read_physical_u32(MMAP_COUNT_ADDR);
    if (result.count > MMAP_MAX_ENTRIES) {
        result.count = MMAP_MAX_ENTRIES;
    }
    result.entries = (mmap_entry_t *)(uintptr_t)MMAP_ADDR;
    return result;
}

void init_pmm(void) {
    pmm_lock = 0;
    free_region_count = 0;
    allocation_count = 0;
    total_memory = 0;
    used_memory = 0;
    unmapped_memory = 0;
    physical_map_limit = get_physical_map_limit();
    for (uint32_t i = 0; i < PMM_MAX_ALLOCATIONS; ++i) {
        allocations[i].active = 0;
        allocations[i].base = 0;
        allocations[i].length = 0;
    }
    memory_map = get_mmap();

    for (uint32_t i = 0; i < memory_map.count; ++i) {
        const mmap_entry_t *entry = &memory_map.entries[i];
        if (entry->type != MMAP_TYPE_USABLE || entry->length == 0 ||
            entry->length > UINT64_MAX - entry->base_addr) {
            continue;
        }

        const uint64_t end = entry->base_addr + entry->length;
        if (end > physical_map_limit) {
            const uint64_t high_start =
                entry->base_addr > physical_map_limit
                    ? entry->base_addr
                    : physical_map_limit;
            if (end > high_start) {
                unmapped_memory += end - high_start;
            }
        }

        uint64_t start = entry->base_addr;
        uint64_t clipped_end = end;
        if (start < HEAP_START) {
            start = HEAP_START;
        }
        if (clipped_end > PMM_INITIAL_MAP_LIMIT) {
            clipped_end = PMM_INITIAL_MAP_LIMIT;
        }
        if (start >= clipped_end) {
            continue;
        }

        start = align_up(start);
        clipped_end = align_down(clipped_end);
        if (start < clipped_end) {
            (void)insert_region(start, clipped_end - start);
        }
    }

    /*
     * E820 reserved entries override any overlapping usable ranges. ACPI
     * reclaimable memory stays reserved until the kernel has ACPI support.
     */
    for (uint32_t i = 0; i < memory_map.count; ++i) {
        const mmap_entry_t *entry = &memory_map.entries[i];
        if (entry->type == MMAP_TYPE_USABLE || entry->length == 0) {
            continue;
        }
        subtract_reserved_range(entry->base_addr, entry->length);
    }

    const uint64_t kernel_start = (uint64_t)(uintptr_t)__stage3_start;
    const uint64_t kernel_end = (uint64_t)(uintptr_t)__bss_end;
    if (kernel_end > kernel_start) {
        subtract_reserved_range(kernel_start, kernel_end - kernel_start);
    }

    for (uint32_t i = 0; i < free_region_count; ++i) {
        total_memory += free_regions[i].length;
    }
}

static uint64_t *get_or_create_table(uint64_t *parent, uint32_t index) {
    uint64_t entry = parent[index];
    if ((entry & PAGE_PRESENT) != 0) {
        if ((entry & PAGE_LARGE) != 0) {
            return 0;
        }
        return (uint64_t *)(uintptr_t)(entry & PAGE_ADDRESS_MASK);
    }

    void *page = pmm_calloc(PAGE_SIZE);
    if (page == 0) {
        return 0;
    }
    parent[index] = ((uint64_t)(uintptr_t)page & PAGE_ADDRESS_MASK) |
                    PAGE_PRESENT | PAGE_WRITABLE;
    return (uint64_t *)page;
}

static int map_large_page(uint64_t physical_address) {
    uint64_t *pml4 = (uint64_t *)(uintptr_t)PMM_PML4_ADDR;
    const uint32_t pml4_index =
        (uint32_t)((physical_address >> 39) & 0x1FFu);
    const uint32_t pdpt_index =
        (uint32_t)((physical_address >> 30) & 0x1FFu);
    const uint32_t pd_index =
        (uint32_t)((physical_address >> 21) & 0x1FFu);

    uint64_t *pdpt = get_or_create_table(pml4, pml4_index);
    if (pdpt == 0) {
        return 0;
    }
    uint64_t *pd = get_or_create_table(pdpt, pdpt_index);
    if (pd == 0) {
        return 0;
    }

    if ((pd[pd_index] & PAGE_PRESENT) != 0) {
        return (pd[pd_index] & PAGE_LARGE) != 0;
    }
    pd[pd_index] = physical_address | PAGE_PRESENT | PAGE_WRITABLE | PAGE_LARGE;
    return 1;
}

static int large_page_has_reserved_memory(uint64_t base) {
    const uint64_t end = base + PMM_LARGE_PAGE_SIZE;
    for (uint32_t i = 0; i < memory_map.count; ++i) {
        const mmap_entry_t *entry = &memory_map.entries[i];
        if (entry->type == MMAP_TYPE_USABLE || entry->length == 0 ||
            entry->length > UINT64_MAX - entry->base_addr) {
            continue;
        }
        const uint64_t reserved_end = entry->base_addr + entry->length;
        if (base < reserved_end && entry->base_addr < end) {
            return 1;
        }
    }
    return 0;
}

void pmm_map_high_memory(void) {
    if (physical_map_limit <= PMM_INITIAL_MAP_LIMIT) {
        return;
    }

    uint64_t high_usable_bytes = 0;
    uint64_t mapped_bytes = 0;
    const uint64_t initial_limit =
        PMM_INITIAL_MAP_LIMIT < physical_map_limit
            ? PMM_INITIAL_MAP_LIMIT
            : physical_map_limit;

    for (uint32_t i = 0; i < memory_map.count; ++i) {
        const mmap_entry_t *entry = &memory_map.entries[i];
        if (entry->type != MMAP_TYPE_USABLE || entry->length == 0 ||
            entry->length > UINT64_MAX - entry->base_addr) {
            continue;
        }

        const uint64_t entry_end = entry->base_addr + entry->length;
        uint64_t high_start =
            entry->base_addr > initial_limit ? entry->base_addr : initial_limit;
        uint64_t high_end =
            entry_end < physical_map_limit ? entry_end : physical_map_limit;
        if (high_start >= high_end) {
            continue;
        }
        high_usable_bytes += high_end - high_start;

        const uint64_t start =
            (high_start + PMM_LARGE_PAGE_SIZE - 1) &
            ~(PMM_LARGE_PAGE_SIZE - 1);
        const uint64_t end = high_end & ~(PMM_LARGE_PAGE_SIZE - 1);
        uint64_t run_start = 0;
        uint64_t run_end = 0;

        for (uint64_t address = start; address < end;
             address += PMM_LARGE_PAGE_SIZE) {
            if (large_page_has_reserved_memory(address) ||
                !map_large_page(address)) {
                if (run_end > run_start) {
                    if (!insert_region(run_start, run_end - run_start)) {
                        mapped_bytes -= run_end - run_start;
                    }
                    run_start = 0;
                    run_end = 0;
                }
                continue;
            }

            if (run_end == 0) {
                run_start = address;
            }
            run_end = address + PMM_LARGE_PAGE_SIZE;
            mapped_bytes += PMM_LARGE_PAGE_SIZE;
        }

        if (run_end > run_start &&
            !insert_region(run_start, run_end - run_start)) {
            mapped_bytes -= run_end - run_start;
        }
    }

    for (uint32_t i = 0; i < memory_map.count; ++i) {
        const mmap_entry_t *entry = &memory_map.entries[i];
        if (entry->type != MMAP_TYPE_USABLE && entry->length != 0) {
            subtract_reserved_range(entry->base_addr, entry->length);
        }
    }

    const uint64_t kernel_start = (uint64_t)(uintptr_t)__stage3_start;
    const uint64_t kernel_end = (uint64_t)(uintptr_t)__bss_end;
    if (kernel_end > kernel_start) {
        subtract_reserved_range(kernel_start, kernel_end - kernel_start);
    }

    total_memory = used_memory;
    for (uint32_t i = 0; i < free_region_count; ++i) {
        total_memory += free_regions[i].length;
    }
    unmapped_memory += high_usable_bytes > mapped_bytes
                           ? high_usable_bytes - mapped_bytes
                           : 0;

    uintptr_t cr3;
    __asm__ volatile ("mov %%cr3, %0\n\t"
                      "mov %0, %%cr3"
                      : "=&r"(cr3)
                      :
                      : "memory");
}

void *pmm_malloc(uint64_t size) {
    if (size == 0 || size > UINT64_MAX - (PAGE_SIZE - 1)) {
        return 0;
    }
    const uint64_t rounded_size = align_up(size);
    if (rounded_size == UINT64_MAX) {
        return 0;
    }

    lock_pmm();
    uint32_t allocation_slot = PMM_MAX_ALLOCATIONS;
    for (uint32_t i = 0; i < PMM_MAX_ALLOCATIONS; ++i) {
        if (!allocations[i].active) {
            allocation_slot = i;
            break;
        }
    }
    if (allocation_slot == PMM_MAX_ALLOCATIONS) {
        unlock_pmm();
        return 0;
    }

    void *result = 0;
    for (uint32_t i = 0; i < free_region_count; ++i) {
        if (free_regions[i].length < rounded_size) {
            continue;
        }

        const uint64_t base = free_regions[i].base;
        free_regions[i].base += rounded_size;
        free_regions[i].length -= rounded_size;
        if (free_regions[i].length == 0) {
            remove_region(i);
        }

        allocations[allocation_slot].base = base;
        allocations[allocation_slot].length = rounded_size;
        allocations[allocation_slot].active = 1;
        ++allocation_count;
        used_memory += rounded_size;

        result = (void *)(uintptr_t)base;
        break;
    }

    unlock_pmm();
    if (result != 0) {
        zero_memory(result, rounded_size);
    }
    return result;
}

void *pmm_calloc(uint64_t size) {
    return pmm_malloc(size);
}

void pmm_free(void *ptr) {
    if (ptr == 0) {
        return;
    }

    const uint64_t base = (uint64_t)(uintptr_t)ptr;
    if (base < HEAP_START || base >= physical_map_limit ||
        (base & (PAGE_SIZE - 1)) != 0) {
        return;
    }

    lock_pmm();
    for (uint32_t i = 0; i < PMM_MAX_ALLOCATIONS; ++i) {
        if (!allocations[i].active || allocations[i].base != base) {
            continue;
        }

        const uint64_t length = allocations[i].length;
        if (!insert_region(base, length)) {
            unlock_pmm();
            return;
        }

        allocations[i].active = 0;
        allocations[i].base = 0;
        allocations[i].length = 0;
        --allocation_count;
        used_memory -= length;
        unlock_pmm();
        return;
    }
    unlock_pmm();
}

void pmm_print_stats(void) {
    lock_pmm();
    const uint64_t total = total_memory;
    const uint64_t used = used_memory;
    const uint64_t free = total > used ? total - used : 0;
    const uint32_t active_allocations = allocation_count;
    unlock_pmm();

    text_write("PMM: MANAGED ");
    text_write_dec(total >> 20);
    text_write(" MB, FREE ");
    text_write_dec(free >> 20);
    text_write(" MB, USED ");
    text_write_dec(used >> 20);
    text_write(" MB\n");

    text_write("PMM: ALLOCATIONS ");
    text_write_dec(active_allocations);
    text_write(", IDENTITY LIMIT ");
    text_write_dec(physical_map_limit >> 30);
    text_write(" GB\n");
    if (unmapped_memory != 0) {
        text_write("PMM: UNMAPPED USABLE ");
        text_write_dec(unmapped_memory >> 20);
        text_write(" MB\n");
    }
}

void pmm_defragment(void) {
    lock_pmm();
    if (free_region_count < 2) {
        unlock_pmm();
        return;
    }

    for (uint32_t i = 1; i < free_region_count; ++i) {
        const pmm_region_t key = free_regions[i];
        uint32_t j = i;
        while (j > 0 && free_regions[j - 1].base > key.base) {
            free_regions[j] = free_regions[j - 1];
            --j;
        }
        free_regions[j] = key;
    }

    uint32_t output = 0;
    for (uint32_t i = 0; i < free_region_count; ++i) {
        if (output == 0) {
            free_regions[output++] = free_regions[i];
            continue;
        }

        pmm_region_t *previous = &free_regions[output - 1];
        const uint64_t previous_end = previous->base + previous->length;
        const uint64_t current_end =
            free_regions[i].base + free_regions[i].length;
        if (free_regions[i].base <= previous_end) {
            if (current_end > previous_end) {
                previous->length = current_end - previous->base;
            }
        } else {
            free_regions[output++] = free_regions[i];
        }
    }
    free_region_count = output;
    unlock_pmm();
}

uint64_t pmm_get_total_memory(void) {
    lock_pmm();
    const uint64_t result = total_memory;
    unlock_pmm();
    return result;
}

uint64_t pmm_get_free_memory(void) {
    lock_pmm();
    const uint64_t result =
        total_memory > used_memory ? total_memory - used_memory : 0;
    unlock_pmm();
    return result;
}

uint64_t pmm_get_used_memory(void) {
    lock_pmm();
    const uint64_t result = used_memory;
    unlock_pmm();
    return result;
}

uint64_t pmm_get_unmapped_memory(void) {
    return unmapped_memory;
}

uint64_t pmm_get_phys_addr(const void *ptr) {
    return (uint64_t)(uintptr_t)ptr;
}
