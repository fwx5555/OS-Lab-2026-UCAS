/* p6 begin: 只在隔离镜像上调用的普通文件读写自测。 */
#ifdef P6_STORAGE_TEST
#include <os/fs.h>
extern int p6_ops_test(void);
extern uint32_t p6_inode_alloc(uint32_t type);
extern int p6_inode_load(uint32_t ino, p6_inode_t *node);
extern int p6_map_lookup(const p6_inode_t *node, uint32_t logical, uint32_t *physical);
extern int p6_disk_mount(void);
extern int p6_file_read(uint32_t ino, uint32_t offset, void *buffer, uint32_t length);
extern int p6_file_write(uint32_t ino, uint32_t offset, const void *buffer, uint32_t length);
static uint8_t file_src[8200], file_dst[8200];
int p6_file_test(void)
{
    uint32_t ino, i, block, far = 128U * 1024U * 1024U;
    p6_inode_t node;
    ino = p6_inode_alloc(P6_FS_FILE);
    if (!ino) return -301;
    for (i = 0; i < 8200; i++) file_src[i] = (uint8_t)(i * 37U + 11U);
    /* 从块尾开始，横跨多个块，逐字节核对而不是只看返回值。 */
    if (p6_file_write(ino, 4093, file_src, 8200) != 8200) return -302;
    if (p6_file_read(ino, 4093, file_dst, 8200) != 8200) return -303;
    for (i = 0; i < 8200; i++) if (file_src[i] != file_dst[i]) return -304;
    if (p6_file_read(ino, 4088, file_dst, 5) != 5) return -305;
    for (i = 0; i < 5; i++) if (file_dst[i]) return -306;
    /* 跳到 128 MiB 后写一点；中间不该偷偷分配大片数据块。 */
    if (p6_file_write(ino, far + 7, file_src, 29) != 29) return -307;
    if (p6_inode_load(ino, &node) || node.size != far + 36) return -308;
    if (p6_map_lookup(&node, 16384, &block) || block) return -309;
    if (p6_file_read(ino, far, file_dst, 36) != 36) return -310;
    for (i = 0; i < 7; i++) if (file_dst[i]) return -311;
    for (i = 0; i < 29; i++) if (file_dst[i + 7] != file_src[i]) return -312;
    if (p6_file_read(ino, far + 36, file_dst, 1) != 0) return -313;
    if (p6_file_write(ino, 0xfffffffeU, file_src, 3) != -1) return -314;
    /* 重读元数据后再查一次；跨启动的持久性另做测试。 */
    if (p6_disk_mount()) return -315;
    if (p6_file_read(ino, far + 7, file_dst, 29) != 29) return -316;
    for (i = 0; i < 29; i++) if (file_dst[i] != file_src[i]) return -317;
    return p6_ops_test();
}
#endif
/* p6 end */
