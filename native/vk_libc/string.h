#pragma once
#include <stddef.h>
static inline int strcmp(const char *a,const char *b){
    while(*a && *a==*b)a++,b++;
    return (unsigned char)*a-(unsigned char)*b;
}
void *memcpy(void *,const void *,size_t);
void *memset(void *,int,size_t);
