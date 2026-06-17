#ifndef HTTP_PARSER_H
#define HTTP_PARSER_H

/*
 * HTTP 请求解析器
 *
 * 这玩意儿干的事就是：把浏览器发过来的一大段字符"GET /index.html HTTP/1.1\r\n..."
 * 按照 HTTP 协议拆开，提取出"请求方法"、"路径"、"版本号"、各种"头字段"。
 *
 * 我用的办法叫"有限状态机"——说人话就是：一个字符一个字符地读，
 * 读完一个字符后根据当前状态决定下一步去哪，有点像走迷宫。
 *
 * 为什么不用现成的库？因为面！试！官！就！爱！问！这！个！
 */

#include <string>
#include <unordered_map>

// 解析状态——当前读到哪一步了
enum class ParseState {
    REQUEST_LINE,   // 正在解析请求行：GET /index.html HTTP/1.1
    HEADERS,        // 正在解析头部字段：Host: localhost
    BODY,           // （GET 请求一般没有 body，POST 才有）
    FINISH,         // 解析完了
    ERROR           // 解析出错了（格式不对）
};

// 解析完之后的 HTTP 请求
struct HttpRequest {
    std::string method;                              // GET / POST ...
    std::string path;                                // /index.html
    std::string version;                             // HTTP/1.1
    std::unordered_map<std::string, std::string> headers;  // 所有的请求头
    int header_count = 0;                            // 统计一下头字段数量，调试用
};

class HttpParser {
public:
    HttpParser();

    // 往解析器里投喂数据
    // 一次没解析完不要紧，下次接着喂——这就是状态机的意义
    // 返回 true 表示解析完了，false 表示还没完
    bool feed(const char* data, int len);

    // 当前解析状态
    ParseState state() const { return state_; }

    // 解析结果
    const HttpRequest& request() const { return request_; }

    // 重置，准备解析下一个请求
    void reset();

private:
    // 这些是内部状态机用的函数
    bool parse_request_line(char c);  // 处理请求行的一个字符
    bool parse_header(char c);        // 处理头部的一个字符
    void process_request_line();      // 把 request_line_ 拆成 method / path / version

    ParseState state_;
    HttpRequest request_;

    // 临时存储正在解析的行
    std::string request_line_;        // "GET /index.html HTTP/1.1"
    std::string header_line_;         // "Host: localhost"
    std::string current_header_name_; // 当前头字段的名字（遇到冒号时确定）
};

#endif // HTTP_PARSER_H
