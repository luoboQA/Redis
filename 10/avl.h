#pragma once

#include <stddef.h>
#include <stdint.h>

// AVL树节点（侵入式设计）
struct AVLNode {
    AVLNode *parent = NULL;  // 父节点指针
    AVLNode *left = NULL;    // 左子节点
    AVLNode *right = NULL;   // 右子节点
    uint32_t height = 0;     // 子树高度（用于平衡计算）
    uint32_t cnt = 0;        // 子树节点数量（用于按排名查找）
};

// 初始化节点
inline void avl_init(AVLNode *node) {
    node->left = node->right = node->parent = NULL;
    node->height = 1;
    node->cnt = 1;           // 单个节点计数为1
}

// 辅助函数：安全获取高度和计数
inline uint32_t avl_height(AVLNode *node) { 
    return node ? node->height : 0; 
}
inline uint32_t avl_cnt(AVLNode *node) { 
    return node ? node->cnt : 0; 
}

// 公共API
AVLNode *avl_fix(AVLNode *node);  // 从指定节点向上修复平衡
AVLNode *avl_del(AVLNode *node);  // 删除节点并返回新根