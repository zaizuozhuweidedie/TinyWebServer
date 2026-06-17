#ifndef THREADPOOL_H
#define THREADPOOL_H

/*
 * 线程池
 *
 * 为啥要线程池而不直接每次来请求就 new 一个线程？
 * 因为线程的创建和销毁开销很大，同时不停地创建销毁还会让系统变得不稳定。
 * 线程池就是提前创建好一批线程搁那等着，有任务了就派一个去干。
 *
 * 原理：
 *   主线程往任务队列里塞任务，工作线程从队列里拿任务。
 *   队列是共享资源，所以得加锁。但如果没有任务的时候线程不能干等，
 *   所以用条件变量——没任务时线程休眠，有任务时唤醒一个。
 */

#include <vector>
#include <queue>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <functional>

class ThreadPool {
public:
    // 构造函数：创建 threads_num 个工作线程
    explicit ThreadPool(int threads_num);

    // 析构：通知所有线程退出，等它们干完手头的活
    ~ThreadPool();

    // 不让复制——每个线程池有自己唯一的线程集合，复制了不知道该怎么处理
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    // 往任务队列里塞一个任务
    // 这个函数是模板，所以实现得放头文件里
    template<class F>
    void enqueue(F&& task) {
        {
            std::lock_guard<std::mutex> lock(queue_mutex_);
            tasks_.emplace(std::forward<F>(task));
        }
        // 通知一个在等任务的线程：有新任务了，别睡了快起来干
        condition_.notify_one();
    }

private:
    // 工作线程的主循环：不停从队列里拿任务执行
    void worker_loop();

    std::vector<std::thread> workers_;       // 所有工作线程
    std::queue<std::function<void()>> tasks_; // 任务队列
    std::mutex queue_mutex_;                  // 保护队列的锁
    std::condition_variable condition_;        // 条件变量——用来让线程休眠/唤醒
    bool stop_ = false;                        // 停止标记
};

#endif // THREADPOOL_H
