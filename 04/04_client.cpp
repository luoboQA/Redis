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

// 确保读取完整数据（同server）
static int32_t read_full(int fd, char *buf, size_t n) {
    while (n > 0) {
        ssize_t rv = read(fd, buf, n); 
        if (rv <= 0) {
            return -1; 
        }
        assert((size_t)rv <= n); 
        n -= (size_t)rv; 
        buf += rv; 
    }
    return 0;
}

// 写完整数据（同server）
static int32_t write_all(int fd, const char *buf, size_t n) {
    while (n > 0) {
        ssize_t rv = write(fd, buf, n);
        if (rv <= 0) {
            return -1;
        }
        assert((size_t)rv <= n);
        n -= (size_t)rv;
        buf += rv;
    }
    return 0;
}

const size_t k_max_msg = 4096; // 最大消息大小限制

// 发送请求并接收响应
static int32_t query(int fd, const char *text) {
    uint32_t len = (uint32_t)strlen(text);
    if (len > k_max_msg) {
        return -1;
    }

    // 构造请求：4字节头部 + 消息内容
    char wbuf[4 + k_max_msg];
    memcpy(wbuf, &len, 4);           // 写入长度（小端）
    memcpy(&wbuf[4], text, len);     // 写入消息
    if (int32_t err = write_all(fd, wbuf, 4 + len)) {
        return err;
    }

    // 读取响应头部（4字节）
    char rbuf[4 + k_max_msg];
    errno = 0;
    int32_t err = read_full(fd, rbuf, 4);
    if (err) {
        msg(errno == 0 ? "EOF" : "read() error");
        return err;
    }

    // 解析响应长度
    memcpy(&len, rbuf, 4);
    if (len > k_max_msg) {
        msg("too long");
        return -1;
    }

    // 读取响应主体
    err = read_full(fd, &rbuf[4], len);
    if (err) {
        msg("read() error");
        return err;
    }

    // 打印响应内容
    printf("server says: %.*s\n", len, &rbuf[4]);
    return 0;
}

int main() {
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        die("socket()");
    }

    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = ntohs(1234);
    addr.sin_addr.s_addr = ntohl(INADDR_LOOPBACK);  // 127.0.0.1
    int rv = connect(fd, (const struct sockaddr *)&addr, sizeof(addr));
    if (rv) {
        die("connect");
    }

    // 在同一个连接上连续发送多个请求
    int32_t err = query(fd, "hello1");
    if (err) goto L_DONE;
    err = query(fd, "hello2");
    if (err) goto L_DONE;
    err = query(fd, "hello3");
    if (err) goto L_DONE;

L_DONE:
    close(fd);
    return 0;
}