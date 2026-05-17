#include "heap.h"

/*
堆是一种完全二叉树，通常用数组存储，满足以下性质：
1. 父节点的值小于等于子节点的值（最小堆）
2. 树是完全的（除了最后一层，其他层都满足） 

树结构：              数组存储：
                    索引:   0    1    2    3    4    5    6
        50           值:    50   30   70   20   40   60   80
       /  \
      30   70
     /  \  / \
    20 40 60 80

树结构：              数组存储：
                    索引:   0    1    2    3    4    5    6
                     值：   20   30   50   40   60   70   80               
        20
       /  \
      30   50
     /  \  / \
    40 60 70 80

存储规则：从上到下，从左到右

我们可以通过计算索引找父子关系：
父节点索引: (i + 1) / 2 - 1
左子节点索引: i * 2 + 1
右子节点索引: i * 2 + 2
*/
// 父节点索引计算
static size_t heap_parent(size_t i) {
    return (i + 1) / 2 - 1;
}
// 左子节点索引计算
static size_t heap_left(size_t i) {
    return i * 2 + 1;
}
// 右子节点索引计算
static size_t heap_right(size_t i) {
    return i * 2 + 2;
}

// 上浮
static void heap_up(HeapItem *a, size_t pos) {
    HeapItem t = a[pos];
    // 不断与父节点比较，如果比父节点小，就交换
    while (pos > 0 && a[heap_parent(pos)].val > t.val) {
        a[pos] = a[heap_parent(pos)];
        *a[pos].ref = pos;   // 更新反向指针
        pos = heap_parent(pos);
    }
    a[pos] = t;
    *a[pos].ref = pos;
}

// 下沉
static void heap_down(HeapItem *a, size_t pos, size_t len) {
    HeapItem t = a[pos];
    while (true) {
        size_t l = heap_left(pos);
        size_t r = heap_right(pos);
        size_t min_pos = pos;
        uint64_t min_val = t.val;
        
        // 找到父节点和两个子节点中最小的
        if (l < len && a[l].val < min_val) {
            min_pos = l;
            min_val = a[l].val;
        }
        if (r < len && a[r].val < min_val) {
            min_pos = r;
        }
        if (min_pos == pos) {
            break;  // 已经是最小值
        }
        // 与最小的子节点交换
        a[pos] = a[min_pos];
        *a[pos].ref = pos;
        pos = min_pos;
    }
    a[pos] = t;
    *a[pos].ref = pos;
}

void heap_update(HeapItem *a, size_t pos, size_t len) {
    // 如果比父节点小，上浮；否则下沉
    if (pos > 0 && a[heap_parent(pos)].val > a[pos].val) {
        heap_up(a, pos);
    } else {
        heap_down(a, pos, len);
    }
}