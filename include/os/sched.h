/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 *               Author : Han Shukai (email : hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *        Process scheduling related content, such as: scheduler, process blocking,
 *                 process wakeup, process creation, process kill, etc.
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

#ifndef INCLUDE_SCHEDULER_H_
#define INCLUDE_SCHEDULER_H_

#include <type.h>
#include <os/list.h>

#define NUM_MAX_TASK 16

/* used to save register infomation */
typedef struct regs_context
{
    /* Saved main processor registers.*/
    reg_t regs[32];

    /* Saved special registers. */
    reg_t sstatus;
    reg_t sepc;
    reg_t sbadaddr;
    reg_t scause;
} regs_context_t;

/* used to save register infomation in switch_to */
typedef struct switchto_context
{
    /* Callee saved registers.*/
    reg_t regs[14];
} switchto_context_t;

typedef enum {
    TASK_BLOCKED,
    TASK_RUNNING,
    TASK_READY,
    TASK_EXITED,
} task_status_t;

/* Process Control Block */
typedef struct pcb
{
    /* register context */
    // NOTE: this order must be preserved, which is defined in regs.h!!
    reg_t kernel_sp;
    reg_t user_sp;
    ptr_t kernel_stack_base;
    ptr_t user_stack_base;

    /* previous, next pointer */
    list_node_t list;
    list_head wait_list;

    /* process id */
    pid_t pid;

    /* BLOCK | READY | RUNNING */
    task_status_t status;

    /* cursor position */
    int cursor_x;
    int cursor_y;

    /* time(seconds) to wake up sleeping PCB */
    uint64_t wakeup_time;

    /* p4 begin: 每个线程有独立栈和 TID，同进程共享地址空间 */
    // 根表和进程记录由同一组线程共享。
    uintptr_t pgdir;
    struct p4_process *process;
    // TID 区分执行流，用于线程等待和判定锁的持有者。
    pid_t tid;
    // 分别记这个线程能否被等待、是否已被一个等待者认领。
    int joinable;
    int join_claimed;
    /* p4 end */
} pcb_t;

/* ready queue to run */
extern list_head ready_queue;

/* sleep queue to be blocked in */
extern list_head sleep_queue;

/* current running task PCB */
register pcb_t * current_running asm("tp");
extern pid_t process_id;

extern pcb_t pcb[NUM_MAX_TASK];
extern pcb_t pid0_pcb;
extern const ptr_t pid0_stack;

extern void switch_to(pcb_t *prev, pcb_t *next);
void do_scheduler(void);
void do_sleep(uint32_t);

void do_block(list_node_t *, list_head *queue);
void do_unblock(list_node_t *);

/************************************************************/
/* TODO [P3-TASK1] exec exit kill waitpid ps*/
#ifdef S_CORE
extern pid_t do_exec(int id, int argc, uint64_t arg0, uint64_t arg1, uint64_t arg2);
#else
extern pid_t do_exec(char *name, int argc, char *argv[]);
#endif
extern void do_exit(void);
extern int do_kill(pid_t pid);
extern int do_waitpid(pid_t pid);
/* p4 begin: 返回 ps 表格后的第一行 */
// 返回表格后的第一空行，供 Shell 放下一次提示符。
extern int do_process_show(void);
/* p4 end */
extern pid_t do_getpid();


extern pcb_t *p3_current[2]; //   两个核当前实际使用的 PCB；就绪队列仍然共享。
extern volatile int p3_online[2]; //   仅用于启动/ps 观察，不把 CPU0 的初始化做第二遍。
extern volatile int p3_boot_ready; //   CPU0 发布全局初始化完成标记。
extern pcb_t p3_idle1; //   第二个核独立的 idle PCB，不能共用 pid0 的内核栈。
extern uint64_t get_current_cpu_id(void); //   使用框架 smp.S 提供的核号读取入口。
extern void lock_kernel(void); //   所有可调度内核路径使用同一把大内核锁。
extern void unlock_kernel(void); //   返回 U 态或 idle 前释放，换栈过程中不提前释放。
extern void p3_check_killed(void); //   另一个核收到 kill 后，在安全的内核入口退出。
extern void p3_secondary_main(void); //   第二核只做本核寄存器、idle 和定时器初始化。
/* p4 begin: 区分线程和进程的资源归属 */
// 创建时给出用户入口、参数和返回入口，等待时只需 TID。
extern pid_t do_thread_create(uintptr_t entry, uintptr_t arg, uintptr_t return_pc);
extern int do_thread_join(pid_t tid);
extern void do_thread_exit(void);
// 进程槽定位共享信箱引用，退出清理同时区分线程资源和进程资源。
extern int p4_process_slot(const pcb_t *task);
extern void p4_cleanup_thread_locks(pcb_t *task);
extern void p4_cleanup_process_mboxes(int slot);
/* p4 end */
extern pcb_t *p3_this_idle(void); //   调度空队列时选择本核自己的 idle。
extern void p3_sync_icache(void); //   新代码装载后每核同步一次取指视图，普通 trap 不反复 fence.i。




/************************************************************/

#endif
