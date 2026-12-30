/* p6 begin: 创建、硬链接和删除的隔离镜像自测。 */
#ifdef P6_STORAGE_TEST
#include <os/fs.h>
extern int p6_create_path(uint32_t, const char *, uint32_t, uint32_t *);
extern int p6_link_path(uint32_t, const char *, const char *);
extern int p6_unlink_path(uint32_t, const char *, uint32_t, uint32_t *);
extern int p6_reclaim_inode(uint32_t);
extern int p6_path_resolve(uint32_t, const char *, uint32_t *);
extern int p6_inode_load(uint32_t, p6_inode_t *);
extern int p6_file_write(uint32_t, uint32_t, const void *, uint32_t);
extern int p6_file_read(uint32_t, uint32_t, void *, uint32_t);
int p6_ops_test(void)
{
    uint32_t dir, file, found, removed;
    p6_inode_t node;
    char src[] = "link-data", dst[10];
    int i;
    /* 新目录先能走 . 和 ..，有内容时不能 rmdir。 */
    if (p6_create_path(P6_FS_ROOT_INO, "/p6ops", P6_FS_DIR, &dir))
        return -401;
    if (p6_path_resolve(dir, "../p6ops/.", &found) || found != dir)
        return -402;
    if (p6_create_path(dir, "data", P6_FS_FILE, &file)) return -403;
    if (p6_create_path(dir, "data", P6_FS_FILE, 0) == 0) return -404;
    if (p6_unlink_path(P6_FS_ROOT_INO, "/p6ops", P6_FS_DIR, 0) == 0)
        return -405;
    if (p6_link_path(dir, ".", "bad") == 0) return -406;
    /* 两个名字共用数据；删掉一个名字后，另一个仍可访问。 */
    if (p6_file_write(file, 4093, src, 9) != 9) return -407;
    if (p6_link_path(dir, "data", "copy")) return -408;
    if (p6_path_resolve(dir, "copy", &found) || found != file)
        return -409;
    if (p6_inode_load(file, &node) || node.nlink != 2) return -410;
    if (p6_reclaim_inode(file) == 0) return -411;
    if (p6_unlink_path(dir, "data", P6_FS_FILE, &removed) || removed != file)
        return -412;
    if (p6_inode_load(file, &node) || node.nlink != 1) return -413;
    if (p6_file_read(found, 4093, dst, 9) != 9) return -414;
    for (i = 0; i < 9; i++) if (src[i] != dst[i]) return -415;
    /* 最后一个名字删掉后，打开引用仍能读；关掉后才能回收。 */
    if (p6_unlink_path(dir, "copy", P6_FS_FILE, &removed) || removed != file)
        return -416;
    if (p6_inode_load(file, &node) || node.nlink != 0) return -417;
    if (p6_file_read(file, 4093, dst, 9) != 9) return -418;
    if (p6_reclaim_inode(file) || p6_inode_load(file, &node) ||
        node.type != P6_FS_UNUSED) return -419;
    if (p6_unlink_path(P6_FS_ROOT_INO, "/p6ops", P6_FS_DIR, &removed) ||
        removed != dir || p6_reclaim_inode(dir)) return -420;
    if (p6_unlink_path(P6_FS_ROOT_INO, "/", P6_FS_DIR, 0) == 0) return -421;
    extern int p6_service_test(void);
    return p6_service_test();
}
#endif
/* p6 end */
