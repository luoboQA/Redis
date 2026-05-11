#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/ip.h>

static void msg(const char *msg) {
    fprintf(stderr, "%s\n", msg);
}

static void die(const char *msg) {
    int err = errno;
    fprintf(stderr, "[%d] %s\n", err, msg);
    abort();
}

/* 
每个消息 = [4字节长度] + [消息内容]
          └─ 小端序 ─┘  └─ 变长数据 ─┘ 
*/

const size_t k_max_msg = 4096;  // 最大消息大小限制

// 读取完整数据：循环read直到读满n字节
// 因为TCP流式传输，一次read可能只收到部分数据
static int32_t read_full(int fd, char *buf, size_t n) {
    while (n > 0) {
        ssize_t rv = read(fd, buf, n); // 可能一次读不完
        if (rv <= 0) {
            return -1; // 错误或连接关闭
        }
        assert((size_t)rv <= n); // 读到的字节数不超过剩余字节数
        n -= (size_t)rv; // 剩余需要读取的字节
        buf += rv; // 移动缓冲区指针
    }
    return 0;
}

// 发送完整数据：循环write直到发完n字节
static int32_t write_all(int fd, const char *buf, size_t n) {
    while (n > 0) {
        ssize_t rv = write(fd, buf, n); // 可能只发送部分
        if (rv <= 0) {
            return -1;  // 错误
        }
        assert((size_t)rv <= n);
        n -= (size_t)rv;
        buf += rv;
    }
    return 0;
}

// 处理单个请求（遵循协议格式）
static int32_t one_request(int connfd) {
    // 1. 先读取4字节头部（消息长度）
    char rbuf[4 + k_max_msg];
    errno = 0;
    int32_t err = read_full(connfd, rbuf, 4);
    if (err) {
        msg(errno == 0 ? "EOF" : "read() error");
        return err;
    }

    // 2. 解析长度（假设小端字节序，x86环境）
    uint32_t len = 0;
    memcpy(&len, rbuf, 4); // 把 rbuf 的前 4 个字节复制到 len 中
    if (len > k_max_msg) {
        msg("too long");
        return -1;
    }

    // 3. 根据长度读取消息体
    err = read_full(connfd, &rbuf[4], len);
    if (err) {
        msg("read() error");
        return err;
    }

    // 4. 处理请求（打印客户端消息）
    fprintf(stderr, "client says: %.*s\n", len, &rbuf[4]);

    // 5. 回复消息（同样使用协议格式）
    const char reply[] = "world";
    char wbuf[4 + sizeof(reply)];
    len = (uint32_t)strlen(reply);
    memcpy(wbuf, &len, 4);           // 头部：长度
    memcpy(&wbuf[4], reply, len);    // 主体：内容
    return write_all(connfd, wbuf, 4 + len);
}

int main() {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        die("socket()");
    }

    // SO_REUSEADDR允许端口复用，避免"Address already in use"
    int val = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));

    // bind: 绑定到1234端口，0.0.0.0接受任意网卡的连接
    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = ntohs(1234);
    addr.sin_addr.s_addr = ntohl(0);
    int rv = bind(fd, (const sockaddr *)&addr, sizeof(addr));
    if (rv) {
        die("bind()");
    }

    // listen: 开始监听
    rv = listen(fd, SOMAXCONN);
    if (rv) {
        die("listen()");
    }

    // 主循环
    while (true) {
        struct sockaddr_in client_addr = {};
        socklen_t addrlen = sizeof(client_addr);
        int connfd = accept(fd, (struct sockaddr *)&client_addr, &addrlen);
        if (connfd < 0) {
            continue;
        }

        // 处理同一个连接上的多个请求（直到出错或关闭）
        while (true) {
            int32_t err = one_request(connfd);
            if (err) {
                break;  // 连接关闭或出错，跳出内层循环
            }
        }
        close(connfd);
    }

    return 0;
}
