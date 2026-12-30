/* p6 begin: 只在隔离测试镜像上运行目录层的破坏性检查。 */
#ifdef P6_STORAGE_TEST
#include <os/fs.h>
extern uint32_t p6_inode_alloc(uint32_t);
extern int p6_inode_load(uint32_t, p6_inode_t *);
extern int p6_disk_mount(void);
extern int p6_dir_lookup(uint32_t, const char *, uint32_t *);
extern int p6_dir_insert(uint32_t, const char *, uint32_t);
extern int p6_dir_remove(uint32_t, const char *, uint32_t *);
extern int p6_path_test(void);
int p6_dir_test(void)
{
    uint32_t ino, found, i;
    p6_inode_t before, after;
    char name[4] = {'n', '0', '0', 0};
    /* 根目录应能找到 . 和 ..，普通文件名还不存在。 */
    if (p6_dir_lookup(1, ".", &found) || found != 1) return -101;
    if (p6_dir_lookup(1, "..", &found) || found != 1) return -102;
    if (p6_dir_lookup(1, "missing", &found) != 1) return -103;
    ino = p6_inode_alloc(P6_FS_FILE);
    if (!ino) return -104;
    /* 70 个名字跨过 64 项一块的边界。 */
    for (i = 0; i < 70; i++) {
        name[1] = '0' + i / 10; name[2] = '0' + i % 10;
        if (p6_dir_insert(1, name, ino)) return -105;
    }
    /* 重名、重挂载和尾部查找都不能把目录项弄丢。 */
    if (p6_dir_insert(1, "n69", ino) == 0) return -106;
    if (p6_disk_mount()) return -107;
    if (p6_dir_lookup(1, "n69", &found) || found != ino) return -108;
    if (p6_inode_load(1, &before)) return -109;
    if (p6_dir_remove(1, ".", &found) == 0) return -110;
    if (p6_dir_remove(1, "n00", &found) || found != ino) return -111;
    if (p6_dir_lookup(1, "n00", &found) != 1) return -112;
    /* 空槽应被复用，而不是无谓地扩大目录。 */
    if (p6_dir_insert(1, "again", ino)) return -113;
    if (p6_inode_load(1, &after) || after.size != before.size) return -114;
    if (p6_dir_lookup(1, "again", &found) || found != ino) return -115;
    return p6_path_test();
}
#endif
/* p6 end */
