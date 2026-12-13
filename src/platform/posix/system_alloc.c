#include <dlfcn.h>
#include <pthread.h>
#include <stdlib.h>

#ifndef RTLD_DEFAULT
#define RTLD_DEFAULT ((void *)0)
#endif

void *rr95_system_malloc(size_t size);
void *rr95_system_calloc(size_t count, size_t size);
void *rr95_system_realloc(void *memory, size_t size);
void rr95_system_free(void *memory);

static void *(*c_malloc)(size_t);
static void *(*c_calloc)(size_t, size_t);
static void *(*c_realloc)(void *, size_t);
static void (*c_free)(void *);
static pthread_once_t resolved = PTHREAD_ONCE_INIT;

/* The C library's own allocator, looked up by name so a link-time malloc wrapper is bypassed. */
static void resolve(void)
{
    c_malloc = (void *(*)(size_t))dlsym(RTLD_DEFAULT, "malloc");
    c_calloc = (void *(*)(size_t, size_t))dlsym(RTLD_DEFAULT, "calloc");
    c_realloc = (void *(*)(void *, size_t))dlsym(RTLD_DEFAULT, "realloc");
    c_free = (void (*)(void *))dlsym(RTLD_DEFAULT, "free");
    if (!c_malloc || !c_calloc || !c_realloc || !c_free) {
        c_malloc = malloc;
        c_calloc = calloc;
        c_realloc = realloc;
        c_free = free;
    }
}

void *rr95_system_malloc(size_t size)
{
    pthread_once(&resolved, resolve);
    return c_malloc(size);
}

void *rr95_system_calloc(size_t count, size_t size)
{
    pthread_once(&resolved, resolve);
    return c_calloc(count, size);
}

void *rr95_system_realloc(void *memory, size_t size)
{
    pthread_once(&resolved, resolve);
    return c_realloc(memory, size);
}

void rr95_system_free(void *memory)
{
    pthread_once(&resolved, resolve);
    c_free(memory);
}
