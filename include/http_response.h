#ifndef HTTP_RESPONSE_H
#define HTTP_RESPONSE_H

/*
 * HTTP 响应构造器
 *
 * 解析完请求之后就该"回话"了。
 * 这个模块负责：根据请求的路径，找到对应的文件，拼好 HTTP 响应发回去。
 *
 * 如果是 / 或 /index.html → 返回首页
 * 如果是 /xxx.html → 返回对应的 html 文件
 * 如果文件不存在 → 返回 404
 */

#include <string>

// 构造 HTTP 响应报文，返回完整的响应字符串
// path: 请求的路径（如 /index.html）
// 返回：完整的 HTTP 响应（状态行 + 头部 + 空行 + body）
std::string build_http_response(const std::string& path);

// 获取文件的 MIME 类型（让浏览器知道怎么处理这个文件）
// .html → text/html, .css → text/css, .png → image/png 等
std::string get_mime_type(const std::string& path);

#endif
