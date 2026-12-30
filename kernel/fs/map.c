/* p6 begin: 将文件逻辑块翻译为磁盘块，洞不占空间。 */
#include <os/fs.h>

extern int p6_fs_read_block(uint32_t block, void *buffer);
/* 共享工作区由文件系统全局锁保护。 */
static uint32_t map_index[P6_FS_PTRS_PER_BLOCK] __attribute__((aligned(4096)));

/* 零是稀疏洞；其他指针必须落在数据区。 */
static int p6_valid_pointer(uint32_t block)
{
    return block == 0 || (block >= P6_FS_DATA_BLOCK && block < P6_FS_BLOCKS);
}

/* 读索引表前先验地址；沿途遇到洞就不用再读磁盘。 */
static int p6_index_entry(uint32_t block, uint32_t index, uint32_t *out)
{
    if (!p6_valid_pointer(block) || index >= P6_FS_PTRS_PER_BLOCK) return -1;
    if (block == 0) { *out = 0; return 0; }
    if (p6_fs_read_block(block, map_index) != 0) return -1;
    block = map_index[index];
    if (!p6_valid_pointer(block)) return -1;
    *out = block;
    return 0;
}

/* 只查映射，不分配块；调用方把物理块 0 当作全零读。 */
int p6_map_lookup(const p6_inode_t *node, uint32_t logical, uint32_t *physical)
{
    uint32_t block;
    if (!node || !physical) return -1;
    if (node->type != P6_FS_FILE && node->type != P6_FS_DIR) return -1;
    /* 小文件直接从 inode 拿块号。 */
    if (logical < P6_FS_DIRECT) {
        block = node->direct[logical];
    } else {
        logical -= P6_FS_DIRECT;
        /* 大一点的文件需要翻一层索引表。 */
        if (logical < P6_FS_PTRS_PER_BLOCK) {
            if (p6_index_entry(node->indirect1, logical, &block) != 0) return -1;
        } else {
            logical -= P6_FS_PTRS_PER_BLOCK;
            if (logical >= P6_FS_PTRS_PER_BLOCK * P6_FS_PTRS_PER_BLOCK) return -1;
            /* 二级索引用商找表，用余数找表里的槽。 */
            if (p6_index_entry(node->indirect2, logical / P6_FS_PTRS_PER_BLOCK, &block) != 0) return -1;
            if (p6_index_entry(block, logical % P6_FS_PTRS_PER_BLOCK, &block) != 0) return -1;
        }
    }
    if (!p6_valid_pointer(block)) return -1;
    *physical = block;
    return 0;
}
/* p6 end */
/* p6 begin: 写入索引时先分配并清零新块，空洞仍不占空间。 */
extern int p6_fs_write_block(uint32_t block, void *buffer);
extern uint32_t p6_block_alloc(void);
extern int p6_block_free(uint32_t block);
/* 持全局锁操作，只把空槽改成新块，不覆盖已有映射。 */
static int p6_index_install(uint32_t block, uint32_t index, uint32_t value)
{
    if (!block || !value || !p6_valid_pointer(block) ||
        !p6_valid_pointer(value) || index >= P6_FS_PTRS_PER_BLOCK) return -1;
    if (p6_fs_read_block(block, map_index) != 0) return -1;
    if (map_index[index] != 0) return -1;
    map_index[index] = value;
    return p6_fs_write_block(block, map_index);
}
/* 写入才分配；调用者持锁并在成功后把修改过的 inode 写回。 */
int p6_map_ensure(p6_inode_t *node, uint32_t logical, uint32_t *physical)
{
    uint32_t block, root, leaf, pos, outer = 0;
    int two = 0, new_root = 0, new_leaf = 0;
    /* 已有块直接复用；越界或损坏的指针不再继续写。 */
    if (p6_map_lookup(node, logical, &block) != 0 || !physical) return -1;
    if (block) { *physical = block; return 0; }
    if (logical < P6_FS_DIRECT) {
        block = p6_block_alloc();
        if (!block) return -1;
        node->direct[logical] = block; node->blocks++;
        *physical = block; return 0;
    }
    /* 分清单级和双级：只有碰到的路径才分配索引块。 */
    logical -= P6_FS_DIRECT;
    if (logical < P6_FS_PTRS_PER_BLOCK) {
        root = node->indirect1; pos = logical;
    } else {
        logical -= P6_FS_PTRS_PER_BLOCK;
        two = 1; root = node->indirect2;
        outer = logical / P6_FS_PTRS_PER_BLOCK;
        pos = logical % P6_FS_PTRS_PER_BLOCK;
    }
    if (!root) {
        root = p6_block_alloc();
        if (!root) return -1;
        new_root = 1;
    }
    leaf = root;
    if (two) {
        if (p6_index_entry(root, outer, &leaf) != 0) goto fail_root;
        if (!leaf) {
            leaf = p6_block_alloc();
            if (!leaf) goto fail_root;
            new_leaf = 1;
        }
    }
    /* 先填好下层，再把新索引块挂到上层，失败时不留下半条路径。 */
    block = p6_block_alloc();
    if (!block) goto fail_leaf;
    if (p6_index_install(leaf, pos, block) != 0) goto fail_block;
    if (two && new_leaf && p6_index_install(root, outer, leaf) != 0) goto fail_block;
    if (new_root) {
        if (two) node->indirect2 = root;
        else node->indirect1 = root;
    }
    node->blocks++;
    *physical = block;
    return 0;
fail_block:
    p6_block_free(block);
fail_leaf:
    if (new_leaf) p6_block_free(leaf);
fail_root:
    if (new_root) p6_block_free(root);
    return -1;
}
/* p6 end */
/* p6 begin: 删除最后一个链接后，沿索引树把数据块和索引块一起回收。 */
static uint32_t reclaim_root[P6_FS_PTRS_PER_BLOCK] __attribute__((aligned(4096)));
static int p6_release_leaf(uint32_t leaf)
{
    uint32_t i;
    if (!leaf) return 0;
    if (!p6_valid_pointer(leaf) || leaf == P6_FS_DATA_BLOCK) return -1;
    if (p6_fs_read_block(leaf, map_index) != 0) return -1;
    /* 先检查整张表，别拿坏指针去动位图。 */
    for (i = 0; i < P6_FS_PTRS_PER_BLOCK; i++)
        if (!p6_valid_pointer(map_index[i]) || map_index[i] == P6_FS_DATA_BLOCK) return -1;
    for (i = 0; i < P6_FS_PTRS_PER_BLOCK; i++)
        if (map_index[i] && p6_block_free(map_index[i]) != 0) return -1;
    return p6_block_free(leaf);
}
/* 调用方应排除根目录和仍被打开的 inode，并在成功后清空 inode 槽。 */
int p6_map_release(p6_inode_t *node)
{
    uint32_t i;
    if (!node || (node->type != P6_FS_FILE && node->type != P6_FS_DIR)) return -1;
    /* 根目录首块属于格式化保留区，不能从这里释放。 */
    for (i = 0; i < P6_FS_DIRECT; i++)
        if (!p6_valid_pointer(node->direct[i]) || node->direct[i] == P6_FS_DATA_BLOCK) return -1;
    if (!p6_valid_pointer(node->indirect1) || node->indirect1 == P6_FS_DATA_BLOCK) return -1;
    if (!p6_valid_pointer(node->indirect2) || node->indirect2 == P6_FS_DATA_BLOCK) return -1;
    if (node->indirect2) {
        if (p6_fs_read_block(node->indirect2, reclaim_root) != 0) return -1;
        for (i = 0; i < P6_FS_PTRS_PER_BLOCK; i++)
            if (!p6_valid_pointer(reclaim_root[i]) || reclaim_root[i] == P6_FS_DATA_BLOCK) return -1;
    }
    /* 直接块先走完；空洞没有占块，就直接跳过。 */
    for (i = 0; i < P6_FS_DIRECT; i++) {
        if (node->direct[i] && p6_block_free(node->direct[i]) != 0) return -1;
        node->direct[i] = 0;
    }
    if (p6_release_leaf(node->indirect1) != 0) return -1;
    node->indirect1 = 0;
    /* 二级表另存一份，读叶子时不会把它覆盖掉。 */
    if (node->indirect2) {
        for (i = 0; i < P6_FS_PTRS_PER_BLOCK; i++)
            if (p6_release_leaf(reclaim_root[i]) != 0) return -1;
        if (p6_block_free(node->indirect2) != 0) return -1;
        node->indirect2 = 0;
    }
    node->blocks = 0;
    return 0;
}
/* p6 end */
