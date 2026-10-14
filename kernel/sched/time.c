#include <os/list.h>
#include <os/sched.h>
#include <type.h>

uint64_t time_elapsed = 0;
uint64_t time_base = 0;

uint64_t get_ticks()
{
    __asm__ __volatile__(
        "rdtime %0"
        : "=r"(time_elapsed));
    return time_elapsed;
}

uint64_t get_timer()
{
    return get_ticks() / time_base;
}

uint64_t get_time_base()
{
    return time_base;
}

void latency(uint64_t time)
{
    uint64_t begin_time = get_timer();

    while (get_timer() - begin_time < time);
    return;
}

void check_sleeping(void)
{
    // TODO: [p2-task3] Pick out tasks that should wake up from the sleep queue



    // [P2修改开始] 遍历睡眠队列，达到秒级截止时间的任务进入就绪队列。
    uint64_t now = get_timer(); // get_timer 已由框架把 ticks 转换为秒。
    list_node_t *node = sleep_queue.next; // 从队首开始检查所有睡眠任务。
    while (node != &sleep_queue) { // 回到队列头时停止，不能把队列头当作 PCB。
        list_node_t *next = node->next; // 先保存后继，因为唤醒会将当前节点摘除。
        pcb_t *task = list_entry(node, pcb_t, list); // 从嵌入的节点恢复 PCB。
        if (task->wakeup_time <= now) { // 截止时间到达或已经过去，应立即唤醒。
            do_unblock(node); // 摘出睡眠队列并标记 READY，加入就绪队尾。
        }
        node = next; // 检查原来的下一个节点，不访问已经移动的链。
    }
    // [P2修改结束]




}