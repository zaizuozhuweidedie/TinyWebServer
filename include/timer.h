#ifndef TIMER_H
#define TIMER_H

/*
 * 定时器管理
 *
 * 这东西解决什么问题？
 * 你想啊，有些用户连上服务器之后啥也不干，或者网络断了服务器也不知道。
 * 如果不管这些"死连接"，它们会一直占用资源。
 *
 * 定时器的思路就是：
 *   给每个连接设一个"过期时间"，到点了还没动静就关掉它。
 * 每次有数据来往就"续命"一下，往后推过期时间。
 *
 * 我用的数据结构是小根堆（std::priority_queue）。
 * 为啥不用链表？因为链表找最早过期的连接要 O(n)，
 * 堆的话直接取堆顶就是最早过期的，O(1)。
 *
 * 缺点是调整已存在节点的过期时间不方便，但我这里的做法是：
 * 不调整，而是 push 一个新的节点进去，旧的不管它。
 * 到时间 pop 出来的时候检查一下这个连接还活着没，活着就说明是旧的，扔掉。
 */

#include <chrono>
#include <functional>
#include <queue>

// 一个定时器节点：啥时候过期 + 过期后干点啥
struct TimerNode {
    int fd;                                    // 对应的连接
    size_t expire_time;                        // 过期时间戳（毫秒）
    std::function<void()> callback;            // 超时后要执行的操作
    int id;                                    // 唯一 ID，用来判断是不是过期节点

    // 自定义比较：堆顶放"过期时间最大"还是"最小"？
    // priority_queue 默认是大顶堆，我需要小顶堆（最早过期的在堆顶）
    // 所以比较逻辑反过来
    bool operator<(const TimerNode& other) const {
        return expire_time > other.expire_time;
    }
};

class TimerManager {
public:
    TimerManager();
    ~TimerManager();

    // 添加一个定时器：fd 关闭后执行 callback，timeout_ms 毫秒后过期
    // 返回这个定时器的 ID（后面用来判断是否是过期节点）
    int add_timer(int fd, int timeout_ms, std::function<void()> callback);

    // 删除某个 fd 的所有定时器（连接正常关闭时调用）
    void del_timer(int fd);

    // 更新某个 fd 的过期时间（收到数据时调用，给它"续命"）
    void update_timer(int fd, int timeout_ms);

    // 处理所有到期的定时器（返回下一个到期还要多久，给 epoll_wait 用）
    // 返回 0 表示没有定时器
    int tick();

    // 堆里还有多少定时器
    int size() const { return timer_count_; }

private:
    // 真正存定时器的地方
    std::priority_queue<TimerNode> timer_heap_;
    int timer_count_ = 0;     // 定时器数量
    int next_id_ = 0;         // 下一个定时器 ID
};

#endif // TIMER_H
