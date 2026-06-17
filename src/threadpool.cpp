/*
 * 线程池的实现
 *
 * 核心思路就是：线程们的 while 循环 + 队列 + 条件变量。
 * 你可能听说过"生产者-消费者模型"——主线程是生产者，工作线程是消费者。
 */

#include "threadpool.h"
#include <iostream>

ThreadPool::ThreadPool(int threads_num) {
    if (threads_num <= 0) {
        threads_num = 4; // 缺省开 4 个线程，大部分场景够用
    }

    // 创建 N 个工作线程，每个线程都在 worker_loop 里循环
    for (int i = 0; i < threads_num; ++i) {
        workers_.emplace_back(&ThreadPool::worker_loop, this);
    }

    std::cout << "[ThreadPool] 已启动 " << threads_num << " 个工作线程" << std::endl;
}

ThreadPool::~ThreadPool() {
    {
        // stop_ 是共享变量，也要在锁的保护下修改
        // 但其实对 bool 赋值一般是原子的，这里加锁主要为了和 worker_loop 里的判断同步
        std::lock_guard<std::mutex> lock(queue_mutex_);
        stop_ = true;
    }

    // 唤醒所有在等待的线程，让它们看到 stop_ = true 然后退出
    // 如果不通知，线程会一直睡着，程序就永远退不掉了
    condition_.notify_all();

    // 等每个线程都真正退出
    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }

    std::cout << "[ThreadPool] 所有线程已退出" << std::endl;
}

void ThreadPool::worker_loop() {
    // 这个 while 循环就是线程的"一生"
    while (true) {
        std::function<void()> task;

        {
            // 用 unique_lock 是因为条件变量的 wait 需要解锁/重新加锁的能力
            // lock_guard 做不到，只能用 unique_lock
            std::unique_lock<std::mutex> lock(queue_mutex_);

            // wait 会做三件事：
            // 1. 释放锁
            // 2. 线程进入休眠
            // 3. 被唤醒后重新获得锁
            //
            // 第二个参数是个 lambda 条件：
            // - 函数返回 true（队列不为空或要退出了），wait 就不再等待
            // - 函数返回 false，继续睡
            //
            // 这里这么写的意思："我只在队列有任务或者要退出了才醒"
            condition_.wait(lock, [this]() {
                return stop_ || !tasks_.empty();
            });

            // 要退出了，而且任务队列也空了，就真的可以走了
            if (stop_ && tasks_.empty()) {
                return;
            }

            // 拿一个任务出来
            task = std::move(tasks_.front());
            tasks_.pop();
        }

        // 执行任务——注意这时候锁已经释放了，其他线程可以继续往队列里加任务
        // 这叫"任务执行与队列管理分离"
        task();
    }
}
