#ifndef UTIL_H
#define UTIL_H

/*
 * 工具类 + RAII 封装
 *
 * 说白了 RAII 就是"资源在构造函数拿，在析构函数还"
 * 这么搞的好处是——你就算忘了 close socket，或者中间抛异常了，
 * 析构函数也会自动把资源释放掉，不会泄漏。
 *
 * 这套代码里我封装了：
 *   - Socket 的创建和关闭
 *   - epoll 相关操作
 *   - 设置非阻塞 IO
 *   - 错误处理
 */

#include <string>
#include <stdexcept>
#include <cstdint>

// 把 errno 转成可读的错误信息抛异常，比直接 exit 强
void die(const std::string& msg);

// 创建监听 socket，bind + listen 一步到位
// port: 监听端口，比如 8080、80
// 返回 socket 文件描述符
int create_listen_socket(int port);

// 把 fd 设置成非阻塞模式
// 非阻塞就是说 epoll_wait 告诉你"可以读"了，你 read 的时候就算没数据也立即返回，不会卡住
void set_nonblocking(int fd);

// RAII 封装：把 epoll fd 包起来，析构自动 close
class EpollManager {
public:
    EpollManager();
    ~EpollManager();

    // 不让复制，这很重要——如果两个对象同时持有一个 fd，析构时就会 double close
    EpollManager(const EpollManager&) = delete;
    EpollManager& operator=(const EpollManager&) = delete;

    // 允许移动（转移 fd 的所有权）
    EpollManager(EpollManager&& other) noexcept;
    EpollManager& operator=(EpollManager&& other) noexcept;

    // 把 fd 注册到 epoll 实例，监听 events 指定的事件（如 EPOLLIN）
    void add_fd(int fd, uint32_t events) const;

    // 修改已注册 fd 的监听事件
    void mod_fd(int fd, uint32_t events) const;

    // 从 epoll 实例里移除 fd
    void del_fd(int fd) const;

    // 等待事件发生，返回就绪的事件数组——会阻塞，但可以通过 timeout 控制
    // timeout: -1 一直等，0 立即返回，>0 等多少毫秒
    int wait(struct epoll_event* events, int max_events, int timeout_ms) const;

    // 拿到原始的 epoll fd，给底层操作用的
    int get_fd() const { return epoll_fd_; }

private:
    int epoll_fd_;  // -1 表示"没有有效资源"
};

#endif // UTIL_H
