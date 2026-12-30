/* p6 begin: 磁盘初始化与挂载校验，调用方需要串行化。 */
#include <os/fs.h>
#include <os/image_layout.h>
#include <os/string.h>

extern unsigned p4_swap_sector;
int p6_fs_read_block(uint32_t block, void *buffer);
int p6_fs_write_block(uint32_t block, void *buffer);

/* 静态缓冲区避免挤占只有一页的内核栈。 */
static uint8_t disk_buf[P6_FS_BLOCK_SIZE] __attribute__((aligned(4096)));

/* 文件系统起点必须在换页区之后。 */
static int p6_layout_safe(void)
{
    return p4_swap_sector && p4_swap_sector <= P6_FS_START_SECTOR -
           P4_SWAP_PAGES * P6_FS_SECTORS_PER_BLOCK;
}

/* 拒绝不认识的布局或格式化中途失败的磁盘。 */
int p6_disk_mount(void)
{
    p6_super_t *sb = (p6_super_t *)disk_buf;
    p6_inode_t *inodes;
    if (!p6_layout_safe() || p6_fs_read_block(0, disk_buf) != 0)
        return -1;
    if (sb->magic != P6_FS_MAGIC || sb->version != P6_FS_VERSION ||
        sb->block_size != P6_FS_BLOCK_SIZE || sb->blocks != P6_FS_BLOCKS ||
        sb->inodes != P6_FS_INODES || sb->bitmap_block != P6_FS_BITMAP_BLOCK ||
        sb->inode_block != P6_FS_INODE_BLOCK || sb->data_block != P6_FS_DATA_BLOCK)
        return -1;
    /* 超级块过关后再检查根 inode。 */
    if (p6_fs_read_block(P6_FS_INODE_BLOCK, disk_buf) != 0)
        return -1;
    inodes = (p6_inode_t *)disk_buf;
    if (inodes[P6_FS_ROOT_INO].type != P6_FS_DIR ||
        inodes[P6_FS_ROOT_INO].direct[0] != P6_FS_DATA_BLOCK)
        return -1;
    return 0;
}
/* p6 end */

/* p6 begin: 格式化元数据。最后才写魔数，失败时不会误挂载。 */
int p6_disk_format(void)
{
    uint32_t i;
    p6_super_t *sb;
    p6_inode_t *root;
    p6_dirent_t *entries;
    /* 先让旧超级块失效；中途失败时不能误挂载。 */
    if (!p6_layout_safe()) return -1;
    for (i = 0; i < P6_FS_BLOCK_SIZE; i++) disk_buf[i] = 0;
    for (i = 0; i <= P6_FS_DATA_BLOCK; i++)
        if (p6_fs_write_block(i, disk_buf) != 0) return -1;
    /* 元数据和根目录占用的块都划掉，避免分配出去。 */
    for (i = 0; i <= P6_FS_DATA_BLOCK; i++)
        disk_buf[i / 8] |= (1U << (i % 8));
    if (p6_fs_write_block(P6_FS_BITMAP_BLOCK, disk_buf) != 0) return -1;
    /* 根 inode 和两个特殊目录项构成最小可用目录。 */
    for (i = 0; i < P6_FS_BLOCK_SIZE; i++) disk_buf[i] = 0;
    root = &((p6_inode_t *)disk_buf)[P6_FS_ROOT_INO];
    root->type = P6_FS_DIR;
    root->nlink = 2;
    root->size = 2 * sizeof(p6_dirent_t);
    root->blocks = 1;
    root->direct[0] = P6_FS_DATA_BLOCK;
    if (p6_fs_write_block(P6_FS_INODE_BLOCK, disk_buf) != 0) return -1;
    for (i = 0; i < P6_FS_BLOCK_SIZE; i++) disk_buf[i] = 0;
    entries = (p6_dirent_t *)disk_buf;
    entries[0].ino = entries[1].ino = P6_FS_ROOT_INO;
    entries[0].name[0] = entries[1].name[0] = '.';    
    entries[1].name[1] = '.';
    if (p6_fs_write_block(P6_FS_DATA_BLOCK, disk_buf) != 0) return -1;
    /* 一切准备好后才提交超级块，作为格式化完成标记。 */
    for (i = 0; i < P6_FS_BLOCK_SIZE; i++) disk_buf[i] = 0;
    sb = (p6_super_t *)disk_buf;
    sb->magic = P6_FS_MAGIC;
    sb->version = P6_FS_VERSION;
    sb->block_size = P6_FS_BLOCK_SIZE;
    sb->blocks = P6_FS_BLOCKS;
    sb->inodes = P6_FS_INODES;
    sb->bitmap_block = P6_FS_BITMAP_BLOCK;
    sb->inode_block = P6_FS_INODE_BLOCK;
    sb->data_block = P6_FS_DATA_BLOCK;
    return p6_fs_write_block(0, disk_buf);
}
/* p6 end */
/* p6 begin: inode 按块读写，调用方要串行化。 */
#define P6_INODES_PER_BLOCK (P6_FS_BLOCK_SIZE / sizeof(p6_inode_t))
int p6_inode_load(uint32_t ino, p6_inode_t *out)
{
    uint32_t block;
    if (!out || ino == 0 || ino >= P6_FS_INODES) return -1;
    block = P6_FS_INODE_BLOCK + ino / P6_INODES_PER_BLOCK;
    /* 一块里有多个 inode，只取我们要的那一个。 */
    if (p6_fs_read_block(block, disk_buf) != 0) return -1;
    *out = ((p6_inode_t *)disk_buf)[ino % P6_INODES_PER_BLOCK];
    return 0;
}
/* 更新一个 inode 时先读整块，保住同块的其他 inode。 */
int p6_inode_store(uint32_t ino, const p6_inode_t *in)
{
    uint32_t block;
    if (!in || ino == 0 || ino >= P6_FS_INODES) return -1;
    block = P6_FS_INODE_BLOCK + ino / P6_INODES_PER_BLOCK;
    if (p6_fs_read_block(block, disk_buf) != 0) return -1;
    ((p6_inode_t *)disk_buf)[ino % P6_INODES_PER_BLOCK] = *in;
    return p6_fs_write_block(block, disk_buf);
}
/* p6 end */
/* p6 begin: 块位图分配和回收。共享缓冲区须由调用方加锁。 */
#define P6_BITS_PER_BITMAP (P6_FS_BLOCK_SIZE * 8U)
int p6_block_free(uint32_t block)
{
    uint32_t map, bit;
    if (block <= P6_FS_DATA_BLOCK || block >= P6_FS_BLOCKS) return -1;
    map = P6_FS_BITMAP_BLOCK + block / P6_BITS_PER_BITMAP;
    bit = block % P6_BITS_PER_BITMAP;
    if (p6_fs_read_block(map, disk_buf) != 0) return -1;
    /* 已经空闲就报错，避免重复释放掩盖损坏。 */
    if (!(disk_buf[bit / 8] & (1U << (bit % 8)))) return -1;
    disk_buf[bit / 8] &= ~(1U << (bit % 8));
    return p6_fs_write_block(map, disk_buf);
}
/* p6 end */
/* p6 begin: 从位图找空块，先占位再清零，避免读到旧数据。 */
uint32_t p6_block_alloc(void)
{
    uint32_t map, bit, block;
    for (map = 0; map < P6_FS_BITMAP_BLOCKS; map++) {
        if (p6_fs_read_block(P6_FS_BITMAP_BLOCK + map, disk_buf) != 0) return 0;
        for (bit = 0; bit < P6_BITS_PER_BITMAP; bit++) {
            block = map * P6_BITS_PER_BITMAP + bit;
            if (block <= P6_FS_DATA_BLOCK || block >= P6_FS_BLOCKS) continue;
            if (disk_buf[bit / 8] & (1U << (bit % 8))) continue;
            /* 位图落盘后，这块才算被我们拿走。 */
            disk_buf[bit / 8] |= 1U << (bit % 8);
            if (p6_fs_write_block(P6_FS_BITMAP_BLOCK + map, disk_buf) != 0) return 0;
            memset(disk_buf, 0, P6_FS_BLOCK_SIZE);
            if (p6_fs_write_block(block, disk_buf) != 0) {
                /* 清零失败就把位图放回去，不交出半成品。 */
                p6_block_free(block);
                return 0;
            }
            return block;
        }
    }
    return 0;
}
/* p6 end */
/* p6 begin: inode 表里的 type 为 0 表示空槽，0 号和根目录不分配。 */
uint32_t p6_inode_alloc(uint32_t type)
{
    uint32_t b, slot, ino;
    p6_inode_t *table;
    if (type != P6_FS_FILE && type != P6_FS_DIR) return 0;
    for (b = 0; b < P6_FS_INODES / P6_INODES_PER_BLOCK; b++) {
        if (p6_fs_read_block(P6_FS_INODE_BLOCK + b, disk_buf) != 0) return 0;
        table = (p6_inode_t *)disk_buf;
        for (slot = 0; slot < P6_INODES_PER_BLOCK; slot++) {
            ino = b * P6_INODES_PER_BLOCK + slot;
            if (ino <= P6_FS_ROOT_INO || table[slot].type != P6_FS_UNUSED) continue;
            /* 槽里可能残留旧内容，重新使用前全部擦净。 */
            memset(&table[slot], 0, sizeof(p6_inode_t));
            table[slot].type = type;
            table[slot].nlink = 1;
            if (p6_fs_write_block(P6_FS_INODE_BLOCK + b, disk_buf) != 0) return 0;
            return ino;
        }
    }
    return 0;
}
/* p6 end */
