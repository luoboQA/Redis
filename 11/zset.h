#pragma once

#include "avl.h"
#include "hashtable.h"

// 有序集合：同时支持按名称查找和按分数排序
struct ZSet {
    AVLNode *root = NULL;   // AVL树根（按score+name排序）
    HMap hmap;              // 哈希表（按name查找）
};

// 有序集合节点（同时嵌入两种索引）
struct ZNode {
    AVLNode tree;   // AVL树节点（用于排序）
    HNode   hmap;   // 哈希表节点（用于名称查找）
    double  score = 0;
    size_t  len = 0;
    char    name[0];        // 柔性数组，节省内存
};

// API
bool   zset_insert(ZSet *zset, const char *name, size_t len, double score);
ZNode *zset_lookup(ZSet *zset, const char *name, size_t len);
void   zset_delete(ZSet *zset, ZNode *node);
ZNode *zset_seekge(ZSet *zset, double score, const char *name, size_t len);
void   zset_clear(ZSet *zset);
ZNode *znode_offset(ZNode *node, int64_t offset);