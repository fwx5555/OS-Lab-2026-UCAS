/* p6 begin: 目录项扫描与多级路径的基础操作。 */
#include <os/fs.h>
#include <os/string.h>
extern int p6_fs_read_block(uint32_t block, void *buffer);
extern int p6_fs_write_block(uint32_t block, void *buffer);
extern int p6_inode_load(uint32_t ino, p6_inode_t *out);
extern int p6_inode_store(uint32_t ino, const p6_inode_t *in);
extern int p6_map_lookup(const p6_inode_t *node, uint32_t logical, uint32_t *physical);
extern int p6_map_ensure(p6_inode_t *node, uint32_t logical, uint32_t *physical);
#define P6_DIR_PER_BLOCK (P6_FS_BLOCK_SIZE / sizeof(p6_dirent_t))
/* 与 storage/map 的工作区分开；调用方必须持文件系统全局锁。 */
static p6_dirent_t dir_entries[P6_DIR_PER_BLOCK] __attribute__((aligned(4096)));
/* 文件名要能装进一个目录项，不允许空名和路径分隔符。 */
static int p6_name_len(const char *name)
{
    uint32_t i;
    if (!name) return -1;
    for (i = 0; i <= P6_FS_NAME_MAX; i++) {
        if (!name[i]) return i ? (int)i : -1;
        if (name[i] == '/') return -1;
    }
    return -1;
}
/* 按块查找目录项；0 找到，1 不存在，-1 表示目录或磁盘错误。 */
static int p6_dir_find(uint32_t dir, const char *name, uint32_t *block_out,
                       uint32_t *slot_out, uint32_t *ino_out)
{
    p6_inode_t node;
    uint32_t logical, block, slot, count, j;
    int len = p6_name_len(name);
    if (len < 0 || p6_inode_load(dir, &node) < 0 ||
        node.type != P6_FS_DIR || node.size % sizeof(p6_dirent_t)) return -1;
    count = node.size / sizeof(p6_dirent_t);
    /* 目录不是稀疏文件：缺块说明元数据不完整，不能当作空目录。 */
    for (logical = 0; logical * P6_DIR_PER_BLOCK < count; logical++) {
        if (p6_map_lookup(&node, logical, &block) < 0 || !block ||
            p6_fs_read_block(block, dir_entries) < 0) return -1;
        for (slot = 0; slot < P6_DIR_PER_BLOCK &&
             logical * P6_DIR_PER_BLOCK + slot < count; slot++) {
            if (!dir_entries[slot].ino) continue;
            for (j = 0; j < (uint32_t)len && dir_entries[slot].name[j] == name[j]; j++);
            if (j != (uint32_t)len || dir_entries[slot].name[j]) continue;
            if (block_out) *block_out = block;
            if (slot_out) *slot_out = slot;
            if (ino_out) *ino_out = dir_entries[slot].ino;
            return 0;
        }
    }
    return 1;
}
int p6_dir_lookup(uint32_t dir, const char *name, uint32_t *ino)
{
    if (!ino) return -1;
    return p6_dir_find(dir, name, 0, 0, ino);
}
/* 插入目录项：先找重名，再复用空槽；没有空槽才向后扩展。 */
int p6_dir_insert(uint32_t dir, const char *name, uint32_t child)
{
    p6_inode_t node, target;
    uint32_t count, logical, block, slot, j;
    int len = p6_name_len(name);
    if (len < 0 || !child || p6_inode_load(child, &target) < 0 ||
        target.type == P6_FS_UNUSED) return -1;
    if (p6_dir_find(dir, name, 0, 0, 0) != 1) return -1;
    if (p6_inode_load(dir, &node) < 0 || node.type != P6_FS_DIR ||
        node.size % sizeof(p6_dirent_t)) return -1;
    count = node.size / sizeof(p6_dirent_t);
    /* 空槽来自删掉的旧名字；复用时不用改变目录长度。 */
    for (logical = 0; logical * P6_DIR_PER_BLOCK < count; logical++) {
        if (p6_map_lookup(&node, logical, &block) < 0 || !block ||
            p6_fs_read_block(block, dir_entries) < 0) return -1;
        for (slot = 0; slot < P6_DIR_PER_BLOCK &&
             logical * P6_DIR_PER_BLOCK + slot < count; slot++)
            if (!dir_entries[slot].ino) goto fill;
    }
    /* 末尾没有空位：按需分配一个块，已有块则保留其他项。 */
    if (node.size > 0xffffffffU - sizeof(p6_dirent_t)) return -1;
    logical = count / P6_DIR_PER_BLOCK;
    slot = count % P6_DIR_PER_BLOCK;
    if (p6_map_ensure(&node, logical, &block) < 0 ||
        p6_fs_read_block(block, dir_entries) < 0) return -1;
fill:
    dir_entries[slot].ino = child;
    for (j = 0; j < (uint32_t)len; j++) dir_entries[slot].name[j] = name[j];
    dir_entries[slot].name[j] = 0;
    if (p6_fs_write_block(block, dir_entries) < 0) return -1;
    /* 只有追加的新项需要更新长度和可能变化的块映射。 */
    if (logical * P6_DIR_PER_BLOCK + slot == count) {
        node.size += sizeof(p6_dirent_t);
        return p6_inode_store(dir, &node);
    }
    return 0;
}
/* 只拆掉名字，不动目标 inode；链接计数由上层统一处理。 */
int p6_dir_remove(uint32_t dir, const char *name, uint32_t *removed)
{
    uint32_t block, slot, ino;
    if (!name || (name[0] == '.' && (!name[1] ||
        (name[1] == '.' && !name[2])))) return -1;
    if (p6_dir_find(dir, name, &block, &slot, &ino) != 0) return -1;
    /* 只清槽，后续插入可以复用；不能误删 . 和 ..。 */
    dir_entries[slot].ino = 0;
    dir_entries[slot].name[0] = 0;
    if (p6_fs_write_block(block, dir_entries) < 0) return -1;
    if (removed) *removed = ino;
    return 0;
}
