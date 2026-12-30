/* p6 begin: 文件系统的磁盘块、inode 和位图管理。 */
#include <os/fs.h>
#include <os/kernel.h>
#include <os/mm.h>
#include <os/string.h>

/* BIOS 按 512 字节扇区工作，这里统一换算成 4 KiB 块。 */
int p6_fs_read_block(uint32_t block, void *buffer)
{
    if (!buffer || block >= P6_FS_BLOCKS)
        return -1; /* 越界时绝不碰文件系统以外的扇区 */
    return bios_sd_read(kva2pa((uintptr_t)buffer), P6_FS_SECTORS_PER_BLOCK,
        P6_FS_START_SECTOR + block * P6_FS_SECTORS_PER_BLOCK) < 0 ? -1 : 0;
}

int p6_fs_write_block(uint32_t block, void *buffer)
{
    if (!buffer || block >= P6_FS_BLOCKS)
        return -1;
    return bios_sd_write(kva2pa((uintptr_t)buffer), P6_FS_SECTORS_PER_BLOCK,
        P6_FS_START_SECTOR + block * P6_FS_SECTORS_PER_BLOCK) < 0 ? -1 : 0;
        
}

/* p6 end */

