cmake_minimum_required(VERSION 3.10)
project(TinyWebServer)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 把 src 目录下所有 .cpp 文件都编译进来
file(GLOB SOURCES src/*.cpp)

add_executable(webserver ${SOURCES})

# 头文件路径
target_include_directories(webserver PRIVATE include)
