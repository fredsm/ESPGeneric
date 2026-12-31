#pragma once
#include <pthread.h>
#include <assert.h>
#define portMAX_DELAY UINT32_MAX
typedef pthread_mutex_t StaticSemaphore_t;
typedef StaticSemaphore_t *SemaphoreHandle_t;
static inline SemaphoreHandle_t xSemaphoreCreateRecursiveMutexStatic(StaticSemaphore_t *lock)
{
    pthread_mutexattr_t attr;
    assert(!pthread_mutexattr_init(&attr));
    assert(!pthread_mutexattr_settype(&attr,PTHREAD_MUTEX_RECURSIVE));
    assert(!pthread_mutex_init(lock,&attr));
    assert(!pthread_mutexattr_destroy(&attr));
    return lock;
}
#define xSemaphoreTakeRecursive(lock,timeout) (pthread_mutex_lock(lock)==0)
#define xSemaphoreGiveRecursive(lock) assert(!pthread_mutex_unlock(lock))
