/* p6 begin: 用户指针先复制进内核，再交给文件服务。 */
#include <os/fs.h>
#include <os/mm.h>
#include <os/sched.h>

#define P6_PATH_MAX 256
static char path_a[P6_PATH_MAX], path_b[P6_PATH_MAX];
static unsigned char io_buf[4096];
/* 大内核锁保护暂存区；槽号属于进程而非线程。 */
static int caller_slot(void) { return p4_process_slot(current_running); }
static int copy_path(char *dst, const char *src)
{
    if (!src || caller_slot() < 0) return -1;
    return p4_read_user_string(dst, P6_PATH_MAX, current_running->pgdir,
                               (uintptr_t)src) < 0 ? -1 : 0;
}

/* 路径先检查并拷贝，坏指针不会直接交给磁盘层。 */
long do_fs_mkfs(void)
{
    /* P6 课件第 11 页：手动 mkfs 同样先检查已有文件系统。 */
    return caller_slot() < 0 || p6_boot_fs() < 0 ? -1 : 0;
}
long do_fs_stat(void) { return p6_svc_statfs(caller_slot()); }
long do_fs_ls(const char *p, int detail)
{
    if (detail != 0 && detail != 1) return -1;
    /* NULL 仅在 ls 中表示当前目录，其余操作仍严格校验路径。 */
    if (!p) return p6_svc_ls(caller_slot(), ".", detail);
    return copy_path(path_a, p) < 0 ? -1 : p6_svc_ls(caller_slot(), path_a, detail);
}
long do_fs_cd(const char *p) { return copy_path(path_a, p) < 0 ? -1 : p6_svc_cd(caller_slot(), path_a); }
long do_fs_create(const char *p, int type)
{
    return copy_path(path_a, p) < 0 ? -1 : p6_svc_create(caller_slot(), path_a, type);
}
long do_fs_remove(const char *p, int type)
{
    return copy_path(path_a, p) < 0 ? -1 : p6_svc_remove(caller_slot(), path_a, type);
}
long do_fs_link(const char *old, const char *newpath)
{
    if (copy_path(path_a, old) < 0 || copy_path(path_b, newpath) < 0) return -1;
    return p6_svc_link(caller_slot(), path_a, path_b);
}
long do_fs_open(const char *p, int mode)
{
    return copy_path(path_a, p) < 0 ? -1 : p6_svc_open(caller_slot(), path_a, mode);
}
long do_fs_close(int fd) { return p6_svc_close(caller_slot(), fd); }
long do_fs_seek(int fd, long delta, int whence) { return p6_svc_seek(caller_slot(), fd, delta, whence); }

/* 每次只碰一个用户页，先验权限再推进文件偏移。 */
static long transfer(int fd, uintptr_t user, int size, int writing)
{
    int slot = caller_slot(), done = 0, count, n;
    uintptr_t pgdir;
    if (slot < 0 || size < 0) return -1;
    pgdir = current_running->pgdir;
    if (!size) return writing ? p6_svc_write(slot, fd, io_buf, 0) : p6_svc_read(slot, fd, io_buf, 0);
    if (user < PAGE_SIZE || user >= P4_USER_TOP || (uintptr_t)size > P4_USER_TOP - user) return -1;
    while (done < size) {
        count = PAGE_SIZE - ((user + done) % PAGE_SIZE);
        if (count > size - done) count = size - done;
        if (!p4_user_access(pgdir, user + done, writing ? _PAGE_READ : _PAGE_WRITE))
            return done ? done : -1;
        if (writing && p4_copy_from_user(io_buf, pgdir, user + done, count) < 0)
            return done ? done : -1;
        /* 写入先拷到内核；读取后再拷回，避免把用户地址交给磁盘层。 */
        n = writing ? p6_svc_write(slot, fd, io_buf, count) : p6_svc_read(slot, fd, io_buf, count);
        if (n < 0) return done ? done : -1;
        if (!writing && n > 0 && p4_copy_to_user(pgdir, user + done, io_buf, n) < 0)
            return done ? done : -1;
        done += n;
        if (n < count) break;
    }
    return done;
}
long do_fs_read(int fd, char *buf, int size) { return transfer(fd, (uintptr_t)buf, size, 0); }
long do_fs_write(int fd, const char *buf, int size) { return transfer(fd, (uintptr_t)buf, size, 1); }
/* p6 end */
