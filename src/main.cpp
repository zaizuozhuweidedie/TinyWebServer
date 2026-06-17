/*
 * TinyWebServer 主程序
 *
 * 终于到这了。整个服务器的骨架：
 *
 * while (true) {
 *     epoll_wait() -> 等事件
 *     if (有新连接) -> accept() -> 注册到 epoll
 *     if (有数据可读) -> 解析 HTTP -> 发响应
 *     if (连接断开) -> 清理资源
 *     tick() -> 清理过期连接
 * }
 *
 * 这种东西叫"事件循环"——单线程（其实有线程池处理逻辑）但能并发处理成千上万个连接，
 * 就是靠 epoll 这个"多路复用"的本事。
 */

#include "util.h"
#include "threadpool.h"
#include "http_parser.h"
#include "http_response.h"
#include "timer.h"

#include <iostream>
#include <cstring>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <sys/epoll.h>
#include <sys/socket.h>

// ── 配置 ──
const int PORT = 8080;                    // 监听端口
const int MAX_EVENTS = 1024;              // epoll_wait 一次最多返回的事件数
const int THREAD_NUM = 4;                 // 线程池大小
const int TIMEOUT_MS = 60000;             // 连接超时时间（60 秒）
const int BUFFER_SIZE = 4096;             // 读缓冲区大小

// ── 全局变量 ──
// 写成全局的懒得传来传去，小项目无所谓
EpollManager epoll_mgr;                   // epoll 管理器
ThreadPool thread_pool(THREAD_NUM);       // 线程池
TimerManager timer_mgr;                   // 定时器管理器
int listen_fd;                            // 监听 socket

/*
 * 处理一个 HTTP 请求的完整流程
 * 这个函数会在线程池里跑，所以要注意线程安全
 */
void handle_client(int client_fd) {
    // ── 1. 读取请求数据 ──
    char buffer[BUFFER_SIZE];
    std::memset(buffer, 0, BUFFER_SIZE);

    int nread = read(client_fd, buffer, BUFFER_SIZE - 1);
    if (nread <= 0) {
        // 读不到数据，说明连接已经关闭或者出错了
        // 出错的连接要关掉，否则会一直占着 fd
        close(client_fd);
        epoll_mgr.del_fd(client_fd);
        timer_mgr.del_timer(client_fd);
        return;
    }

    // ── 2. 更新定时器（续命） ──
    // 还能读到数据说明这个连接还活着
    timer_mgr.update_timer(client_fd, TIMEOUT_MS);

    // ── 3. 解析 HTTP 请求 ──
    HttpParser parser;
    bool parse_ok = parser.feed(buffer, nread);

    if (!parse_ok || parser.state() == ParseState::ERROR) {
        // 解析失败，返回 400 Bad Request
        std::string bad_request = "HTTP/1.1 400 Bad Request\r\n"
                                  "Content-Type: text/html\r\n"
                                  "Content-Length: 0\r\n"
                                  "Connection: close\r\n\r\n";
        write(client_fd, bad_request.data(), bad_request.size());
        close(client_fd);
        epoll_mgr.del_fd(client_fd);
        timer_mgr.del_timer(client_fd);
        return;
    }

    // ── 4. 构造响应并发送 ──
    if (parser.state() == ParseState::FINISH) {
        std::string response = build_http_response(parser.request().path);

        // 发送响应
        // 注意：这里如果文件很大，一次 write 可能写不完
        // 但我们的静态页面都很小（小于 4KB），所以先不管分片发送的问题
        write(client_fd, response.data(), response.size());

        // ── 5. 重新注册 EPOLLIN（因为用了 EPOLLONESHOT） ──
        // 如果不重新注册，这个连接就再也不会触发事件了
        epoll_mgr.mod_fd(client_fd, EPOLLIN | EPOLLET | EPOLLONESHOT);

        // 更新定时器续命
        timer_mgr.update_timer(client_fd, TIMEOUT_MS);
    }
}

/*
 * 接受新连接
 * 每 accept 一个就把它注册到 epoll 并设一个定时器
 */
void accept_new_connection() {
    while (true) {
        struct sockaddr_in client_addr;
        socklen_t addr_len = sizeof(client_addr);

        int client_fd = accept(listen_fd, (struct sockaddr*)&client_addr, &addr_len);
        if (client_fd < 0) {
            // EAGAIN 或 EWOULDBLOCK 表示暂时没有新连接了
            // 因为是边缘触发，必须把所有连接都 accept 完
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            // 其他错误就真的出问题了
            std::cerr << "[Server] accept 失败: " << strerror(errno) << std::endl;
            break;
        }

        // 客户端套接字也要设非阻塞，不然边缘触发没法用
        set_nonblocking(client_fd);

        // 注册到 epoll，监听可读事件
        // EPOLLET: 边缘触发——只通知一次，直到你读完了所有数据
        // EPOLLONESHOT: 一个事件被处理后不再触发，直到你重新注册
        //   这是为了配合线程池——防止两个线程同时处理一个连接
        epoll_mgr.add_fd(client_fd, EPOLLIN | EPOLLET | EPOLLONESHOT);

        // 添加定时器，到时间没动静就关掉
        // 使用全局 epoll_mgr 记得要保证线程安全，但因为 epoll_mgr 的操作都是系统调用，
        // 内核会处理好并发问题
        timer_mgr.add_timer(client_fd, TIMEOUT_MS, [client_fd]() {
            std::cout << "[Timer] 连接超时，关闭 fd=" << client_fd << std::endl;
            epoll_mgr.del_fd(client_fd);
            close(client_fd);
        });

        std::cout << "[Server] 接受新连接，fd=" << client_fd << std::endl;
    }
}

int main() {
    std::cout << "╔══════════════════════════════════╗" << std::endl;
    std::cout << "║     TinyWebServer v1.0 启动中    ║" << std::endl;
    std::cout << "╚══════════════════════════════════╝" << std::endl;

    // ── 1. 创建监听 socket ──
    listen_fd = create_listen_socket(PORT);
    set_nonblocking(listen_fd);

    // ── 2. 把监听 socket 注册到 epoll ──
    // 监听 EPOLLIN：有新连接进来时会触发可读事件
    epoll_mgr.add_fd(listen_fd, EPOLLIN | EPOLLET);

    std::cout << "[Server] 监听 http://localhost:" << PORT << std::endl;

    // ── 3. 事件循环（这是服务器的核心 ──
    struct epoll_event events[MAX_EVENTS];

    while (true) {
        // 先处理过期连接
        // tick() 返回下一个定时器还有多久到期
        int next_timeout = timer_mgr.tick();
        if (next_timeout <= 0) {
            // 没有定时器或者已经过期了，设个保底值
            next_timeout = 500;
        }

        // 等事件发生或者超时
        int n = epoll_mgr.wait(events, MAX_EVENTS, next_timeout);

        // 处理每个事件
        for (int i = 0; i < n; ++i) {
            int fd = events[i].data.fd;

            if (fd == listen_fd) {
                // 监听 socket 有事件 → 有新连接
                accept_new_connection();
            } else {
                // 客户端有事件
                if (events[i].events & EPOLLIN) {
                    // 有数据可读，丢到线程池处理
                    thread_pool.enqueue([fd]() {
                        handle_client(fd);
                    });
                }

                // 连接出错或对端关闭
                if (events[i].events & (EPOLLERR | EPOLLHUP)) {
                    std::cout << "[Server] 连接异常，关闭 fd=" << fd << std::endl;
                    epoll_mgr.del_fd(fd);
                    close(fd);
                    timer_mgr.del_timer(fd);
                }
            }
        }
    }

    // while 是死循环，正常走不到这里
    close(listen_fd);
    return 0;
}
