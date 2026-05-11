#include <assert.h>
#include "avl.h"

static uint32_t max(uint32_t lhs, uint32_t rhs) {
    return lhs < rhs ? rhs : lhs;
}

// 更新节点的高度和计数（必须从子节点向上调用）
static void avl_update(AVLNode *node) {
    // 高度 = 1 + max(左子树高度, 右子树高度)
    node->height = 1 + max(avl_height(node->left), avl_height(node->right));
    // 计数 = 1 + 左子树节点数 + 右子树节点数
    node->cnt = 1 + avl_cnt(node->left) + avl_cnt(node->right);
}

// 左旋（将右子节点提升为根）
// 
// 旋转前：       旋转后：
//     node          new_node
//    /   \          /   \
//   A    new_node   node  C
//        /   \     /   \
//       B     C   A     B
//
static AVLNode *rot_left(AVLNode *node) {
    AVLNode *parent = node->parent;    // 记录原父节点
    AVLNode *new_node = node->right;   // 新根是右子节点
    AVLNode *inner = new_node->left;   // B子树（会改变父节点）
    
    // node <-> inner（将B挂到node的右边）
    node->right = inner;
    if (inner) {
        inner->parent = node;
    }
    
    // new_node 继承原父节点
    new_node->parent = parent;
    
    // new_node <-> node（new_node的左子变为node）
    new_node->left = node;
    node->parent = new_node;
    
    // 更新受影响的节点高度和计数（先下层后上层）
    avl_update(node);
    avl_update(new_node);
    return new_node;
}

// 右旋（对称操作）
// 右旋前:          右旋后:
//     x              y
//    / \            / \
//   y   C    →     A   x
//  / \                / \
// A   B              B   C
static AVLNode *rot_right(AVLNode *node) {
    AVLNode *parent = node->parent;
    AVLNode *new_node = node->left;
    AVLNode *inner = new_node->right;
    
    node->left = inner;
    if (inner) {
        inner->parent = node;
    }
    
    new_node->parent = parent;
    new_node->right = node;
    node->parent = new_node;
    
    avl_update(node);
    avl_update(new_node);
    return new_node;
}

/* 四种不平衡情况
左-左 (LL)                左-右 (LR)
    node                      node
    /                         /
   A                         B
  /                         / \
 B                         A   C
  右旋                       左旋+右旋

右-右 (RR)                右-左 (RL)
    node                      node
     \                         \
      A                         B
       \                       / \
        B                     A   C
        左旋                       右旋+左旋
*/

/*
LR情况（左-右双旋）
初始:          第1步(左旋y):     第2步(右旋x):
     x              x                  z
    / \            / \                / \
   y   T4         z   T4             y   x
  / \            / \                / \   \
 T1  z          y   T3             T1 T2  T4
    / \        / \
   T2 T3      T1 T2

RL情况（右-左双旋）
初始:          第1步(右旋y):     第2步(左旋x):
     x              x                  z
    / \            / \                / \
   T1  y          T1  z              x   y
      / \            / \            / \   \
     z   T4         T2  y          T1 T2  T4
    / \                / \
   T2 T3              T3 T4

*/

// 情况1：左子树比右子树高2（左重）
static AVLNode *avl_fix_left(AVLNode *node) {
    // 检查是否需要"左-右"双旋
    // 如果左子树的右子树更高，需要先左旋
    if (avl_height(node->left->left) < avl_height(node->left->right)) {
        node->left = rot_left(node->left);  // 转为"左-左"情况
    }
    return rot_right(node);  // 右旋修复
}

// 情况2：右子树比左子树高2（右重）
static AVLNode *avl_fix_right(AVLNode *node) {
    if (avl_height(node->right->right) < avl_height(node->right->left)) {
        node->right = rot_right(node->right);
    }
    return rot_left(node);
}

/*
插入10后:
    50(4,bal+2)←失衡
   /  \
  30(3) 70
 /  \
20(2) 40
/
10

      ↓ avl_fix 从10向上

修复20:    修复30:     修复50:
  30         50         30
 /  \       /  \       /  \
20   40    30   70    20   50
/          /  \       /   /  \
10        20   40   10  40   70
          /
         10

平衡恢复！
*/

// 从指定节点向上一直修复到根节点
AVLNode *avl_fix(AVLNode *node) {
    while (true) {
        AVLNode **from = &node;  // 指向当前节点的父节点指针（初始指向node本身）
        AVLNode *parent = node->parent; // 记录父节点（可能为NULL）
        
        if (parent) {
            // 确定当前节点是父节点的左子还是右子
            from = parent->left == node ? &parent->left : &parent->right;
        }
        
        // 更新当前节点的高度和计数
        avl_update(node);
        
        // 检查平衡因子（高度差为2时需要修复）
        uint32_t l = avl_height(node->left);
        uint32_t r = avl_height(node->right);
        
        if (l == r + 2) {
            *from = avl_fix_left(node);   // 左重修复
        } else if (l + 2 == r) {
            *from = avl_fix_right(node);  // 右重修复
        }
        
        // 到达根节点，停止
        if (!parent) {
            return *from;
        }
        // 继续向上处理父节点
        node = parent;
    }
}

/* 删除操作图解

删除有两个子节点的节点（值为5）：

原始树：
      5
    /   \
   3     8
  / \   / \
 2   4 6   9

步骤1：找到后继节点（右子树最左节点 = 6）
步骤2：删除后继节点（6没有左子树，直接删除）
      5
    /   \
   3     8
  / \     \
 2   4     9
步骤3：用后继节点替换被删除节点（5被6替换）
替换后：
      6
    /   \
   3     8
  / \     \
 2   4     9

*/


// 简单删除：节点至少有1个空子节点
static AVLNode *avl_del_easy(AVLNode *node) {
    assert(!node->left || !node->right);  // 最多1个子节点
    
    // 取出非空子节点（可能为NULL）
    AVLNode *child = node->left ? node->left : node->right;
    AVLNode *parent = node->parent;
    
    // 更新子节点的父指针
    if (child) {
        child->parent = parent;
    }
    
    // 如果是根节点，直接返回子节点
    if (!parent) {
        return child;
    }
    
    // 将子节点挂到父节点上
    AVLNode **from = parent->left == node ? &parent->left : &parent->right;
    *from = child;
    
    // 从父节点开始向上修复平衡
    return avl_fix(parent);
}

// 完整删除（处理有两个子节点的情况）
AVLNode *avl_del(AVLNode *node) {
    // 情况1：0或1个子节点，直接删除
    if (!node->left || !node->right) {
        return avl_del_easy(node);
    }
    
    // 情况2：有两个子节点
    // 找到后继节点（右子树的最左节点）
    AVLNode *victim = node->right;
    while (victim->left) {
        victim = victim->left;
    }
    
    // 删除后继节点（它一定没有左子节点）
    AVLNode *root = avl_del_easy(victim);
    
    // 用后继节点替换当前节点
    *victim = *node;  // 复制 left, right, parent
    
    // 更新子节点的父指针
    if (victim->left) {
        victim->left->parent = victim;
    }
    if (victim->right) {
        victim->right->parent = victim;
    }
    
    // 将后继节点连接到原父节点
    AVLNode **from = &root;
    AVLNode *parent = node->parent;
    if (parent) {
        from = parent->left == node ? &parent->left : &parent->right;
    }
    *from = victim;
    
    return root;
}