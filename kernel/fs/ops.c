/* p6 begin: 名字、inode 和目录项之间的高层操作。调用者必须持有文件系统锁。 */
#include <os/fs.h>
#include <os/string.h>
extern int p6_inode_load(uint32_t, p6_inode_t *);
extern int p6_inode_store(uint32_t, const p6_inode_t *);
extern uint32_t p6_inode_alloc(uint32_t);
extern int p6_map_release(p6_inode_t *);
extern int p6_map_lookup(const p6_inode_t *, uint32_t, uint32_t *);
extern int p6_fs_read_block(uint32_t, void *);
extern int p6_dir_lookup(uint32_t, const char *, uint32_t *);
extern int p6_dir_insert(uint32_t, const char *, uint32_t);
extern int p6_dir_remove(uint32_t, const char *, uint32_t *);
extern int p6_path_resolve(uint32_t, const char *, uint32_t *);
extern int p6_path_parent(uint32_t, const char *, uint32_t *, char *, int *);
/* 只有没有名字、也没有打开句柄的 inode 才能真正归还。 */
int p6_reclaim_inode(uint32_t ino)
{
    p6_inode_t node;
    if (ino <= P6_FS_ROOT_INO || p6_inode_load(ino, &node) < 0 ||
        node.type == P6_FS_UNUSED || node.nlink) return -1;
    /* 先回收数据和各层索引，最后才把 inode 槽标为空。 */
    if (p6_map_release(&node) < 0) return -1;
    memset(&node, 0, sizeof(node));
    return p6_inode_store(ino, &node);
}
/* 先准备 inode 和目录自身的 . / ..，再把名字放进父目录。 */
int p6_create_path(uint32_t cwd, const char *path, uint32_t type, uint32_t *out)
{
    uint32_t parent, ino, found;
    int trailing, rc;
    char name[P6_FS_NAME_MAX + 1];
    p6_inode_t node;
    if ((type != P6_FS_FILE && type != P6_FS_DIR) ||
        p6_path_parent(cwd, path, &parent, name, &trailing) < 0 ||
        (trailing && type != P6_FS_DIR)) return -1;
    if (p6_dir_lookup(parent, name, &found) != 1) return -1;
    ino = p6_inode_alloc(type);
    if (!ino) return -1;
    /* 新目录里的两个特殊项在对外可见之前就写好。 */
    if (type == P6_FS_DIR &&
        (p6_dir_insert(ino, ".", ino) < 0 ||
         p6_dir_insert(ino, "..", parent) < 0)) goto fail;
    if (p6_dir_insert(parent, name, ino) < 0) {
        /* 写入失败时先确认没有留下指向新 inode 的名字。 */
        rc = p6_dir_lookup(parent, name, &found);
        if (rc == 0) {
            if (found != ino || p6_dir_remove(parent, name, 0) < 0) return -1;
        } else if (rc != 1) return -1;
        goto fail;
    }
    if (out) *out = ino;
    return 0;
fail:
    /* 还没有名字引用，失败时尽力归还新 inode 和已分配的块。 */
    if (p6_inode_load(ino, &node) == 0) {
        node.nlink = 0;
        if (p6_inode_store(ino, &node) == 0) p6_reclaim_inode(ino);
    }
    return -1;
}
/* 目录项每块 64 个；扫描时只忽略 . 和 ..，空槽不算内容。 */
static p6_dirent_t ops_entries[64] __attribute__((aligned(512)));
int p6_dir_empty(uint32_t ino)
{
    p6_inode_t node;
    uint32_t i, count, block;
    char *name;
    if (p6_inode_load(ino, &node) < 0 || node.type != P6_FS_DIR ||
        node.size % sizeof(p6_dirent_t)) return -1;
    count = node.size / sizeof(p6_dirent_t);
    for (i = 0; i < count; i++) {
        if (i % 64 == 0) {
            if (p6_map_lookup(&node, i / 64, &block) < 0 || !block ||
                p6_fs_read_block(block, ops_entries) < 0) return -1;
        }
        if (!ops_entries[i % 64].ino) continue;
        name = ops_entries[i % 64].name;
        if (name[0] == '.' && (!name[1] ||
            (name[1] == '.' && !name[2]))) continue;
        return 0;
    }
    return 1;
}
/* 硬链接仅给普通文件另加一个名字，内容仍共用同一个 inode。 */
int p6_link_path(uint32_t cwd, const char *oldpath, const char *newpath)
{
    uint32_t ino, parent, found;
    int trailing, rc;
    char name[P6_FS_NAME_MAX + 1];
    p6_inode_t node;
    if (p6_path_resolve(cwd, oldpath, &ino) < 0 ||
        p6_inode_load(ino, &node) < 0 || node.type != P6_FS_FILE ||
        !node.nlink || node.nlink == 0xffffffffU) return -1;
    if (p6_path_parent(cwd, newpath, &parent, name, &trailing) < 0 ||
        trailing || p6_dir_lookup(parent, name, &found) != 1) return -1;
    /* 先增加计数，再让新名字可见；失败时把计数退回。 */
    node.nlink++;
    if (p6_inode_store(ino, &node) < 0) return -1;
    if (p6_dir_insert(parent, name, ino) == 0) return 0;
    rc = p6_dir_lookup(parent, name, &found);
    if (rc == 0) {
        if (found != ino || p6_dir_remove(parent, name, 0) < 0) return -1;
    } else if (rc != 1) return -1;
    node.nlink--;
    p6_inode_store(ino, &node);
    return -1;
}
/* 只摘名字并减少链接数；最后一份打开引用关闭后再回收数据。 */
int p6_unlink_path(uint32_t cwd, const char *path, uint32_t type, uint32_t *out)
{
    uint32_t parent, ino, removed;
    int trailing;
    char name[P6_FS_NAME_MAX + 1];
    p6_inode_t node;
    if ((type != P6_FS_FILE && type != P6_FS_DIR) ||
        p6_path_parent(cwd, path, &parent, name, &trailing) < 0 ||
        (trailing && type != P6_FS_DIR)) return -1;
    if (p6_dir_lookup(parent, name, &ino) != 0 || ino == P6_FS_ROOT_INO ||
        p6_inode_load(ino, &node) < 0 || node.type != type || !node.nlink)
        return -1;
    /* 目录里只剩 . 和 .. 才能删；正在使用的 cwd 由调用者检查。 */
    if (type == P6_FS_DIR && p6_dir_empty(ino) != 1) return -1;
    if (p6_dir_remove(parent, name, &removed) < 0 || removed != ino)
        return -1;
    node.nlink--;
    if (p6_inode_store(ino, &node) < 0) {
        p6_dir_insert(parent, name, ino);
        return -1;
    }
    if (out) *out = ino;
    return 0;
}
