#ifndef __UNISTD_H__
#define __UNISTD_H__

#include <stdint.h>
typedef int32_t pid_t;
typedef pid_t pthread_t;
/* p4 begin: pthread 库使用的线程系统调用封装 */
pid_t sys_thread_create(void (*entry)(void *), void *arg, void (*return_pc)(void));
int sys_thread_join(pthread_t thread);
void sys_thread_exit(void);
/* p4 end */

void sys_sleep(uint32_t time);
void sys_yield(void);
void sys_write(char *buff);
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

#endif
