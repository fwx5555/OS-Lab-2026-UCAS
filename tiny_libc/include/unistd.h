#ifndef __UNISTD_H__
#define __UNISTD_H__

#include <stdint.h>
#include <stddef.h>
typedef int32_t pid_t;
typedef pid_t pthread_t;
/* p4 begin: pthread 库使用的线程系统调用封装 */
pid_t sys_thread_create(void (*entry)(void *), void *arg, void (*return_pc)(void));
int sys_thread_join(pthread_t thread);
void sys_thread_exit(void);
/* p4 end */

void sys_sleep(uint32_t time);
void sys_yield(void);
/* p6 begin */ void sys_screen_write(char *buff) /* p6 end */;
void sys_move_cursor(int x, int y);
void sys_reflush(void);
long sys_get_timebase(void);
long sys_get_tick(void);
int sys_mutex_init(int key);
void sys_mutex_acquire(int mutex_idx);
void sys_mutex_release(int mutex_idx);

/************************************************************/
/* TODO: [P3 task1] ps, getchar */
/* p4 begin: Shell 从 ps 取得下一空行 */
int sys_ps(void);
/* p4 end */
int  sys_getchar(void);

/* TODO: [P3 task1] exec, exit, kill waitpid */


#ifdef S_CORE 
pid_t sys_exec(int id, int argc, uint64_t arg0, uint64_t arg1, uint64_t arg2); //   保留框架 S-core 的原型分支。
#else 
pid_t sys_exec(char *name, int argc, char **argv); //   本次 A-Core 使用名称和字符串参数表。
#endif 




void sys_exit(void);
int  sys_kill(pid_t pid);
int  sys_waitpid(pid_t pid);
pid_t sys_getpid();


/* TODO: [P3 task2] barrier */ 
int  sys_barrier_init(int key, int goal);
void sys_barrier_wait(int bar_idx);
void sys_barrier_destroy(int bar_idx);

/* TODO: [P3 task2] condition */ 
int sys_condition_init(int key);
void sys_condition_wait(int cond_idx, int mutex_idx);
void sys_condition_signal(int cond_idx);
void sys_condition_broadcast(int cond_idx);
void sys_condition_destroy(int cond_idx);

/* TODO: [P3 task2] mailbox */ 
int sys_mbox_open(char * name);
void sys_mbox_close(int mbox_id);
int sys_mbox_send(int mbox_idx, void *msg, int msg_length);
int sys_mbox_recv(int mbox_idx, void *msg, int msg_length);

/* TODO: [P4-task5] shmpageget/dt */
/* shmpageget/dt */
void* sys_shmpageget(int key);
void sys_shmpagedt(void *addr);

/* net send and recv */
int sys_net_send(void *txpacket, int length);
int sys_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens);
/************************************************************/

/* p6: 文件系统入口。描述符和当前目录按进程维护。 */
/* 与任务书的文件读写命名兼容，保留已有 sys_f* 接口。 */
#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif
#ifndef O_RDONLY
#define O_RDONLY 1
#define O_WRONLY 2
#define O_RDWR 3
#endif
int sys_mkfs(void);
int sys_statfs(void);
int sys_cd(const char *path);
int sys_mkdir(const char *path);
int sys_rmdir(const char *path);
int sys_ls(const char *path, int detail);
int sys_touch(const char *path);
int sys_cat(const char *path);
int sys_open(const char *path, int access);
int sys_read(int fd, void *buffer, int count);
int sys_write(int fd, const void *buffer, int count);
void sys_close(int fd);
int sys_ln(const char *old_path, const char *new_path);
int sys_rm(const char *path);
int sys_lseek(int fd, int offset, int whence);
/* Shell 额外需要显示行数，用于把提示符移到输出之后。 */
int p6_ls_rows(const char *path, int detail);
int p6_cat_rows(const char *path);

/* 保留旧任务的兼容入口。 */
int sys_fopen(const char *path, int mode);
int sys_fclose(int fd);
int sys_fread(int fd, char *buf, int size);
int sys_fwrite(int fd, const char *buf, int size);
#endif
