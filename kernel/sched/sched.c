#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/mm.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>

pcb_t pcb[NUM_MAX_TASK];
const ptr_t pid0_stack = INIT_KERNEL_STACK + PAGE_SIZE;
pcb_t pid0_pcb = {
    .pid = 0,
    .kernel_sp = (ptr_t)pid0_stack,
    .user_sp = (ptr_t)pid0_stack
};

LIST_HEAD(ready_queue);
LIST_HEAD(sleep_queue);

/* global process id */
pid_t process_id = 1;

void do_scheduler(void)
{
    // TODO: [p2-task3] Check sleep queue to wake up PCBs



    check_sleeping(); // 每次调度先把已到截止时间的睡眠任务唤醒。





    /************************************************************/
    /* Do not touch this comment. Reserved for future projects. */
    /************************************************************/

    // TODO: [p2-task1] Modify the current_running pointer.



    pcb_t *prev = current_running; // 保存旧 PCB，换栈时需要记录它的内核 sp。
    if (prev->pid != 0 && prev->status == TASK_RUNNING) { // 只有仍可运行的用户任务参与轮转，pid0 不入队。
        prev->status = TASK_READY; // 旧任务让出 CPU，但仍然可以运行。
        list_add_tail(&prev->list, &ready_queue); // 插入就绪队尾，形成 FIFO 轮转。
    } // 阻塞任务由所属等待队列管理，不重复入队。
    list_node_t *node = list_pop(&ready_queue); // 取最早就绪的任务，并从队列摘除。
    pcb_t *next = node ? list_entry(node, pcb_t, list) : &pid0_pcb; // 没有就绪任务时返回空闲 pid0。
    next->status = TASK_RUNNING; // 新任务获得 CPU。
    current_running = next; // 框架把此指针绑定在 tp，内核服务据此访问 PCB。






    // TODO: [p2-task1] switch_to current_running



    if (prev != next) { // 同一个任务无需无效的自我换栈。
        switch_to(prev, next); // 保存旧任务的 callee-saved 帧，恢复新任务的帧。
    } // 旧任务以后再次被调度时，从这次 switch_to 后继续执行。





}

void do_sleep(uint32_t sleep_time)
{
    // TODO: [p2-task3] sleep(seconds)
    // NOTE: you can assume: 1 second = 1 `timebase` ticks
    // 1. block the current_running
    // 2. set the wake up time for the blocked task
    // 3. reschedule because the current_running is blocked.



    current_running->wakeup_time = get_timer() + sleep_time; // PCB 字段约定为秒，保存绝对唤醒时间。
    do_block(&current_running->list, &sleep_queue); // 加入睡眠队列，并调度其他可运行任务。




}

void do_block(list_node_t *pcb_node, list_head *queue)
{
    // TODO: [p2-task2] block the pcb task into the block queue


//暂时取消任务的运行资格，并切走。
//pcb_node：要阻塞的任务，其 PCB 内部链表节点的地址。queue：要加入的等待队列头地址。
    pcb_t *task = list_entry(pcb_node, pcb_t, list); //节点地址 − list成员偏移 = PCB起始地址
    task->status = TASK_BLOCKED; //阻塞
    list_del(pcb_node); // 节点从当前链表中摘除
    list_add_tail(pcb_node, queue); // 按到达顺序加入指定等待队列。
    do_scheduler(); // 当前任务睡眠，切换到其他任务




}

void do_unblock(list_node_t *pcb_node)
{
    // TODO: [p2-task2] unblock the `pcb` from the block queue



    pcb_t *task = list_entry(pcb_node, pcb_t, list); 
    list_del(pcb_node); // 从锁等待队列中摘除。
    task->status = TASK_READY; 
    list_add_tail(pcb_node, &ready_queue); // 加入就绪队尾




}