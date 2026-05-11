// stdlib
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
// system
#include <fcntl.h>
#include <poll.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/ip.h>
// C++
#include <vector>


static void msg(const char *msg) {
    fprintf(stderr, "%s\n", msg);
}

static void msg_errno(const char *msg) {
    fprintf(stderr, "[errno:%d] %s\n", errno, msg);
}

static void die(const char *msg) {
    fprintf(stderr, "[%d] %s\n", errno, msg);
    abort();
}

// 将socket设置为非阻塞模式
// 非阻塞I/O: 读写操作不会阻塞进程，如果数据未就绪立即返回EAGAIN错误
static void fd_set_nb(int fd) {
    errno = 0;
    int flags = fcntl(fd, F_GETFL, 0); // 获取当前文件描述符标志
    if (errno) {
        die("fcntl error");
        return;
    }

    flags |= O_NONBLOCK;    // 添加非阻塞标志

    errno = 0;
    (void)fcntl(fd, F_SETFL, flags);  // 设置新标志
    if (errno) {
        die("fcntl error");
    }
}

const size_t k_max_msg = 32 << 20;  // 32MB，大于内核缓冲区

// 每个客户端连接对应一个Conn对象，包含所有状态
struct Conn {
    int fd = -1;                    // socket文件描述符

    bool want_read = false;         // 是否想读数据
    bool want_write = false;        // 是否想写数据
    bool want_close = false;        // 是否需要关闭连接
    // 缓冲区
    std::vector<uint8_t> incoming;  // 接收到的原始数据
    std::vector<uint8_t> outgoing;  // 待发送的响应数据
};

// 向缓冲区尾部追加数据
static void buf_append(std::vector<uint8_t> &buf, const uint8_t *data, size_t len) {
    buf.insert(buf.end(), data, data + len);
}

// 从缓冲区头部移除n字节（已处理的数据）
static void buf_consume(std::vector<uint8_t> &buf, size_t n) {
    buf.erase(buf.begin(), buf.begin() + n);
}

// 当监听socket有连接请求时调用
static Conn *handle_accept(int fd) {
    // accept接受新连接
    struct sockaddr_in client_addr = {};
    socklen_t addrlen = sizeof(client_addr);
    int connfd = accept(fd, (struct sockaddr *)&client_addr, &addrlen);
    if (connfd < 0) {
        msg_errno("accept() error");
        return NULL;
    }
    
    // 打印客户端IP和端口
    uint32_t ip = client_addr.sin_addr.s_addr;
    fprintf(stderr, "new client from %u.%u.%u.%u:%u\n",
        ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, ip >> 24,
        ntohs(client_addr.sin_port)
    );

    // 将连接也设置为非阻塞模式
    fd_set_nb(connfd);

    // 创建Conn对象保存连接状态
    Conn *conn = new Conn();
    conn->fd = connfd;
    conn->want_read = true;     // 初始状态：等待读取客户端消息
    return conn;
}

// 尝试解析和处理一个完整的请求（如果数据足够）
// 返回值: true=成功处理了一个请求, false=数据不足或出错
static bool try_one_request(Conn *conn) {
    // 1. 检查是否有足够的头部数据（4字节长度）
    if (conn->incoming.size() < 4) {
        return false;   // 数据不足，继续等待读取
    }
    
    // 2. 解析消息长度
    uint32_t len = 0;
    memcpy(&len, conn->incoming.data(), 4);
    if (len > k_max_msg) {
        msg("too long");
        conn->want_close = true;
        return false;
    }
    
    // 3. 检查消息体是否完整
    if (4 + len > conn->incoming.size()) {
        return false;   // 消息体还没收完，继续等待
    }
    
    // 4. 获取请求数据（跳过4字节头部）
    const uint8_t *request = &conn->incoming[4];

    // 5. 应用逻辑：打印请求
    printf("client says: len:%d data:%.*s\n",
        len, len < 100 ? len : 100, request);

    // 6. 生成响应（回显相同的消息）
    buf_append(conn->outgoing, (const uint8_t *)&len, 4);
    buf_append(conn->outgoing, request, len);

    // 7. 从输入缓冲区中移除已处理的消息
    buf_consume(conn->incoming, 4 + len);
    
    return true;    // 成功处理一个请求
}

// 当socket可写时调用（发送响应数据）
static void handle_write(Conn *conn) {
    assert(conn->outgoing.size() > 0);
    
    // 非阻塞写：尝试发送所有数据
    ssize_t rv = write(conn->fd, &conn->outgoing[0], conn->outgoing.size());
    
    // EAGAIN/EWOULDBLOCK 表示内核写缓冲区满了，需要稍后重试
    if (rv < 0 && errno == EAGAIN) {
        return; // 实际上还未就绪，保持want_write=true等待下次poll
    }
    if (rv < 0) {
        msg_errno("write() error");
        conn->want_close = true;
        return;
    }

    // 移除已成功发送的数据
    buf_consume(conn->outgoing, (size_t)rv);

    // 更新事件意图
    if (conn->outgoing.size() == 0) {   // 所有数据都已发送完毕
        conn->want_read = true;         // 可以继续读取下一个请求了
        conn->want_write = false;
    } // else: 还有数据没发完，继续保持want_write
}

// 当socket可读时调用（接收请求数据）
static void handle_read(Conn *conn) {
    // 非阻塞读：一次最多读64KB
    uint8_t buf[64 * 1024];
    ssize_t rv = read(conn->fd, buf, sizeof(buf));
    
    // EAGAIN表示暂无数据，不是错误
    if (rv < 0 && errno == EAGAIN) {
        return; // 实际上还未就绪，等待下次poll
    }
    // 读错误
    if (rv < 0) {
        msg_errno("read() error");
        conn->want_close = true;
        return;
    }
    // EOF：客户端关闭了连接
    if (rv == 0) {
        if (conn->incoming.size() == 0) {
            msg("client closed");
        } else {
            msg("unexpected EOF");  // 客户端关闭时还有未处理的数据
        }
        conn->want_close = true;
        return;
    }
    
    // 将新读取的数据追加到输入缓冲区
    buf_append(conn->incoming, buf, (size_t)rv);

    // 循环处理：一个read可能收到多个完整的请求
    // 因为客户端可能pipeline多个请求（连续发送而不等待响应）
    while (try_one_request(conn)) {}

    // 更新事件意图
    if (conn->outgoing.size() > 0) {    // 有响应需要发送
        conn->want_read = false;        // 暂时不读取（避免发送时不停接收）
        conn->want_write = true;        // 想要发送响应
        
        // 尝试立即写入，避免等待下次poll循环
        return handle_write(conn);
    }   // else: 继续 want_read
}

// ==================== 主函数 - 事件循环 ====================
int main() {
    // ----- 1. 创建监听socket -----
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        die("socket()");
    }
    int val = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &val, sizeof(val));

    // ----- 2. 绑定 -----
    struct sockaddr_in addr = {};
    addr.sin_family = AF_INET;
    addr.sin_port = ntohs(1234);
    addr.sin_addr.s_addr = ntohl(0);    // 0.0.0.0
    int rv = bind(fd, (const sockaddr *)&addr, sizeof(addr));
    if (rv) {
        die("bind()");
    }

    // 监听socket也设置为非阻塞
    fd_set_nb(fd);

    // ----- 3. 监听 -----
    rv = listen(fd, SOMAXCONN);
    if (rv) {
        die("listen()");
    }

    // fd到Conn对象的映射表，用fd作为索引
    std::vector<Conn *> fd2conn;
    
    // ----- 4. 事件循环 -----
    std::vector<struct pollfd> poll_args;
    while (true) {
        // 准备poll参数
        poll_args.clear();
        
        // 第一个位置放监听socket，只关心POLLIN（新连接）
        struct pollfd pfd = {fd, POLLIN, 0};
        poll_args.push_back(pfd);
        
        // 其余位置放所有客户端连接的socket
        for (Conn *conn : fd2conn) {
            if (!conn) {
                continue; // 跳过已关闭的连接
            }
            struct pollfd pfd = {conn->fd, POLLERR, 0};  // POLLERR总是监听错误
            if (conn->want_read) {
                pfd.events |= POLLIN;
            }
            if (conn->want_write) {
                pfd.events |= POLLOUT;
            }
            poll_args.push_back(pfd);
        }

        // 调用poll等待事件发生，-1表示无限等待
        int rv = poll(poll_args.data(), (nfds_t)poll_args.size(), -1);
        if (rv < 0 && errno == EINTR) {
            continue;   // 被信号中断，不是错误
        }
        if (rv < 0) {
            die("poll");
        }

        // ----- 5. 处理监听socket的事件（新连接）-----
        if (poll_args[0].revents) {
            if (Conn *conn = handle_accept(fd)) {
                // 确保fd2conn数组足够（以fd为索引）
                if (fd2conn.size() <= (size_t)conn->fd) {
                    fd2conn.resize(conn->fd + 1);
                }
                assert(!fd2conn[conn->fd]); // 成功接受新连接，将连接对象存入 fd2conn 数组
                fd2conn[conn->fd] = conn;   // 以便后续通过 fd 快速找到对应的 Conn 对象
                
            }
        }

        // ----- 6. 处理客户端连接的事件 -----
        for (size_t i = 1; i < poll_args.size(); ++i) { // 跳过第0个（监听socket）
            uint32_t ready = poll_args[i].revents; // 获取就绪事件
            if (ready == 0) {
                continue; // 无事件，跳过
            }

            Conn *conn = fd2conn[poll_args[i].fd]; // 通过fd找到连接对象
            
            // 有数据可读
            if (ready & POLLIN) {
                assert(conn->want_read);
                handle_read(conn);
            }
            // 可写
            if (ready & POLLOUT) {
                assert(conn->want_write);
                handle_write(conn);
            }

            // 连接出错或应用层要求关闭
            if ((ready & POLLERR) || conn->want_close) {
                (void)close(conn->fd);
                fd2conn[conn->fd] = NULL;
                delete conn; // 释放连接对象
            }
        }
    }
    return 0;
}