/* p6 begin: 只在隔离的 QEMU 测试镜像上启用，格式化会清空文件系统。 */
#ifdef P6_STORAGE_TEST
#include <os/fs.h>
#include <os/string.h>
extern int p6_disk_format(void), p6_disk_mount(void);
extern uint32_t p6_block_alloc(void), p6_inode_alloc(uint32_t type);
extern int p6_block_free(uint32_t block);
extern int p6_inode_load(uint32_t ino, p6_inode_t *out);
extern int p6_inode_store(uint32_t ino, const p6_inode_t *in);
extern int p6_fs_read_block(uint32_t block, uint8_t *buf);
static uint8_t test_buf[P6_FS_BLOCK_SIZE] __attribute__((aligned(4096)));
extern int p6_map_test(void);
int p6_storage_test(void)
{
    uint32_t b, c, ino, i;
    p6_inode_t node;
    extern int p6_fs_write_block(uint32_t block, uint8_t *buf);
    /* 格式化、挂载以及根 inode 的基本约束。 */
    if (p6_disk_format() != 0) return -1;
    if (p6_disk_mount() != 0) return -2;
    if (p6_inode_load(P6_FS_ROOT_INO, &node) != 0) return -3;
    if (node.type != P6_FS_DIR || node.direct[0] != P6_FS_DATA_BLOCK) return -4;
    b = p6_block_alloc();
    c = p6_block_alloc();
    if (!b || !c || b == c) return -5;
    /* 回收后再次分配，检查旧内容没有泄漏出来。 */
    memset(test_buf, 0xa5, P6_FS_BLOCK_SIZE);
    if (p6_fs_write_block(b, test_buf) != 0) return -6;
    if (p6_block_free(b) != 0 || p6_block_free(b) == 0) return -7;
    if (p6_block_alloc() != b) return -8;
    if (p6_fs_read_block(b, test_buf) != 0) return -9;
    for (i = 0; i < P6_FS_BLOCK_SIZE; i++) if (test_buf[i]) return -10;
    if (p6_block_free(b) != 0 || p6_block_free(c) != 0) return -11;
    /* inode 槽分配、读回、清空后复用。 */
    ino = p6_inode_alloc(P6_FS_FILE);
    if (ino != 2 || p6_inode_load(ino, &node) != 0) return -12;
    if (node.type != P6_FS_FILE || node.nlink != 1) return -13;
    memset(&node, 0, sizeof(node));
    if (p6_inode_store(ino, &node) != 0) return -14;
    if (p6_inode_alloc(P6_FS_FILE) != ino) return -15;
    if (p6_disk_mount() != 0) return -16;
    extern int p6_dir_test(void);
    int rc = p6_map_test();
    return rc ? rc : p6_dir_test();
}
#endif
/* p6 end */
#ifdef P6_STORAGE_TEST
/* p6 begin: 隔离镜像上的映射与回收边界检查。 */
extern int p6_map_lookup(const p6_inode_t *, uint32_t, uint32_t *);
extern int p6_map_ensure(p6_inode_t *, uint32_t, uint32_t *);
extern int p6_map_release(p6_inode_t *);
int p6_map_test(void)
{
    p6_inode_t node;
    uint32_t i, block, again, first = 0;
    const uint32_t positions[] = {0, 7, 8, 1031, 1032, 32768};
    memset(&node, 0, sizeof(node));
    node.type = P6_FS_FILE;
    uint32_t recycled[10];
    /* 分别碰到直接、一级的首尾、二级和 128 MiB 位置。 */
    for (i = 0; i < 6; i++) {
        if (p6_map_lookup(&node, positions[i], &block) != 0 || block) return -21;
        if (p6_map_ensure(&node, positions[i], &block) != 0 || !block) return -22;
        if (!i) first = block;
        if (p6_map_lookup(&node, positions[i], &again) != 0 || again != block) return -23;
        if (p6_map_ensure(&node, positions[i], &again) != 0 || again != block) return -24;
    }
    /* 没有写过的洞依然是零，越界也不能悄悄分配。 */
    if (p6_map_lookup(&node, 32767, &block) != 0 || block) return -25;
    if (p6_map_ensure(&node, 1049608, &block) == 0) return -26;
    /* 六个数据块、一级索引和三级二级索引块都要归还。 */
    if (p6_map_release(&node) != 0) return -27;
    if (node.blocks || node.indirect1 || node.indirect2) return -28;
    for (i = 0; i < 10; i++) {
        recycled[i] = p6_block_alloc();
        if (recycled[i] != first + i) return -29;
    }
    for (i = 0; i < 10; i++)
        if (p6_block_free(recycled[i]) != 0) return -30;
    return 0;
}
#endif
/* p6 end */
