#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/ip.h>

// 错误处理函数
static void die(const char *msg) {
    int err = errno;          // errno 是全局变量,记录最后一个系统调用的错误码,保存当前errno
    fprintf(stderr, "[%d] %s\n", err, msg);  // 输出错误信息
    abort();                  // 异常终止，立即产生core dump，保留现场便于调试
}

int main() {
    /*
    1. 创建TCP socket:
    文件描述符是Unix哲学"一切皆文件"的体现，socket也像文件一样读写
       socket()函数创建一个新的套接字，返回一个文件描述符。
       参数说明：
         - AF_INET：使用IPv4协议族
         - SOCK_STREAM：流式套接字，提供可靠、有序、面向连接的字节流服务
         - 0：协议参数，通常为0表示使用默认协议（TCP）
    */ 
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        die("socket()");
    }

    // 2. 设置服务器地址（本机127.0.0.1:1234）
    struct sockaddr_in addr = {};  // 初始化为0
    addr.sin_family = AF_INET;      // IPv4
    addr.sin_port = ntohs(1234);    // 端口1234
    addr.sin_addr.s_addr = ntohl(INADDR_LOOPBACK);  // 127.0.0.1
    
    // 3. 连接服务器
    int rv = connect(fd, (const struct sockaddr *)&addr, sizeof(addr));
    if (rv) {
        die("connect");
    }

    // 4. 发送消息 "hello"
    char msg[] = "hello";
    write(fd, msg, strlen(msg));

    // 5. 接收服务器回复
    char rbuf[64] = {};
    ssize_t n = read(fd, rbuf, sizeof(rbuf) - 1);
    if (n < 0) {
        die("read");
    }
    printf("server says: %s\n", rbuf);  // 应该输出 "world"
    
    // 6. 关闭连接
    close(fd);
    return 0;
}