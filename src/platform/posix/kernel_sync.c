#include "internal.h"

#include <errno.h>
#include <sched.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>
#include "system_alloc.h"

struct RRThread {
    RRObject base;
    DWORD id;
    pthread_t thread;
    bool attached;
    bool started;
    bool finished;
    DWORD exit_code;
    LPTHREAD_START_ROUTINE start;
    LPVOID parameter;
    clockid_t clock;
    struct RRThread *next;
};

static pthread_mutex_t threads_mutex = PTHREAD_MUTEX_INITIALIZER;
static RRThread *threads;
static DWORD next_thread_id = 0x104;
static pthread_key_t current_key;
static pthread_once_t key_once = PTHREAD_ONCE_INIT;
static __thread RRThread *current_thread;
static __thread DWORD last_error;

DWORD WINAPI GetLastError(void)
{
    return last_error;
}

void WINAPI SetLastError(DWORD error)
{
    last_error = error;
}

static bool thread_signaled(RRObject *object)
{
    return ((RRThread *)object)->finished;
}

static void thread_destroy(RRObject *object)
{
    RRThread *thread = (RRThread *)object;
    pthread_mutex_lock(&threads_mutex);
    for (RRThread **link = &threads; *link; link = &(*link)->next) {
        if (*link == thread) {
            *link = thread->next;
            break;
        }
    }
    pthread_mutex_unlock(&threads_mutex);
    if (!thread->attached && thread->started) pthread_detach(thread->thread);
}

static void finish_thread(RRThread *thread, DWORD code)
{
    rr95_wait_lock();
    thread->exit_code = code;
    thread->finished = true;
    rr95_wait_broadcast();
    rr95_wait_unlock();
}

static void thread_key_destroy(void *value)
{
    RRThread *thread = value;
    if (!thread) return;
    if (thread->attached) finish_thread(thread, 0);
    rr95_object_release(&thread->base);
}

static void make_key(void)
{
    pthread_key_create(&current_key, thread_key_destroy);
}

static RRThread *new_thread_record(bool attached)
{
    RRThread *thread = rr95_object_new(sizeof *thread, RR_OBJECT_THREAD, thread_destroy);
    if (!thread) return NULL;
    thread->base.signaled = thread_signaled;
    thread->attached = attached;
    thread->exit_code = STILL_ACTIVE;
    pthread_mutex_lock(&threads_mutex);
    thread->id = next_thread_id;
    next_thread_id += 4;
    thread->next = threads;
    threads = thread;
    pthread_mutex_unlock(&threads_mutex);
    return thread;
}

RRThread *rr95_thread_current(void)
{
    if (current_thread) return current_thread;
    pthread_once(&key_once, make_key);
    RRThread *thread = new_thread_record(true);
    if (!thread) abort();
    thread->thread = pthread_self();
    thread->started = true;
    pthread_getcpuclockid(pthread_self(), &thread->clock);
    current_thread = thread;
    pthread_setspecific(current_key, thread);
    return thread;
}

DWORD rr95_thread_id(RRThread *thread)
{
    return thread->id;
}

DWORD WINAPI GetCurrentThreadId(void)
{
    return rr95_thread_current()->id;
}

HANDLE WINAPI GetCurrentThread(void)
{
    return RR95_CURRENT_THREAD;
}

HANDLE WINAPI GetCurrentProcess(void)
{
    return RR95_CURRENT_PROCESS;
}

DWORD WINAPI GetCurrentProcessId(void)
{
    return (DWORD)getpid();
}

typedef struct StartGate {
    pthread_mutex_t mutex;
    pthread_cond_t cond;
    bool released;
} StartGate;

static void *thread_main(void *parameter)
{
    RRThread *thread = parameter;
    pthread_once(&key_once, make_key);
    current_thread = thread;
    pthread_setspecific(current_key, thread);
    pthread_getcpuclockid(pthread_self(), &thread->clock);
    rr95_wait_lock();
    while (!thread->started) rr95_wait_timed(UINT64_MAX);
    rr95_wait_unlock();
    DWORD code = thread->start(thread->parameter);
    finish_thread(thread, code);
    return NULL;
}

RR95_WEAK HANDLE WINAPI CreateThread(LPSECURITY_ATTRIBUTES security, SIZE_T stack, LPTHREAD_START_ROUTINE start, LPVOID parameter,
                           DWORD flags, LPDWORD id)
{
    (void)security;
    if (!start) {
        SetLastError(ERROR_INVALID_PARAMETER);
        return NULL;
    }
    RRThread *thread = new_thread_record(false);
    if (!thread) return NULL;
    thread->start = start;
    thread->parameter = parameter;
    thread->started = !(flags & CREATE_SUSPENDED);
    pthread_attr_t attributes;
    pthread_attr_init(&attributes);
    size_t size = stack ? (size_t)stack : (size_t)1 << 20;
    if (size < 256 * 1024) size = 256 * 1024;
    pthread_attr_setstacksize(&attributes, size);
    pthread_once(&key_once, make_key);
    rr95_object_retain(&thread->base);
    int result = pthread_create(&thread->thread, &attributes, thread_main, thread);
    pthread_attr_destroy(&attributes);
    if (result) {
        thread->started = false;
        rr95_object_release(&thread->base);
        rr95_object_release(&thread->base);
        rr95_set_errno_error(result);
        return NULL;
    }
    if (!(flags & CREATE_SUSPENDED)) {
        rr95_wait_lock();
        thread->started = true;
        rr95_wait_broadcast();
        rr95_wait_unlock();
    }
    if (id) *id = thread->id;
    return thread;
}

DWORD WINAPI ResumeThread(HANDLE handle)
{
    RRThread *thread = (RRThread *)rr95_object_from(handle, RR_OBJECT_THREAD);
    if (!thread) {
        SetLastError(ERROR_INVALID_HANDLE);
        return (DWORD)-1;
    }
    rr95_wait_lock();
    DWORD previous = thread->started ? 0 : 1;
    thread->started = true;
    rr95_wait_broadcast();
    rr95_wait_unlock();
    return previous;
}

DWORD WINAPI SuspendThread(HANDLE handle)
{
    (void)handle;
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return (DWORD)-1;
}

void WINAPI ExitThread(DWORD code)
{
    RRThread *thread = rr95_thread_current();
    finish_thread(thread, code);
    pthread_exit(NULL);
}

BOOL WINAPI TerminateThread(HANDLE handle, DWORD code)
{
    (void)handle;
    (void)code;
    SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
    return FALSE;
}

BOOL WINAPI GetExitCodeThread(HANDLE handle, LPDWORD code)
{
    RRThread *thread = handle == RR95_CURRENT_THREAD ? rr95_thread_current()
                                                     : (RRThread *)rr95_object_from(handle, RR_OBJECT_THREAD);
    if (!thread || !code) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    rr95_wait_lock();
    *code = thread->finished ? thread->exit_code : STILL_ACTIVE;
    rr95_wait_unlock();
    return TRUE;
}

HANDLE WINAPI OpenThread(DWORD access, BOOL inherit, DWORD id)
{
    (void)access;
    (void)inherit;
    if (id == GetCurrentThreadId()) {
        RRThread *thread = rr95_thread_current();
        rr95_object_retain(&thread->base);
        return thread;
    }
    pthread_mutex_lock(&threads_mutex);
    RRThread *found = NULL;
    for (RRThread *thread = threads; thread; thread = thread->next) {
        if (thread->id == id) {
            found = thread;
            rr95_object_retain(&found->base);
            break;
        }
    }
    pthread_mutex_unlock(&threads_mutex);
    if (!found) SetLastError(ERROR_INVALID_PARAMETER);
    return found;
}

BOOL WINAPI SetThreadPriority(HANDLE thread, int priority)
{
    (void)thread;
    (void)priority;
    return TRUE;
}

int WINAPI GetThreadPriority(HANDLE thread)
{
    (void)thread;
    return THREAD_PRIORITY_NORMAL;
}

BOOL WINAPI SetPriorityClass(HANDLE process, DWORD priority)
{
    (void)process;
    (void)priority;
    return TRUE;
}

DWORD WINAPI GetPriorityClass(HANDLE process)
{
    (void)process;
    return NORMAL_PRIORITY_CLASS;
}

static void cpu_time(clockid_t clock, LPFILETIME out)
{
    struct timespec spent = {0, 0};
    clock_gettime(clock, &spent);
    uint64_t ticks = (uint64_t)spent.tv_sec * 10000000u + (uint64_t)spent.tv_nsec / 100u;
    out->dwLowDateTime = (DWORD)ticks;
    out->dwHighDateTime = (DWORD)(ticks >> 32);
}

BOOL WINAPI GetProcessTimes(HANDLE process, LPFILETIME creation, LPFILETIME exit, LPFILETIME kernel, LPFILETIME user)
{
    (void)process;
    if (creation) memset(creation, 0, sizeof *creation);
    if (exit) memset(exit, 0, sizeof *exit);
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage)) return FALSE;
    uint64_t system = (uint64_t)usage.ru_stime.tv_sec * 10000000u + (uint64_t)usage.ru_stime.tv_usec * 10u;
    uint64_t own = (uint64_t)usage.ru_utime.tv_sec * 10000000u + (uint64_t)usage.ru_utime.tv_usec * 10u;
    if (kernel) {
        kernel->dwLowDateTime = (DWORD)system;
        kernel->dwHighDateTime = (DWORD)(system >> 32);
    }
    if (user) {
        user->dwLowDateTime = (DWORD)own;
        user->dwHighDateTime = (DWORD)(own >> 32);
    }
    return TRUE;
}

BOOL WINAPI GetThreadTimes(HANDLE handle, LPFILETIME creation, LPFILETIME exit, LPFILETIME kernel, LPFILETIME user)
{
    RRThread *thread = handle == RR95_CURRENT_THREAD ? rr95_thread_current()
                                                     : (RRThread *)rr95_object_from(handle, RR_OBJECT_THREAD);
    if (!thread) {
        SetLastError(ERROR_INVALID_HANDLE);
        return FALSE;
    }
    if (creation) memset(creation, 0, sizeof *creation);
    if (exit) memset(exit, 0, sizeof *exit);
    if (kernel) memset(kernel, 0, sizeof *kernel);
    if (user) cpu_time(thread->clock, user);
    return TRUE;
}

static void sleep_ms(DWORD milliseconds)
{
    if (!milliseconds) {
        sched_yield();
        return;
    }
    struct timespec delay = {(time_t)(milliseconds / 1000u), (long)(milliseconds % 1000u) * 1000000L};
    while (nanosleep(&delay, &delay) && errno == EINTR) {
    }
}

DWORD WINAPI SleepEx(DWORD milliseconds, BOOL alertable)
{
    (void)alertable;
    if (milliseconds == INFINITE) {
        for (;;) pause();
    }
    sleep_ms(milliseconds);
    return 0;
}

RR95_WEAK void WINAPI Sleep(DWORD milliseconds)
{
    SleepEx(milliseconds, FALSE);
}

BOOL WINAPI SwitchToThread(void)
{
    return sched_yield() == 0;
}

typedef struct TlsSlot {
    bool used;
    pthread_key_t key;
} TlsSlot;

static TlsSlot tls_slots[128];
static pthread_mutex_t tls_mutex = PTHREAD_MUTEX_INITIALIZER;

DWORD WINAPI TlsAlloc(void)
{
    pthread_mutex_lock(&tls_mutex);
    for (DWORD i = 0; i < sizeof tls_slots / sizeof tls_slots[0]; ++i) {
        if (!tls_slots[i].used && !pthread_key_create(&tls_slots[i].key, NULL)) {
            tls_slots[i].used = true;
            pthread_mutex_unlock(&tls_mutex);
            return i;
        }
    }
    pthread_mutex_unlock(&tls_mutex);
    SetLastError(ERROR_NOT_ENOUGH_MEMORY);
    return TLS_OUT_OF_INDEXES;
}

BOOL WINAPI TlsFree(DWORD index)
{
    if (index >= sizeof tls_slots / sizeof tls_slots[0] || !tls_slots[index].used) return FALSE;
    pthread_key_delete(tls_slots[index].key);
    tls_slots[index].used = false;
    return TRUE;
}

LPVOID WINAPI TlsGetValue(DWORD index)
{
    if (index >= sizeof tls_slots / sizeof tls_slots[0] || !tls_slots[index].used) return NULL;
    SetLastError(ERROR_SUCCESS);
    return pthread_getspecific(tls_slots[index].key);
}

BOOL WINAPI TlsSetValue(DWORD index, LPVOID value)
{
    if (index >= sizeof tls_slots / sizeof tls_slots[0] || !tls_slots[index].used) return FALSE;
    return pthread_setspecific(tls_slots[index].key, value) == 0;
}
