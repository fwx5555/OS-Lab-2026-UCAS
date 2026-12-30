/* p6 begin: 进程的目录和打开文件表，底层磁盘操作须由调用方串行化。 */
#include <os/fs.h>
#include <os/sched.h>
#include <os/string.h>
#define P6_FD_MAX 16
#define P6_READ 1
#define P6_WRITE 2
/* 读写分别推进。SEEK_CUR 以最近一次成功传输或定位后的位置为基准。 */
typedef struct {
    uint32_t ino, read_pos, write_pos, current;
    int mode;
} p6_fd_t;
typedef struct { uint32_t cwd; p6_fd_t fd[P6_FD_MAX]; } p6_session_t;
static p6_session_t sessions[NUM_MAX_TASK];
static int mounted;
extern int p6_disk_mount(void), p6_disk_format(void);
extern int p6_inode_load(uint32_t, p6_inode_t *);
extern int p6_path_resolve(uint32_t, const char *, uint32_t *);
extern int p6_create_path(uint32_t, const char *, uint32_t, uint32_t *);
extern int p6_link_path(uint32_t, const char *, const char *);
extern int p6_unlink_path(uint32_t, const char *, uint32_t, uint32_t *);
extern int p6_reclaim_inode(uint32_t);
extern int p6_file_read(uint32_t, uint32_t, void *, uint32_t);
extern int p6_file_write(uint32_t, uint32_t, const void *, uint32_t);
/* 首次访问只尝试挂载，不会悄悄格式化用户的磁盘。 */
static p6_session_t *session(int slot)
{
    if (slot < 0 || slot >= NUM_MAX_TASK) return 0;
    if (!mounted && p6_disk_mount() < 0) return 0;
    mounted = 1;
    if (!sessions[slot].cwd) sessions[slot].cwd = P6_FS_ROOT_INO;
    return &sessions[slot];
}
/* 数打开引用，删掉最后一个名字后仍可通过旧描述符读写。 */
static int references(uint32_t ino)
{
    int n = 0;
    for (int s = 0; s < NUM_MAX_TASK; ++s)
        for (int f = 0; f < P6_FD_MAX; ++f)
            if (sessions[s].fd[f].ino == ino) ++n;
    return n;
}
static int maybe_reclaim(uint32_t ino)
{
    p6_inode_t node;
    if (references(ino)) return 0;
    if (p6_inode_load(ino, &node) < 0) return -1;
    return node.nlink ? 0 : p6_reclaim_inode(ino);
}
/* 格式化前拒绝仍在使用的文件或非根目录，避免悬空引用。 */
int p6_svc_format(void)
{
    for (int s = 0; s < NUM_MAX_TASK; ++s) {
        if (sessions[s].cwd && sessions[s].cwd != P6_FS_ROOT_INO) return -1;
        for (int f = 0; f < P6_FD_MAX; ++f)
            if (sessions[s].fd[f].ino) return -1;
    }
    mounted = 0;
    if (p6_disk_format() < 0) return -1;
    for (int s = 0; s < NUM_MAX_TASK; ++s) sessions[s].cwd = 0;
    mounted = 1;
    return 0;
}
/* 新进程继承工作目录；同进程内的线程共用一份状态。 */
void p6_svc_spawn(int parent, int child)
{
    if (child < 0 || child >= NUM_MAX_TASK) return;
    sessions[child].cwd = (parent >= 0 && parent < NUM_MAX_TASK &&
                           sessions[parent].cwd) ? sessions[parent].cwd : P6_FS_ROOT_INO;
}
/* 路径解析后先确认目标是目录，失败不改变工作目录。 */
int p6_svc_cd(int slot, const char *path)
{
    p6_session_t *s = session(slot);
    uint32_t ino;
    p6_inode_t node;
    if (!s || p6_path_resolve(s->cwd, path, &ino) < 0 ||
        p6_inode_load(ino, &node) < 0 || node.type != P6_FS_DIR) return -1;
    s->cwd = ino;
    return 0;
}
int p6_svc_create(int slot, const char *path, uint32_t type)
{
    p6_session_t *s = session(slot);
    if (!s || (type != P6_FS_DIR && type != P6_FS_FILE)) return -1;
    return p6_create_path(s->cwd, path, type, 0);
}
/* 硬链接复用同一个 inode；目录不能成为硬链接目标。 */
int p6_svc_link(int slot, const char *oldpath, const char *newpath)
{
    p6_session_t *s = session(slot);
    return s ? p6_link_path(s->cwd, oldpath, newpath) : -1;
}
/* 先阻止删除正在使用的工作目录，再摘名字并处理最后引用。 */
int p6_svc_remove(int slot, const char *path, uint32_t type)
{
    p6_session_t *s = session(slot);
    uint32_t ino, removed;
    if (!s || p6_path_resolve(s->cwd, path, &ino) < 0) return -1;
    if (type == P6_FS_DIR)
        for (int i = 0; i < NUM_MAX_TASK; ++i)
            if (sessions[i].cwd == ino) return -1;
    if (p6_unlink_path(s->cwd, path, type, &removed) < 0 || removed != ino)
        return -1;
    return maybe_reclaim(ino);
}
/* 复用描述符时清空旧位置。 */
int p6_svc_open(int slot, const char *path, int mode)
{
    p6_session_t *s = session(slot);
    p6_inode_t node;
    uint32_t ino;
    if (!s || mode < P6_READ || mode > (P6_READ | P6_WRITE)) return -1;
    if (p6_path_resolve(s->cwd, path, &ino) < 0 ||
        p6_inode_load(ino, &node) < 0 || node.type != P6_FS_FILE) return -1;
    for (int f = 0; f < P6_FD_MAX; ++f) {
        if (s->fd[f].ino) continue;
        s->fd[f] = (p6_fd_t){ .ino = ino, .mode = mode };
        return f;
    }
    return -1;
}
static p6_fd_t *get_fd(int slot, int fd)
{
    p6_session_t *s = session(slot);
    if (!s || fd < 0 || fd >= P6_FD_MAX || !s->fd[fd].ino) return 0;
    return &s->fd[fd];
}
/* 最后一个打开引用关闭时，才回收已经没有名字的文件。 */
int p6_svc_close(int slot, int fd)
{
    p6_fd_t *file = get_fd(slot, fd);
    uint32_t ino;
    if (!file) return -1;
    ino = file->ino;
    *file = (p6_fd_t){0};
    return maybe_reclaim(ino);
}
/* 读写先检查描述符权限；只按实际完成的字节推进位置。 */
int p6_svc_read(int slot, int fd, void *buf, int size)
{
    p6_fd_t *file = get_fd(slot, fd);
    int n;
    if (!file || !(file->mode & P6_READ) || size < 0) return -1;
    n = p6_file_read(file->ino, file->read_pos, buf, (uint32_t)size);
    if (n > 0) {
        file->read_pos += (uint32_t)n;
        file->current = file->read_pos;
    }
    return n;
}
int p6_svc_write(int slot, int fd, const void *buf, int size)
{
    p6_fd_t *file = get_fd(slot, fd);
    int n;
    if (!file || !(file->mode & P6_WRITE) || size < 0) return -1;
    /* sys_lseek 返回 int，不允许把文件扩展到无法表示的末尾。 */
    if ((uint32_t)size > 0x7fffffffU - file->write_pos) return -1;
    n = p6_file_write(file->ino, file->write_pos, buf, (uint32_t)size);
    if (n > 0) {
        file->write_pos += (uint32_t)n;
        file->current = file->write_pos;
    }
    return n;
}
/* seek 可以越过 EOF 而不分配块；写入时才补上稀疏映射。 */
long p6_svc_seek(int slot, int fd, long delta, int whence)
{
    p6_fd_t *file = get_fd(slot, fd);
    p6_inode_t node;
    long base;
    if (!file) return -1;
    if (whence == 0) base = 0;
    else if (whence == 1) base = file->current;
    else if (whence == 2) {
        if (p6_inode_load(file->ino, &node) < 0) return -1;
        base = node.size;
    } else return -1;
    /* 先比较再相加，负数和溢出都不能修改当前偏移。 */
    if (delta < -base || delta > 0x7fffffffL - base) return -1;
    file->current = (uint32_t)(base + delta);
    file->read_pos = file->write_pos = file->current;
    return file->current;
}
/* 最后一个线程退出时关闭本进程的全部引用，回收无名文件。 */
int p6_svc_cleanup(int slot)
{
    int result = 0;
    if (slot < 0 || slot >= NUM_MAX_TASK) return -1;
    for (int f = 0; f < P6_FD_MAX; ++f)
        if (sessions[slot].fd[f].ino && p6_svc_close(slot, f) < 0) result = -1;
    sessions[slot].cwd = 0;
    return result;
}
/* p6 begin: 统计和目录展示。缓冲区由大内核锁保护。 */
extern int p6_fs_read_block(uint32_t block, void *buffer);
extern int p6_map_lookup(const p6_inode_t *node, uint32_t logical, uint32_t *physical);
#include <printk.h>
static union {
    uint8_t bytes[P6_FS_BLOCK_SIZE];
    p6_dirent_t entries[P6_FS_BLOCK_SIZE / sizeof(p6_dirent_t)];
    p6_inode_t inodes[P6_FS_BLOCK_SIZE / sizeof(p6_inode_t)];
} p6_view __attribute__((aligned(512)));
/* 扫描磁盘位图和 inode 表，而不是相信可能失效的缓存计数。 */
int p6_svc_statfs(int slot)
{
    uint32_t blocks = 0, inodes = 0;
    if (!session(slot)) return -1;

    for (unsigned b = 0; b < P6_FS_BITMAP_BLOCKS; ++b) {
        if (p6_fs_read_block(P6_FS_BITMAP_BLOCK + b, p6_view.bytes)) return -1;
        for (unsigned i = 0; i < P6_FS_BLOCK_SIZE; ++i)
            for (unsigned bit = 0; bit < 8; ++bit)
                blocks += (p6_view.bytes[i] >> bit) & 1;
    }
    for (unsigned b = 0; b < P6_FS_INODE_BLOCKS; ++b) {
        if (p6_fs_read_block(P6_FS_INODE_BLOCK + b, p6_view.bytes)) return -1;
        for (unsigned i = 0; i < P6_FS_BLOCK_SIZE / sizeof(p6_inode_t); ++i)
            inodes += p6_view.inodes[i].type != P6_FS_UNUSED;
    }
    printk("magic=0x%x start=%d block=4096 B bitmap=1..4 inode=5..132 data=133\n",
           P6_FS_MAGIC, P6_FS_START_SECTOR);
    printk("blocks=%d/%d inodes=%d/%d (inode 0 reserved)\n",
           blocks, P6_FS_BLOCKS, inodes, P6_FS_INODES - 1);
    return 0;
}

/* 路径只解析一次。长格式再按目录项中的编号读 inode。 */
int p6_svc_ls(int slot, const char *path, int detail)
{
    p6_session_t *s = session(slot);
    p6_inode_t dir, child;
    uint32_t ino, block;
    int rows = 0;
    if (!s || p6_path_resolve(s->cwd, path, &ino) ||
        p6_inode_load(ino, &dir)) return -1;
    if (dir.type == P6_FS_FILE && detail) {
        const char *name = path;
        for (const char *p = path; *p; ++p)
            if (*p == '/') name = p + 1;
        printk("inode  links  bytes  name\n");
        printk("%d      %d      %d      %s\n", ino, dir.nlink, dir.size, name);
        return 2;
    }
    if (dir.type != P6_FS_DIR) return -1;
    if (detail) {
        printk("inode  links  bytes  name\n");
        ++rows;
    }
    for (unsigned off = 0; off < dir.size; off += P6_FS_BLOCK_SIZE) {
        if (p6_map_lookup(&dir, off / P6_FS_BLOCK_SIZE, &block) ||
            !block || p6_fs_read_block(block, p6_view.bytes)) return -1;
        for (unsigned i = 0; i < P6_FS_BLOCK_SIZE / sizeof(p6_dirent_t) &&
             off + i * sizeof(p6_dirent_t) < dir.size; ++i) {
            p6_dirent_t *e = &p6_view.entries[i];
            if (!e->ino) continue;
            if (detail) {
                if (p6_inode_load(e->ino, &child)) return -1;
                printk("%d      %d      %d      %s\n", e->ino, child.nlink, child.size, e->name);
                ++rows;
            } else printk("%s  ", e->name);
        }
    }
    if (!detail) { printk("\n"); ++rows; }
    return rows;
}
/* p6 end */

/* p6 begin: 只在超级块为空且磁盘布局安全时自动初始化。 */
int p6_boot_fs(void)
{
    if (!p6_disk_mount()) {
        mounted = 1;
        return 0;
    }
    if (p6_fs_read_block(0, p6_view.bytes)) return -1;
    for (unsigned i = 0; i < P6_FS_BLOCK_SIZE; ++i)
        if (p6_view.bytes[i]) return -1;
    return p6_svc_format() < 0 ? -1 : 1;
}
/* p6 end */
