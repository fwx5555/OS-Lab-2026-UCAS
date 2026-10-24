/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 *               Author : Han Shukai (email : hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *                                   Thread Lock
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * */

#ifndef INCLUDE_LOCK_H_
#define INCLUDE_LOCK_H_

#include <os/list.h>

#define LOCK_NUM 16

typedef enum {
    UNLOCKED,
    LOCKED,
} lock_status_t;

typedef struct spin_lock
{
    volatile lock_status_t status;
} spin_lock_t;

typedef struct mutex_lock
{
    spin_lock_t lock;
    list_head block_queue;
    int key;
    pid_t owner; // [P3必要配套修改] 持有者 PID；退出/kill 时据此交接锁，不改变前面字段。
} mutex_lock_t;

void init_locks(void);

void spin_lock_init(spin_lock_t *lock);
int spin_lock_try_acquire(spin_lock_t *lock);
void spin_lock_acquire(spin_lock_t *lock);
void spin_lock_release(spin_lock_t *lock);

int do_mutex_lock_init(int key);
void do_mutex_lock_acquire(int mlock_idx);
void do_mutex_lock_release(int mlock_idx);

/************************************************************/
typedef struct barrier
{
    // TODO [P3-TASK2 barrier]



    int used; // [P3修改] 固定表槽是否已由某个 key 创建。
    int key; // [P3修改] 相同 key 返回同一屏障。
    int goal; // [P3修改] 本轮必须到齐的参与者数量。
    int arrived; // [P3修改] 本轮已经到达的参与者数量。
    unsigned round; // [P3修改] 最后一个参与者到达后推进轮次。
    list_head wait_queue; // [P3修改] 尚未到齐时在这里阻塞。



} barrier_t;

#define BARRIER_NUM 16

void init_barriers(void);
int do_barrier_init(int key, int goal);
void do_barrier_wait(int bar_idx);
void do_barrier_destroy(int bar_idx);

typedef struct condition
{
    // TODO [P3-TASK2 condition]



    int used; // [P3修改] 条件变量槽的生命周期标记。
    int key; // [P3修改] 同 key 共享等待队列。
    list_head wait_queue; // [P3修改] 条件不满足的任务在此等待，醒来后重新检查条件。



} condition_t;

#define CONDITION_NUM 16

void init_conditions(void);
int do_condition_init(int key);
void do_condition_wait(int cond_idx, int mutex_idx);
void do_condition_signal(int cond_idx);
void do_condition_broadcast(int cond_idx);
void do_condition_destroy(int cond_idx);

typedef struct semaphore
{
    // TODO [P3-TASK2 semaphore]
} semaphore_t;

#define SEMAPHORE_NUM 16

void init_semaphores(void);
int do_semaphore_init(int key, int init);
void do_semaphore_up(int sema_idx);
void do_semaphore_down(int sema_idx);
void do_semaphore_destroy(int sema_idx);

#define MAX_MBOX_LENGTH (64)

typedef struct mailbox
{
    // TODO [P3-TASK2 mailbox]



    int used; // [P3修改] 是否正在使用该有名信箱。
    char name[32]; // [P3修改] 名称容量按本项目应用名称同样取 32 字节。
    int references; // [P3修改] open 引用总数；最后一个 close 才回收。
    unsigned char buffer[MAX_MBOX_LENGTH]; // [P3修改] 框架规定的 64B 环形字节缓冲。
    int head; // [P3修改] 下一个待读字节的下标。
    int tail; // [P3修改] 下一个待写字节的下标。
    int count; // [P3修改] 当前已有多少字节，而不是多少条消息。
    mutex_lock_t mutex; // [P3修改] 每个信箱独立的睡眠互斥锁，不占用用户锁的 key 槽。
    condition_t not_full; // [P3修改] 空间不足时发送者等待。
    condition_t not_empty; // [P3修改] 数据不足时接收者等待。



} mailbox_t;

#define MBOX_NUM 16
void init_mbox();
int do_mbox_open(char *name);
void do_mbox_close(int mbox_idx);
int do_mbox_send(int mbox_idx, void * msg, int msg_length);
int do_mbox_recv(int mbox_idx, void * msg, int msg_length);

/************************************************************/

#endif
