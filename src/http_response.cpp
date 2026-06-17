/*
 * HTTP 响应的实现
 *
 * 说白了就是把一个文件从硬盘上读出来，包上 HTTP 的头部发回去。
 * 如果文件不存在或者路径不合法，返回一个 404 页面（硬编码在代码里）。
 *
 * 安全问题：这里有个大坑——路径穿越攻击
 * 如果用户请求 GET /../../../etc/passwd HTTP/1.1，我们要挡住。
 * 所以我做了个简单的安全检查：路径里不能有 ".."
 */

#include "http_response.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <sys/stat.h> // stat 函数，判断文件是否存在

// 服务器文件的根目录
// 所有静态资源都放在这个文件夹下
const std::string BASE_PATH = "html";

// 404 页面的 HTML（硬编码，省得再建个文件）
const std::string NOT_FOUND_PAGE = R"(
<!DOCTYPE html>
<html>
<head><title>404 Not Found</title></head>
<body style="text-align:center;font-family:sans-serif;margin-top:100px;">
    <h1>404</h1>
    <p>页面找不到了...(其实是懒，还没做这个页面)</p>
    <hr>
    <p>TinyWebServer v1.0</p>
</body>
</html>
)";

std::string get_mime_type(const std::string& path) {
    // 取最后一个 . 后面的扩展名，判断 MIME 类型
    auto pos = path.find_last_of('.');
    if (pos == std::string::npos) {
        return "application/octet-stream";
    }

    std::string ext = path.substr(pos);
    if (ext == ".html" || ext == ".htm") return "text/html";
    if (ext == ".css")                   return "text/css";
    if (ext == ".js")                    return "application/javascript";
    if (ext == ".png")                   return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".gif")                   return "image/gif";
    if (ext == ".ico")                   return "image/x-icon";
    if (ext == ".json")                  return "application/json";
    if (ext == ".txt")                   return "text/plain";

    return "application/octet-stream";
}

std::string build_http_response(const std::string& path) {
    // ── 安全检查：防止路径穿越 ──
    if (path.find("..") != std::string::npos) {
        std::cerr << "[HttpResponse] 拒绝路径穿越: " << path << std::endl;
        std::string body = "<h1>403 Forbidden</h1>";
        std::ostringstream resp;
        resp << "HTTP/1.1 403 Forbidden\r\n"
             << "Content-Type: text/html\r\n"
             << "Content-Length: " << body.size() << "\r\n"
             << "Connection: keep-alive\r\n"
             << "\r\n"
             << body;
        return resp.str();
    }

    // ── 确定文件路径 ──
    // 如果请求的是 "/"，默认返回 /index.html
    std::string file_path = BASE_PATH;
    if (path == "/") {
        file_path += "/index.html";
    } else {
        file_path += path;
    }

    // ── 用 stat 判断文件是否存在 ──
    struct stat file_stat;
    if (stat(file_path.c_str(), &file_stat) < 0) {
        // 文件不存在，返回 404
        std::cerr << "[HttpResponse] 文件不存在: " << file_path << std::endl;
        std::ostringstream resp;
        resp << "HTTP/1.1 404 Not Found\r\n"
             << "Content-Type: text/html\r\n"
             << "Content-Length: " << NOT_FOUND_PAGE.size() << "\r\n"
             << "Connection: keep-alive\r\n"
             << "\r\n"
             << NOT_FOUND_PAGE;
        return resp.str();
    }

    // ── 文件存在，读取内容 ──
    std::ifstream file(file_path, std::ios::binary);
    if (!file.is_open()) {
        // 文件能 stat 但打不开（权限问题），返回 403
        std::string body = "<h1>403 Forbidden</h1>";
        std::ostringstream resp;
        resp << "HTTP/1.1 403 Forbidden\r\n"
             << "Content-Type: text/html\r\n"
             << "Content-Length: " << body.size() << "\r\n"
             << "Connection: keep-alive\r\n"
             << "\r\n"
             << body;
        return resp.str();
    }

    std::string content((std::istreambuf_iterator<char>(file)),
                         std::istreambuf_iterator<char>());
    file.close();

    // ── 拼 HTTP 响应 ──
    std::ostringstream resp;
    resp << "HTTP/1.1 200 OK\r\n"
         << "Content-Type: " << get_mime_type(file_path) << "\r\n"
         << "Content-Length: " << content.size() << "\r\n"
         << "Connection: keep-alive\r\n"
         << "\r\n"
         << content;

    std::cout << "[HttpResponse] 返回 200: " << file_path
              << " (" << content.size() << " bytes)" << std::endl;

    return resp.str();
}
