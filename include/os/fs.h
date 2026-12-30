/* p6 begin: 磁盘布局与文件系统接口。块号均相对于文件系统起点。 */
#ifndef P6_FS_H
#define P6_FS_H

#include <type.h>

/* 前半留给内核、任务和换页，文件系统独占后 512 MiB。 */
#define P6_FS_START_SECTOR 1048576U
#define P6_FS_BLOCK_SIZE 4096U
#define P6_FS_SECTORS_PER_BLOCK 8U
#define P6_FS_BLOCKS 131072U
#define P6_FS_INODES 4096U
#define P6_FS_MAGIC 0x50364653U
#define P6_FS_VERSION 1U

/* 块 0 是超级块，后面依次是块位图、inode 表和数据区。 */
#define P6_FS_BITMAP_BLOCK 1U
#define P6_FS_BITMAP_BLOCKS 4U
#define P6_FS_INODE_BLOCK 5U
#define P6_FS_INODE_BLOCKS 128U
#define P6_FS_DATA_BLOCK 133U
#define P6_FS_ROOT_INO 1U
#define P6_FS_NAME_MAX 59U
#define P6_FS_DIRECT 8U
#define P6_FS_PTRS_PER_BLOCK 1024U

/* inode 为 128 字节；0 号保留，type 为 0 表示空槽。 */
#define P6_FS_UNUSED 0U
#define P6_FS_FILE 1U
#define P6_FS_DIR 2U
typedef struct p6_inode {
    uint32_t type, nlink, size, blocks; /* 类型、链接数、字节数、已占用块数 */
    uint32_t direct[P6_FS_DIRECT];    /* 小文件先用这些直接块 */
    uint32_t indirect1, indirect2;    /* 一级和二级索引，0 表示洞 */
    uint32_t reserved[18];            /* 留出扩展空间，保持磁盘格式固定 */
} p6_inode_t;

/* 固定 64 字节目录项；inode 为 0 的槽可以复用。 */
typedef struct p6_dirent {
    uint32_t ino;
    char name[P6_FS_NAME_MAX + 1];
} p6_dirent_t;

/* 布局改变时让编译器先报错，别悄悄错读旧镜像。 */
typedef char p6_inode_size_check[(sizeof(p6_inode_t) == 128) ? 1 : -1];
typedef char p6_dirent_size_check[(sizeof(p6_dirent_t) == 64) ? 1 : -1];

/* 超级块记录格式版本和区域位置，挂载前先核对。 */
typedef struct p6_super {
    uint32_t magic, version, block_size, blocks;
    uint32_t inodes, bitmap_block, inode_block, data_block;
} p6_super_t;

/* 进程态服务：调用者持有大内核锁，槽号对应进程而不是线程。 */
void p6_svc_spawn(int parent, int child);
int p6_svc_cleanup(int slot);
int p6_svc_format(void);
int p6_svc_cd(int slot, const char *path);
int p6_svc_create(int slot, const char *path, uint32_t type);
int p6_svc_link(int slot, const char *oldpath, const char *newpath);
int p6_svc_remove(int slot, const char *path, uint32_t type);
/* 描述符和偏移属于进程中的共享状态，读写权限在这里检查。 */
int p6_svc_open(int slot, const char *path, int mode);
int p6_svc_close(int slot, int fd);
int p6_svc_read(int slot, int fd, void *buf, int size);
int p6_svc_write(int slot, int fd, const void *buf, int size);
long p6_svc_seek(int slot, int fd, long delta, int whence);
/* p6: 系统调用入口先检查用户地址，再交给串行化的服务层。 */
int p6_boot_fs(void);
int p6_svc_statfs(int slot);
int p6_svc_ls(int slot, const char *path, int detail);
long do_fs_stat(void);
long do_fs_ls(const char *path, int detail);
long do_fs_mkfs(void);
long do_fs_cd(const char *p);
long do_fs_create(const char *p, int type);
long do_fs_remove(const char *p, int type);
long do_fs_link(const char *old, const char *newpath);
long do_fs_open(const char *p, int mode);
long do_fs_close(int fd);
long do_fs_read(int fd, char *buf, int size);
long do_fs_write(int fd, const char *buf, int size);
long do_fs_seek(int fd, long delta, int whence);
#endif
/* p6 end */
