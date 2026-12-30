/* p6 begin: 普通文件的跨块读写；调用方必须持有文件系统锁。 */
#include <os/fs.h>
#include <os/string.h>
extern int p6_inode_load(uint32_t ino, p6_inode_t *node);
extern int p6_inode_store(uint32_t ino, const p6_inode_t *node);
extern int p6_map_lookup(const p6_inode_t *node, uint32_t logical, uint32_t *physical);
extern int p6_map_ensure(p6_inode_t *node, uint32_t logical, uint32_t *physical);
extern int p6_fs_read_block(uint32_t block, void *buffer);
extern int p6_fs_write_block(uint32_t block, void *buffer);
/* 一次只搬一个块，缓冲区与其他底层缓冲区一样受全局锁保护。 */
static uint8_t file_buf[P6_FS_BLOCK_SIZE];
int p6_file_read(uint32_t ino, uint32_t offset, void *buffer, uint32_t length)
{
    p6_inode_t node;
    uint32_t done = 0, block, within, n;
    uint8_t *out = (uint8_t *)buffer;
    if ((!buffer && length) || length > 0x7fffffffU ||
        p6_inode_load(ino, &node) < 0 || node.type != P6_FS_FILE)
        return -1;
    if (offset >= node.size) return 0;
    if (length > node.size - offset) length = node.size - offset;
    /* 每轮最多读到块尾；没有物理块的空洞直接返回零。 */
    while (done < length) {
        within = (offset + done) % P6_FS_BLOCK_SIZE;
        n = P6_FS_BLOCK_SIZE - within;
        if (n > length - done) n = length - done;
        if (p6_map_lookup(&node, (offset + done) / P6_FS_BLOCK_SIZE, &block) < 0)
            return done ? (int)done : -1;
        if (!block) memset(out + done, 0, n);
        else {
            if (p6_fs_read_block(block, file_buf) < 0) return done ? (int)done : -1;
            memcpy(out + done, file_buf + within, n);
        }
        done += n;
    }
    return (int)done;
}
/* 写入前先按需准备块，未写过的间隙仍然是稀疏空洞。 */
int p6_file_write(uint32_t ino, uint32_t offset, const void *buffer, uint32_t length)
{
    p6_inode_t node;
    uint32_t done = 0, block, within, n, end;
    const uint8_t *in = (const uint8_t *)buffer;
    if ((!buffer && length) || length > 0x7fffffffU ||
        length > 0xffffffffU - offset ||
        p6_inode_load(ino, &node) < 0 || node.type != P6_FS_FILE)
        return -1;
    while (done < length) {
        within = (offset + done) % P6_FS_BLOCK_SIZE;
        n = P6_FS_BLOCK_SIZE - within;
        if (n > length - done) n = length - done;
        /* 映射可能更新 inode，先保存根指针再改数据。 */
        if (p6_map_ensure(&node, (offset + done) / P6_FS_BLOCK_SIZE, &block) < 0 ||
            p6_inode_store(ino, &node) < 0)
            return done ? (int)done : -1;
        /* 非整块写保留两侧旧数据，新块在分配时已经清零。 */
        if (p6_fs_read_block(block, file_buf) < 0) return done ? (int)done : -1;
        memcpy(file_buf + within, (uint8_t *)in + done, n);
        if (p6_fs_write_block(block, file_buf) < 0) return done ? (int)done : -1;
        end = offset + done + n;
        if (end > node.size) node.size = end;
        if (p6_inode_store(ino, &node) < 0) return done ? (int)done : -1;
        done += n;
    }
    return (int)done;
}
/* p6 end */
