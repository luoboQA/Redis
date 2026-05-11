#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/ip.h>

// 普通消息打印到stderr
static void msg(const char *msg) {
    fprintf(stderr, "%s\n", msg);
}

// 错误处理函数
static void die(const char *msg) {
    int err = errno;          // errno 是全局变量,记录最后一个系统调用的错误码,保存当前errno
    fprintf(stderr, "[%d] %s\n", err, msg);  // 输出错误信息
    abort();                  // 异常终止，立即产生core dump，保留现场便于调试
}

// 处理客户端连接：读取数据，回复消息
static void do_something(int connfd) {
    char rbuf[64] = {};                     // 接收缓冲区
    ssize_t n = read(connfd, rbuf, sizeof(rbuf) - 1);  // 读取客户端数据
    if (n < 0) {
        msg("read() error");
        return;
    }
    fprintf(stderr, "client says: %s\n", rbuf);  // 打印客户端消息

    char wbuf[] = "world";                   // 回复内容
    write(connfd, wbuf, strlen(wbuf));       // 发送给客户端
}

int main() {
    // 1. 创建TCP socket
    int fd = socket(AF_INET, SOCK_STREAM, 0);  // AF_INET: IPv4, SOCK_STREAM: TCP
    if (fd < 0) {
        die("socket()");
    }

    // 2. 设置socket选项：允许端口重用,服务器崩溃后，操作系统会保留端口几分钟（TIME_WAIT状态）设置SO_REUSEADDR避免"Address already in use"错误
    int val = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));

    // 3. 绑定地址和端口
    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;               // IPv4
    addr.sin_port = ntohs(1234);             // 端口1234，转为网络字节序
    addr.sin_addr.s_addr = ntohl(0);         // IP地址 0.0.0.0，监听所有网络接口
    int rv = bind(fd, (const struct sockaddr *)&addr, sizeof(addr));
    if (rv) {
        die("bind()");
    }

    /*4. 开始监听，SOMAXCONN是系统允许的最大等待连接数,调用listen()后，
    socket成为被动socket（只能接受连接，不能主动连接）
    内核开始接受连接请求，放入已完成连接队列
    */ 
    rv = listen(fd, SOMAXCONN);
    if (rv) {
        die("listen()");
    }

    // 5. 主循环：依次处理每个客户端连接
    while (true) {
        struct sockaddr_in client_addr = {};
        socklen_t addrlen = sizeof(client_addr);
        // accept: 接受客户端连接，返回新的socket fd用于通信
        int connfd = accept(fd, (struct sockaddr *)&client_addr, &addrlen);
        if (connfd < 0) {
            continue;   // 出错则跳过，继续等待下一个连接
        }

        do_something(connfd);  // 处理这个连接
        close(connfd);         // 关闭连接
    }

    return 0;
}