/* JF VIZ Desktop (JJ DA PLUG): lets the MPC engine (C, POSIX) build on Windows with MSVC as well.
 * pthread mutex/cond/thread on Win32 primitives, strcasecmp, M_PI. Nothing else of POSIX is used. */
#pragma once
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <process.h>
#include <stdlib.h>
#include <string.h>
#define strcasecmp _stricmp
#define strncasecmp _strnicmp

typedef SRWLOCK pthread_mutex_t;
typedef CONDITION_VARIABLE pthread_cond_t;
typedef HANDLE pthread_t;
static __inline int pthread_mutex_init (pthread_mutex_t* m, void* a) { (void) a; InitializeSRWLock (m); return 0; }
static __inline int pthread_mutex_lock (pthread_mutex_t* m) { AcquireSRWLockExclusive (m); return 0; }
static __inline int pthread_mutex_unlock (pthread_mutex_t* m) { ReleaseSRWLockExclusive (m); return 0; }
static __inline int pthread_mutex_destroy (pthread_mutex_t* m) { (void) m; return 0; }
static __inline int pthread_cond_init (pthread_cond_t* c, void* a) { (void) a; InitializeConditionVariable (c); return 0; }
static __inline int pthread_cond_wait (pthread_cond_t* c, pthread_mutex_t* m) { SleepConditionVariableSRW (c, m, INFINITE, 0); return 0; }
static __inline int pthread_cond_signal (pthread_cond_t* c) { WakeConditionVariable (c); return 0; }
static __inline int pthread_cond_broadcast (pthread_cond_t* c) { WakeAllConditionVariable (c); return 0; }
static __inline int pthread_cond_destroy (pthread_cond_t* c) { (void) c; return 0; }
typedef struct { void* (*fn) (void*); void* arg; } jv_thread_start_t;
static unsigned __stdcall jv_thread_tramp (void* p)
{
    jv_thread_start_t s = *(jv_thread_start_t*) p;
    free (p);
    s.fn (s.arg);
    return 0;
}
static __inline int pthread_create (pthread_t* t, void* attr, void* (*fn) (void*), void* arg)
{
    (void) attr;
    jv_thread_start_t* s = (jv_thread_start_t*) malloc (sizeof *s);
    if (! s) return 1;
    s->fn = fn; s->arg = arg;
    *t = (HANDLE) _beginthreadex (NULL, 0, jv_thread_tramp, s, 0, NULL);
    if (! *t) { free (s); return 1; }
    return 0;
}
static __inline int pthread_join (pthread_t t, void** r)
{
    (void) r;
    WaitForSingleObject (t, INFINITE);
    CloseHandle (t);
    return 0;
}
#else
#include <pthread.h>
#include <strings.h>
#endif
