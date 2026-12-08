#ifndef POINT_MEMORY_SLUB_H
#define POINT_MEMORY_SLUB_H

#include <stdint.h>

#define SLUB_MAX_OBJECT_SIZE 1024u

void slub_init(void);
void *kmalloc(uint64_t size);
void *kzalloc(uint64_t size);
void kfree(void *ptr);
uint64_t slub_get_active_objects(void);
uint64_t slub_get_slab_pages(void);
void slub_print_stats(void);

#endif