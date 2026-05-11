#include <assert.h>
#include <string.h>
#include <stdlib.h>
// proj
#include "zset.h"
#include "common.h"

// ==================== 节点创建与销毁 ====================

/**
 * 创建新的ZNode节点
 * @param name 成员名字符串
 * @param len name长度
 * @param score 分值
 * @return 新创建的ZNode指针
 */
static ZNode *znode_new(const char *name, size_t len, double score) {
    // 分配内存：结构体大小 + name长度（柔性数组）
    ZNode *node = (ZNode *)malloc(sizeof(ZNode) + len);
    assert(node);   // not a good idea in real projects
    
    avl_init(&node->tree);                              // 初始化AVL树节点
    node->hmap.next = NULL;                             // 哈希表链表指针置空
    node->hmap.hcode = str_hash((uint8_t *)name, len);  // 计算哈希值
    node->score = score;                                // 设置分值
    node->len = len;                                    // 保存name长度
    memcpy(&node->name[0], name, len);                  // 复制name到柔性数组
    return node;
}

/**
 * 删除ZNode节点，释放内存
 */
static void znode_del(ZNode *node) {
    free(node);
}

// ==================== 辅助函数 ====================

/**
 * 取两个size_t的最小值
 */
static size_t min(size_t lhs, size_t rhs) {
    return lhs < rhs ? lhs : rhs;
}

// ==================== 比较函数（核心） ====================

/**
 * 比较AVL节点和(score, name)元组的大小
 * @param lhs AVL树节点
 * @param score 要比较的分值
 * @param name 要比较的名字
 * @param len name长度
 * @return true表示 lhs < (score, name)，false表示 lhs >= (score, name)
 * 
 * 排序规则：
 * 1. 先按score升序
 * 2. score相同时，按name字典序
 * 3. name前缀相同时，短的排前面
 */
static bool zless(
    AVLNode *lhs, double score, const char *name, size_t len)
{
    ZNode *zl = container_of(lhs, ZNode, tree);
    
    // 第一优先级：比较score
    if (zl->score != score) {
        return zl->score < score;
    }
    
    // 第二优先级：比较name（字典序）
    int rv = memcmp(zl->name, name, min(zl->len, len));
    if (rv != 0) {
        return rv < 0;
    }
    
    // 第三优先级：前缀相同时，短的更小
    return zl->len < len;
}

/**
 * 比较两个AVL节点（用于树插入时的方向判断）
 * @param lhs 左节点
 * @param rhs 右节点
 * @return true表示 lhs < rhs
 */
static bool zless(AVLNode *lhs, AVLNode *rhs) {
    ZNode *zr = container_of(rhs, ZNode, tree);
    return zless(lhs, zr->score, zr->name, zr->len);
}

// ==================== AVL树操作 ====================

/**
 * 将节点插入AVL树（按(score,name)排序）
 * @param zset 有序集合
 * @param node 要插入的节点
 */
static void tree_insert(ZSet *zset, ZNode *node) {
    AVLNode *parent = NULL;         // 待插入位置的父节点
    AVLNode **from = &zset->root;   // 指向待插入位置指针的指针
    
    // BST查找插入位置
    while (*from) {
        parent = *from;
        // 根据比较结果决定向左还是向右
        from = zless(&node->tree, parent) ? &parent->left : &parent->right;
    }
    
    // 执行插入
    *from = &node->tree;
    node->tree.parent = parent;
    
    // 从插入点向上修复平衡（核心！）
    zset->root = avl_fix(&node->tree);
}

/**
 * 更新已存在节点的分值
 * 由于分值变化可能改变排序位置，需要先删除再重新插入
 * @param zset 有序集合
 * @param node 要更新的节点
 * @param score 新分值
 */
static void zset_update(ZSet *zset, ZNode *node, double score) {
    if (node->score == score) {
        return;  // 分值没变，无需操作
    }
    
    // 从树中删除节点
    zset->root = avl_del(&node->tree);
    
    // 重新初始化AVL节点（使其成为独立节点）
    avl_init(&node->tree);
    
    // 更新分值
    node->score = score;
    
    // 重新插入树（会自动放到正确位置）
    tree_insert(zset, node);
}

// ==================== 哈希表操作 ====================

/**
 * 辅助结构：用于哈希表查找
 * 包装HNode，添加name和len字段用于比较
 */
struct HKey {
    HNode node;
    const char *name = NULL;
    size_t len = 0;
};

/**
 * 哈希表比较函数
 * @param node 哈希表中的节点
 * @param key 查找用的key（HKey类型）
 * @return true表示相等，false表示不等
 */
static bool hcmp(HNode *node, HNode *key) {
    ZNode *znode = container_of(node, ZNode, hmap);
    HKey *hkey = container_of(key, HKey, node);
    
    // 长度不同，肯定不相等
    if (znode->len != hkey->len) {
        return false;
    }
    // 比较name内容
    return 0 == memcmp(znode->name, hkey->name, znode->len);
}

// ==================== 主要API ====================

/**
 * 通过name查找节点
 * @param zset 有序集合
 * @param name 要查找的名字
 * @param len name长度
 * @return 找到的ZNode指针，未找到返回NULL
 * 
 * 时间复杂度：O(1) 平均
 */
ZNode *zset_lookup(ZSet *zset, const char *name, size_t len) {
    if (!zset->root) {
        return NULL;
    }

    HKey key;
    key.node.hcode = str_hash((uint8_t *)name, len);  // 计算哈希值
    key.name = name;
    key.len = len;
    
    // 在哈希表中查找
    HNode *found = hm_lookup(&zset->hmap, &key.node, &hcmp);
    
    return found ? container_of(found, ZNode, hmap) : NULL;
}

/**
 * 插入或更新元素
 * @param zset 有序集合
 * @param name 成员名
 * @param len name长度
 * @param score 分值
 * @return false=已存在（更新了score），true=新增
 * 
 * 时间复杂度：O(log n)
 */
bool zset_insert(ZSet *zset, const char *name, size_t len, double score) {
    ZNode *node = zset_lookup(zset, name, len);
    if (node) {
        // 已存在：更新分值
        zset_update(zset, node, score);
        return false;
    } else {
        // 不存在：创建新节点
        node = znode_new(name, len, score);
        hm_insert(&zset->hmap, &node->hmap);   // 插入哈希表
        tree_insert(zset, node);               // 插入AVL树
        return true;
    }
}

/**
 * 删除节点
 * @param zset 有序集合
 * @param node 要删除的节点
 * 
 * 时间复杂度：O(log n)
 */
void zset_delete(ZSet *zset, ZNode *node) {
    // 从哈希表删除
    HKey key;
    key.node.hcode = node->hmap.hcode;
    key.name = node->name;
    key.len = node->len;
    HNode *found = hm_delete(&zset->hmap, &key.node, &hcmp);
    assert(found);  // 必须存在
    
    // 从AVL树删除
    zset->root = avl_del(&node->tree);
    
    // 释放节点内存
    znode_del(node);
}

/**
 * 查找第一个 >= (score, name) 的节点
 * @param zset 有序集合
 * @param score 分值下限
 * @param name 名字（用于score相等时的比较）
 * @param len name长度
 * @return 找到的ZNode指针，未找到返回NULL
 * 
 * 时间复杂度：O(log n)
 * 用于范围查询：ZRANGEBYSCORE、ZRANK等
 */
ZNode *zset_seekge(ZSet *zset, double score, const char *name, size_t len) {
    AVLNode *found = NULL;
    
    // AVL树查找（类似lower_bound）
    for (AVLNode *node = zset->root; node; ) {
        if (zless(node, score, name, len)) {
            // 当前节点 < 目标，去右子树找更大的
            node = node->right;
        } else {
            // 当前节点 >= 目标，记录候选，去左子树找更小的
            found = node;
            node = node->left;
        }
    }
    
    return found ? container_of(found, ZNode, tree) : NULL;
}

/**
 * 获取偏移量后的节点（用于遍历）
 * @param node 起始节点
 * @param offset 偏移量（正数=向后/增序方向，负数=向前/降序方向）
 * @return 偏移后的节点，超出边界返回NULL
 * 
 * 时间复杂度：O(log n)
 * 用于ZRANGE、ZREVRANGE等命令
 */
ZNode *znode_offset(ZNode *node, int64_t offset) {
    AVLNode *tnode = node ? avl_offset(&node->tree, offset) : NULL;
    return tnode ? container_of(tnode, ZNode, tree) : NULL;
}

// ==================== 清理 ====================

/**
 * 递归释放AVL树的所有节点
 * @param node 当前节点
 * 
 * 后序遍历：先释放左右子树，再释放当前节点
 */
static void tree_dispose(AVLNode *node) {
    if (!node) {
        return;
    }
    tree_dispose(node->left);   // 释放左子树
    tree_dispose(node->right);  // 释放右子树
    znode_del(container_of(node, ZNode, tree));  // 释放当前节点
}

/**
 * 销毁整个有序集合，释放所有内存
 * @param zset 有序集合
 */
void zset_clear(ZSet *zset) {
    hm_clear(&zset->hmap);      // 清空哈希表
    tree_dispose(zset->root);   // 释放AVL树所有节点
    zset->root = NULL;          // 根指针置空
}
