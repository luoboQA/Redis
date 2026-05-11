#include <assert.h>
#include <stdlib.h>     // calloc(), free()
#include "hashtable.h"

/*
 * 初始化哈希表
 * n 必须是2的幂
 */
static void h_init(HTab *htab, size_t n) {
    assert(n > 0 && ((n - 1) & n) == 0);  // 检查n是否为2的幂，2的幂取模：hash & (size-1)（位运算，快）
    htab->tab = (HNode **)calloc(n, sizeof(HNode *));  // 分配槽位数组
    htab->mask = n - 1;   // mask = size - 1，用于快速取模
    htab->size = 0;
}

/*
 * 插入节点到哈希表
 * 使用头插法添加到对应槽位的链表头部
 * 槽位[pos] ──→ ┌───────┐    ┌───────┐    ┌───────┐
                │newNode│    │ NodeA │    │ NodeB │
                │ next ─┼───→│ next ─┼───→│ next ─┼───→ NULL
                └───────┘    └───────┘    └───────┘
                 ↑
               新头(刚插入)
 */
static void h_insert(HTab *htab, HNode *node) {
    size_t pos = node->hcode & htab->mask;  // 取模运算（位运算优化）
    HNode *next = htab->tab[pos];          // 原来的头节点
    node->next = next;                      // 新节点指向旧头
    htab->tab[pos] = node;                  // 新节点成为新头
    htab->size++;
}

/*
 * 查找节点，返回指向"指向该节点的指针"的指针
 * 返回二级指针是为了方便删除操作
 * 
 * 例如链表: slot -> A -> B -> C
 * 查找B：返回指向"B"的指针的地址（即A.next的地址）
 * 这样删除B时可以直接修改A.next
 */
static HNode **h_lookup(HTab *htab, HNode *key, bool (*eq)(HNode *, HNode *)) {
    // 1. 哈希表为空，返回 NULL
    if (!htab->tab) {
        return NULL;
    }

    // 2. 计算槽位索引
    size_t pos = key->hcode & htab->mask;
    
    // 3. 获取指向"槽位指针"的指针（二级指针）
    HNode **from = &htab->tab[pos];
    
    // 4. 遍历链表
    for (HNode *cur; (cur = *from) != NULL; from = &cur->next) {
        // 5. 比较哈希值和内容
        if (cur->hcode == key->hcode && eq(cur, key)) {
            return from;  // 返回指向"指向该节点的指针"的地址
        }
    }
    return NULL;
}

/*
 * 从链表中摘除节点
 * from是指向该节点指针的指针（由h_lookup返回）
 */
static HNode *h_detach(HTab *htab, HNode **from) {
    HNode *node = *from;    // 目标节点
    *from = node->next;     // 将父指针指向下一个节点
    htab->size--;
    return node;
}

// 每次rehash迁移的节点数（为了不让rehash阻塞太久）
const size_t k_rehashing_work = 128;

/*
 * 渐进式rehash辅助函数
 * 每次调用迁移最多k_rehashing_work个节点
 */
static void hm_help_rehashing(HMap *hmap) {
    size_t nwork = 0;
    while (nwork < k_rehashing_work && hmap->older.size > 0) {
        // 找到当前迁移位置的非空槽位
        HNode **from = &hmap->older.tab[hmap->migrate_pos];
        if (!*from) {
            hmap->migrate_pos++;   // 空槽位，跳过
            continue;
        }
        // 将该槽位的整个链表迁移到新表
        h_insert(&hmap->newer, h_detach(&hmap->older, from));
        nwork++;
    }
    // 如果旧表已空，释放内存
    if (hmap->older.size == 0 && hmap->older.tab) {
        free(hmap->older.tab);
        hmap->older = HTab{};      // 清空结构体
    }
}

/*
 * 触发rehash（扩容）
 */
static void hm_trigger_rehashing(HMap *hmap) {
    assert(hmap->older.tab == NULL);  // 确保没有正在进行的rehash
    // (newer, older) <- (new_table, newer)
    hmap->older = hmap->newer;                  // 旧表 = 当前新表
    h_init(&hmap->newer, (hmap->newer.mask + 1) * 2);  // 新表扩容2倍
    hmap->migrate_pos = 0;
}

/*
 * 查找节点
 */
HNode *hm_lookup(HMap *hmap, HNode *key, bool (*eq)(HNode *, HNode *)) {
    hm_help_rehashing(hmap);            // 先做一点rehash工作
    // 优先在新表查找
    HNode **from = h_lookup(&hmap->newer, key, eq);
    if (!from) {
        // 新表没有，去旧表找
        from = h_lookup(&hmap->older, key, eq);
    }
    return from ? *from : NULL;
}

const size_t k_max_load_factor = 8;  // 最大负载因子

/*
 * 插入节点
 */
void hm_insert(HMap *hmap, HNode *node) {
    if (!hmap->newer.tab) {
        h_init(&hmap->newer, 4);    // 初始容量为4
    }
    h_insert(&hmap->newer, node);   // 总是插入到新表

    // 检查是否需要扩容
    if (!hmap->older.tab) {         // 没有正在进行的rehash
        size_t threshold = (hmap->newer.mask + 1) * k_max_load_factor;
        if (hmap->newer.size >= threshold) {
            hm_trigger_rehashing(hmap);   // 触发扩容
        }
    }
    hm_help_rehashing(hmap);        // 立即迁移一些节点
}

/*
 * 删除节点
 */
HNode *hm_delete(HMap *hmap, HNode *key, bool (*eq)(HNode *, HNode *)) {
    hm_help_rehashing(hmap);
    // 先尝试从新表删除
    if (HNode **from = h_lookup(&hmap->newer, key, eq)) {
        return h_detach(&hmap->newer, from);
    }
    // 再尝试从旧表删除
    if (HNode **from = h_lookup(&hmap->older, key, eq)) {
        return h_detach(&hmap->older, from);
    }
    return NULL;
}

/*
 * 清空哈希表
 */
void hm_clear(HMap *hmap) {
    free(hmap->newer.tab);
    free(hmap->older.tab);
    *hmap = HMap{};   // 置零
}

size_t hm_size(HMap *hmap) {
    return hmap->newer.size + hmap->older.size;
}