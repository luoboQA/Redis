#pragma once

#include <stddef.h>
#include <stdint.h>


// heap.h
struct HeapItem {
    uint64_t val = 0;      // 到期时间戳（毫秒）
    size_t *ref = NULL;    // 指向 Entry.heap_idx 的指针（反向索引）
};

void heap_update(HeapItem *a, size_t pos, size_t len);