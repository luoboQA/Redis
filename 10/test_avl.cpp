#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <set>
#include "avl.h"


#define container_of(ptr, type, member) ({                  \
    const typeof( ((type *)0)->member ) *__mptr = (ptr);    \
    (type *)( (char *)__mptr - offsetof(type, member) );})

// 实际存储的数据
struct Data {
    AVLNode node;   // 嵌入AVL节点
    uint32_t val = 0;
};

struct Container {
    AVLNode *root = NULL;
};

// 插入操作
static void add(Container &c, uint32_t val) {
    Data *data = new Data();
    avl_init(&data->node);
    data->val = val;

    // BST插入（按值大小）
    AVLNode **from = &c.root;
    AVLNode *cur = NULL;
    while (*from) {
        cur = *from;
        uint32_t node_val = container_of(cur, Data, node)->val;
        from = (val < node_val) ? &cur->left : &cur->right;
    }
    *from = &data->node;
    data->node.parent = cur;
    
    // 修复平衡
    c.root = avl_fix(&data->node);
}

// 删除操作
static bool del(Container &c, uint32_t val) {
    // 查找节点
    AVLNode *cur = c.root;
    while (cur) {
        uint32_t node_val = container_of(cur, Data, node)->val;
        if (val == node_val) break;
        cur = val < node_val ? cur->left : cur->right;
    }
    if (!cur) return false;
    
    // 删除并修复
    c.root = avl_del(cur);
    delete container_of(cur, Data, node);
    return true;
}

// 验证AVL树的完整性（递归）
static void avl_verify(AVLNode *parent, AVLNode *node) {
    if (!node) return;
    
    // 1. 验证父指针正确性
    assert(node->parent == parent);
    
    // 2. 递归验证左右子树
    avl_verify(node, node->left);
    avl_verify(node, node->right);
    
    // 3. 验证节点计数正确
    assert(node->cnt == 1 + avl_cnt(node->left) + avl_cnt(node->right));
    
    // 4. 验证平衡因子正确（高度差<=1）
    uint32_t l = avl_height(node->left);
    uint32_t r = avl_height(node->right);
    assert(l == r || l + 1 == r || l == r + 1);
    assert(node->height == 1 + std::max(l, r));
    
    // 5. 验证BST性质
    uint32_t val = container_of(node, Data, node)->val;
    if (node->left) {
        assert(node->left->parent == node);
        assert(container_of(node->left, Data, node)->val <= val);
    }
    if (node->right) {
        assert(node->right->parent == node);
        assert(container_of(node->right, Data, node)->val >= val);
    }
}

// 提取树中所有值到 multiset
static void extract(AVLNode *node, std::multiset<uint32_t> &extracted) {
    if (!node) return;
    extract(node->left, extracted);                     // 左子树
    extracted.insert(container_of(node, Data, node)->val); // 当前节点
    extract(node->right, extracted);                    // 右子树
}

// 完整验证容器与参考集合是否一致
static void container_verify(
    Container &c, const std::multiset<uint32_t> &ref)
{
    avl_verify(NULL, c.root);                    // 验证树结构
    assert(avl_cnt(c.root) == ref.size());       // 验证节点数
    std::multiset<uint32_t> extracted;
    extract(c.root, extracted);                  // 提取所有值
    assert(extracted == ref);                    // 验证内容一致
}

// 释放整个树的内存
static void dispose(Container &c) {
    while (c.root) {
        AVLNode *node = c.root;
        c.root = avl_del(c.root);  // 删除根节点
        delete container_of(node, Data, node);
    }
}

// 测试在所有位置插入一个元素
static void test_insert(uint32_t sz) {
    for (uint32_t val = 0; val < sz; ++val) {
        Container c;
        std::multiset<uint32_t> ref;
        
        // 先插入除val外的所有元素
        for (uint32_t i = 0; i < sz; ++i) {
            if (i == val) continue;
            add(c, i);
            ref.insert(i);
        }
        container_verify(c, ref);
        
        // 再插入val
        add(c, val);
        ref.insert(val);
        container_verify(c, ref);
        
        dispose(c);
    }
}

// 测试插入重复值（可能由随机数产生）
static void test_insert_dup(uint32_t sz) {
    for (uint32_t val = 0; val < sz; ++val) {
        Container c;
        std::multiset<uint32_t> ref;
        
        // 先插入所有元素
        for (uint32_t i = 0; i < sz; ++i) {
            add(c, i);
            ref.insert(i);
        }
        container_verify(c, ref);
        
        // 再插入val（可能重复）
        add(c, val);
        ref.insert(val);
        container_verify(c, ref);
        
        dispose(c);
    }
}

// 测试在所有位置删除元素
static void test_remove(uint32_t sz) {
    for (uint32_t val = 0; val < sz; ++val) {
        Container c;
        std::multiset<uint32_t> ref;
        
        // 插入所有元素
        for (uint32_t i = 0; i < sz; ++i) {
            add(c, i);
            ref.insert(i);
        }
        container_verify(c, ref);
        
        // 删除val
        assert(del(c, val));
        ref.erase(val);
        container_verify(c, ref);
        
        dispose(c);
    }
}

int main() {
    Container c;

    // some quick tests
    container_verify(c, {});
    add(c, 123);
    container_verify(c, {123});
    assert(!del(c, 124));
    assert(del(c, 123));
    container_verify(c, {});

    // sequential insertion
    std::multiset<uint32_t> ref;
    for (uint32_t i = 0; i < 1000; i += 3) {
        add(c, i);
        ref.insert(i);
        container_verify(c, ref);
    }

    // random insertion
    for (uint32_t i = 0; i < 100; i++) {
        uint32_t val = (uint32_t)rand() % 1000;
        add(c, val);
        ref.insert(val);
        container_verify(c, ref);
    }

    // random deletion
    for (uint32_t i = 0; i < 200; i++) {
        uint32_t val = (uint32_t)rand() % 1000;
        auto it = ref.find(val);
        if (it == ref.end()) {
            assert(!del(c, val));
        } else {
            assert(del(c, val));
            ref.erase(it);
        }
        container_verify(c, ref);
    }

    // insertion/deletion at various positions
    for (uint32_t i = 0; i < 200; ++i) {
        test_insert(i);
        test_insert_dup(i);
        test_remove(i);
    }

    dispose(c);
    return 0;
}
