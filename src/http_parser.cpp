/*
 * HTTP 解析器的实现
 *
 * 有限状态机这块是我当时认为最难理解的部分，其实说白了就是：
 * switch-case + 一个存状态的变量，每次处理一个字符，决定"现在去哪"。
 *
 * 具体到 HTTP 请求：
 *   状态机过程：空 → 解析请求行 → 解析头部 → 解析完了
 *
 * 每个状态里遇到 \r\n 就代表"这一行结束"，切到下一个状态。
 * 注意是 \r\n（回车+换行），不是单独的 \n，这是 HTTP 协议的规定。
 */

#include "http_parser.h"
#include <cstring>
#include <sstream>
#include <iostream>

HttpParser::HttpParser() {
    reset();
}

void HttpParser::reset() {
    state_ = ParseState::REQUEST_LINE;
    request_ = HttpRequest();
    request_line_.clear();
    header_line_.clear();
    current_header_name_.clear();
}

/*
 * feed 是外部调用的入口
 * 它传进来的 data 可能是完整的请求，也可能只是请求的一部分（TCP 粘包拆包）
 * 所以我们得用一个 while 循环挨个处理字符
 */
bool HttpParser::feed(const char* data, int len) {
    for (int i = 0; i < len; ++i) {
        char c = data[i];
        bool done = false;

        switch (state_) {
            case ParseState::REQUEST_LINE:
                done = parse_request_line(c);
                break;
            case ParseState::HEADERS:
                done = parse_header(c);
                break;
            case ParseState::FINISH:
            case ParseState::ERROR:
                return true;
            default:
                break;
        }

        if (state_ == ParseState::ERROR) {
            return false; // 出错了，调用方应该断开连接
        }

        if (done) {
            return true;
        }
    }

    return false; // 喂进去的数据处理完了，但还没解析完，下次继续
}

/*
 * 解析请求行
 * 请求行长这样：GET /index.html HTTP/1.1\r\n
 *
 * 一个字符一个字符往 request_line_ 里塞，
 * 直到遇到 \r（回车），下一个字符如果是 \n，就说明请求行结束了。
 */
bool HttpParser::parse_request_line(char c) {
    if (request_line_.empty() && (c == ' ' || c == '\r' || c == '\n')) {
        // 跳过开头的空白字符
        return false;
    }

    if (c == '\r') {
        // \r 表示回车，等下一个字符看看是不是 \n
        return false;
    }

    if (c == '\n') {
        // 换行——请求行结束了，开始解析
        process_request_line();

        // 如果请求行解析失败，直接返回
        if (state_ == ParseState::ERROR) {
            return false;
        }

        // 进到头部解析阶段，返回 false 表示还没解析完（要接着解析头部）
        state_ = ParseState::HEADERS;
        return false;
    }

    // 普通字符，加到 request_line_ 里
    request_line_ += c;
    return false;
}

/*
 * 解析头部字段
 * 头部长这样：Host: localhost\r\nUser-Agent: curl/7.68\r\n\r\n
 *
 * 注意头部结束的标志：连续的 \r\n\r\n，也就是一个空行。
 * 看到空行就意味着头部解析完毕，后面就是 Body 了。
 */
bool HttpParser::parse_header(char c) {
    if (c == '\r') {
        return false; // 等 \n
    }

    if (c == '\n') {
        if (header_line_.empty()) {
            // 空行 = \r\n\r\n 的后半段，表示头部结束
            // GET 请求没有 body，直接进 FINISH
            state_ = ParseState::FINISH;
            return true;
        }

        // 把这一行头部解析成 key: value
        auto colon_pos = header_line_.find(':');
        if (colon_pos != std::string::npos) {
            std::string key = header_line_.substr(0, colon_pos);
            std::string value = header_line_.substr(colon_pos + 1);

            // 去掉 value 前面的空格（"Host: localhost" → "localhost"）
            if (!value.empty() && value[0] == ' ') {
                value = value.substr(1);
            }

            request_.headers[key] = value;
            request_.header_count++;
        }

        header_line_.clear();
        return false;
    }

    header_line_ += c;
    return false;
}

/*
 * 把 "GET /index.html HTTP/1.1" 拆成三部分
 * 用空格分割就完事了
 */
void HttpParser::process_request_line() {
    std::istringstream iss(request_line_);

    iss >> request_.method;
    iss >> request_.path;
    iss >> request_.version;

    // 如果是 GET / HTTP/1.1 这种，把 / 保留就行
    // 如果是 GET /index.html HTTP/1.1，path 就是 /index.html

    if (request_.method.empty() || request_.path.empty()) {
        std::cerr << "[HttpParser] 请求行格式异常：" << request_line_ << std::endl;
        state_ = ParseState::ERROR;
        return;
    }

    // 限制：只支持 GET
    if (request_.method != "GET") {
        std::cerr << "[HttpParser] 不支持的方法：" << request_.method << std::endl;
        state_ = ParseState::ERROR;
        return;
    }

    std::cout << "[HttpParser] 解析到请求：[" << request_.method
              << "] " << request_.path << std::endl;
}
