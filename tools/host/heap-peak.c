// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: MIT
//
// LD_PRELOAD for the PC build: counts the bytes that are allocated at the
// same time and writes at the end, to the file named in HEAP_PEAK_OUT:
//   peak <bytes> largest <bytes of the largest request> live_then <bytes
//   allocated when that request came> requests <count>
// With HEAP_PEAK_LIMIT=<bytes> a request that would bring the total over
// the limit gets NULL, as on a machine with that much memory, and the first
// one is written as "refused <bytes> live <bytes>".
// Build: cc -O2 -shared -fPIC -o heap-peak.so heap-peak.c
#define _GNU_SOURCE
#include <malloc.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern void* __libc_malloc(size_t);
extern void  __libc_free(void*);
extern void* __libc_calloc(size_t, size_t);
extern void* __libc_realloc(void*, size_t);
extern void* __libc_memalign(size_t, size_t);

static atomic_long live, peak, largest, live_then, requests, refused, refused_live;
static long        limit = -1;

static void count_in(void* p, size_t asked) {
    if (p == NULL) {
        return;
    }
    long now = atomic_fetch_add(&live, (long)malloc_usable_size(p)) + (long)malloc_usable_size(p);
    long old = atomic_load(&peak);
    while (now > old && !atomic_compare_exchange_weak(&peak, &old, now)) {
    }
    atomic_fetch_add(&requests, 1);
    if ((long)asked > atomic_load(&largest)) {
        atomic_store(&largest, (long)asked);
        atomic_store(&live_then, now - (long)malloc_usable_size(p));
    }
}

static int over(size_t asked) {
    if (limit < 0) {
        const char* s = getenv("HEAP_PEAK_LIMIT");
        limit         = s != NULL ? atol(s) : 0;
    }
    if (limit > 0 && atomic_load(&live) + (long)asked > limit) {
        if (atomic_load(&refused) == 0) {
            atomic_store(&refused, (long)asked);
            atomic_store(&refused_live, atomic_load(&live));
        }
        return 1;
    }
    return 0;
}

void* malloc(size_t n) {
    if (over(n)) {
        return NULL;
    }
    void* p = __libc_malloc(n);
    count_in(p, n);
    return p;
}

void free(void* p) {
    if (p != NULL) {
        atomic_fetch_sub(&live, (long)malloc_usable_size(p));
    }
    __libc_free(p);
}

void* calloc(size_t a, size_t b) {
    if (over(a * b)) {
        return NULL;
    }
    void* p = __libc_calloc(a, b);
    count_in(p, a * b);
    return p;
}

void* realloc(void* old, size_t n) {
    if (over(n)) {
        return NULL;
    }
    long  was = old != NULL ? (long)malloc_usable_size(old) : 0;
    void* p   = __libc_realloc(old, n);
    if (p != NULL) {
        atomic_fetch_sub(&live, was);
        count_in(p, n);
    }
    return p;
}

void* memalign(size_t a, size_t n) {
    if (over(n)) {
        return NULL;
    }
    void* p = __libc_memalign(a, n);
    count_in(p, n);
    return p;
}

void* aligned_alloc(size_t a, size_t n) {
    return memalign(a, n);
}

int posix_memalign(void** out, size_t a, size_t n) {
    void* p = memalign(a, n);
    if (p == NULL) {
        return 12;
    }
    *out = p;
    return 0;
}

__attribute__((destructor)) static void report(void) {
    const char* path = getenv("HEAP_PEAK_OUT");
    FILE*       f    = path != NULL ? fopen(path, "w") : stderr;
    if (f == NULL) {
        return;
    }
    fprintf(f, "peak %ld largest %ld live_then %ld requests %ld", atomic_load(&peak), atomic_load(&largest),
            atomic_load(&live_then), atomic_load(&requests));
    if (atomic_load(&refused) != 0) {
        fprintf(f, " refused %ld live %ld", atomic_load(&refused), atomic_load(&refused_live));
    }
    fprintf(f, "\n");
    if (f != stderr) {
        fclose(f);
    }
}
