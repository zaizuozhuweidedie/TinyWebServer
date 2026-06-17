/*
 * 工具函数的实现
 *
 * 这里主要就是 RAII 风格的 epoll 封装 + 一些杂七杂八的辅助函数。
 * 写这段的时候我脑子里一直想着"万一我忘了 close 会怎么样"，
 * 所以干脆搞了个 EpollManager 自动搞定。
 */

#include "util.h"
#include <cstring>      // strerror
#include <iostream>     // cerr
#include <unistd.h>     // close
#include <fcntl.h>      // fcntl(F_GETFL, F_SETFL)
#include <sys/epoll.h>  // epoll_xxx
#include <sys/socket.h>
#include <netinet/in.h> // sockaddr_in

// ── 错误处理 ──

void die(const std::string& msg) {
    perror(msg.c_str());
    exit(EXIT_FAILURE);
}

// ── 创建监听 socket ──

int create_listen_socket(int port) {
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        die("socket() 创建失败");
    }

    int opt = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        die("setsockopt(SO_REUSEADDR) 失败");
    }

    struct sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    if (bind(listen_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
        die("bind() 失败——端口可能被占用了");
    }

    if (listen(listen_fd, 128) < 0) {
        die("listen() 失败");
    }

    return listen_fd;
}

// ── 设置非阻塞 ──

void set_nonblocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        die("fcntl(F_GETFL) 失败");
    }
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) {
        die("fcntl(F_SETFL, O_NONBLOCK) 失败");
    }
}

// ══════════════════════════════════════
// EpollManager 实现
// ══════════════════════════════════════

EpollManager::EpollManager()
    : epoll_fd_(epoll_create1(0))
{
    if (epoll_fd_ < 0) {
        die("epoll_create1 失败——可能系统限制了 epoll 实例数");
    }
}

EpollManager::~EpollManager() {
    if (epoll_fd_ >= 0) {
        close(epoll_fd_);
    }
}

EpollManager::EpollManager(EpollManager&& other) noexcept
    : epoll_fd_(other.epoll_fd_)
{
    other.epoll_fd_ = -1;
}

EpollManager& EpollManager::operator=(EpollManager&& other) noexcept {
    if (this != &other) {
        if (epoll_fd_ >= 0) {
            close(epoll_fd_);
        }
        epoll_fd_ = other.epoll_fd_;
        other.epoll_fd_ = -1;
    }
    return *this;
}

/*
 * 注意：以下封装不调 die()，因为 die() 里调 exit() 会在线程池里导致死锁
 * 而且 epoll 函数调用失败通常不是致命错误（比如 fd 已经被关了），
 * 记个日志就行了，服务器继续跑
 */

void EpollManager::add_fd(int fd, uint32_t events) const {
    struct epoll_event ev;
    ev.events = events;
    ev.data.fd = fd;
    if (epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, fd, &ev) < 0) {
        std::cerr << "[Epoll] ADD 失败 fd=" << fd << " err=" << strerror(errno) << std::endl;
    }
}

void EpollManager::mod_fd(int fd, uint32_t events) const {
    struct epoll_event ev;
    ev.events = events;
    ev.data.fd = fd;
    if (epoll_ctl(epoll_fd_, EPOLL_CTL_MOD, fd, &ev) < 0) {
        std::cerr << "[Epoll] MOD 失败 fd=" << fd << " err=" << strerror(errno) << std::endl;
    }
}

void EpollManager::del_fd(int fd) const {
    if (epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, fd, nullptr) < 0) {
        // fd 可能已经被关了，这不致命，记一下日志就好
        std::cerr << "[Epoll] DEL 失败 fd=" << fd << " err=" << strerror(errno) << std::endl;
    }
}

int EpollManager::wait(struct epoll_event* events, int max_events, int timeout_ms) const {
    int n = epoll_wait(epoll_fd_, events, max_events, timeout_ms);
    if (n < 0) {
        if (errno == EINTR) {
            return 0;
        }
        // epoll_wait 失败比较少见，记日志但不退出
        std::cerr << "[Epoll] wait 失败 err=" << strerror(errno) << std::endl;
    }
    return n;
}
