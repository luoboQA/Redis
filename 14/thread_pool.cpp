#include <assert.h>
#include "thread_pool.h"


static void *worker(void *arg) {
    TheadPool *tp = (TheadPool *)arg;
    
    while (true) {
        pthread_mutex_lock(&tp->mu);
        
        // 等待队列非空
        while (tp->queue.empty()) {
            pthread_cond_wait(&tp->not_empty, &tp->mu);
        }
        
        // 取出任务
        Work w = tp->queue.front();
        tp->queue.pop_front();
        
        pthread_mutex_unlock(&tp->mu);
        
        // 执行任务（在后台线程中）
        w.f(w.arg);
    }
    return NULL;
}

void thread_pool_init(TheadPool *tp, size_t num_threads) {
    // 初始化锁和条件变量
    pthread_mutex_init(&tp->mu, NULL);
    pthread_cond_init(&tp->not_empty, NULL);
    
    // 创建 num_threads 个工作线程
    tp->threads.resize(num_threads);
    for (size_t i = 0; i < num_threads; ++i) {
        pthread_create(&tp->threads[i], NULL, &worker, tp);
    }
}

// 将任务添加到线程池队列
void thread_pool_queue(TheadPool *tp, void (*f)(void *), void *arg) {
    pthread_mutex_lock(&tp->mu);
    tp->queue.push_back(Work{f, arg});
    pthread_cond_signal(&tp->not_empty);  // 唤醒一个工作线程
    pthread_mutex_unlock(&tp->mu);
}
