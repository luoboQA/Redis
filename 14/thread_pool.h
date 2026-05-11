#pragma once

#include <stddef.h>
#include <pthread.h>
#include <vector>
#include <deque>


struct Work {
    void (*f)(void *) = NULL;  // 要执行的函数
    void *arg = NULL;          // 函数参数
};

struct TheadPool {
    std::vector<pthread_t> threads;  // 工作线程
    std::deque<Work> queue;          // 任务队列
    pthread_mutex_t mu;              // 互斥锁
    pthread_cond_t not_empty;        // 条件变量（队列非空）
};

void thread_pool_init(TheadPool *tp, size_t num_threads);
void thread_pool_queue(TheadPool *tp, void (*f)(void *), void *arg);
