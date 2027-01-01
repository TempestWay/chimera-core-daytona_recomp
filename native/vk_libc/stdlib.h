#pragma once
#include <stddef.h>
// One persistent Vulkan mapping per context, no dynamic heap.
#define VK_BYTES (48u<<20)
static unsigned char mapped[VK_BYTES] __attribute__((aligned(4096)));
static unsigned char map_table[4096] __attribute__((aligned(16)));
static inline void *realloc(void *old,size_t n){return n<=sizeof map_table?map_table:NULL;}
static inline void free(void *p){(void)p;}
static inline int posix_memalign(void **p,size_t a,size_t n){
    if(a>4096 || n>sizeof mapped)return 12;
    *p=mapped;return 0;
}
