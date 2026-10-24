#include <os/lock.h>
#include <os/sched.h>
#include <os/list.h>
#include <atomic.h>

mutex_lock_t mlocks[LOCK_NUM];

void init_locks(void)
{
    /* TODO: [p2-task2] initialize mlocks */



    //  系统启动时统一初始化锁，之后同 key 初始化不会重置状态。
    for (int i = 0; i < LOCK_NUM; ++i) { // 框架提供 LOCK_NUM 把锁。
        spin_lock_init(&mlocks[i].lock); // 初始状态为 UNLOCKED。
        list_init(&mlocks[i].block_queue); // 初始化每把锁的 FIFO 等待队列。
        mlocks[i].key = i; // 按 key 取模映射到固定锁槽。



        mlocks[i].owner = 0; // [P3修改] 启动时无持有者；重复 init(key) 不会清掉别人的持锁状态。




    }
    




}

void spin_lock_init(spin_lock_t *lock)
{
    /* TODO: [p2-task2] initialize spin lock */

    lock->status = UNLOCKED; // 初始化时没有任务持有锁。


}

int spin_lock_try_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] try to acquire spin lock */

    return atomic_swap(LOCKED, (ptr_t)&lock->status) == UNLOCKED; 
    //旧状态 = atomic_swap(LOCKED, 锁状态的地址);返回旧值，是否成功 = (旧状态 == UNLOCKED);
    //UNLOCKED，成功拿到锁，返回 1。LOCKED	已被占用，返回 0


}

void spin_lock_acquire(spin_lock_t *lock)
{
    /* TODO: [p2-task2] acquire spin lock */

    while (!spin_lock_try_acquire(lock)) { // 自旋锁忙等，直到原子取锁成功。
    }


}

void spin_lock_release(spin_lock_t *lock)
{
    /* TODO: [p2-task2] release spin lock */

    atomic_swap(UNLOCKED, (ptr_t)&lock->status); //释放自旋锁

}

int do_mutex_lock_init(int key)
{
    /* TODO: [p2-task2] initialize mutex lock */

    return (int)((unsigned int)key % LOCK_NUM); // 取得锁的槽号


}

void do_mutex_lock_acquire(int mlock_idx)
{
    /* TODO: [p2-task2] acquire mutex lock */



    extern void p3_mutex_acquire(mutex_lock_t *lock); // [P3修改] 复用同一睡眠锁协议，信箱也可嵌入该结构。
    if (mlock_idx >= 0 && mlock_idx < LOCK_NUM) p3_mutex_acquire(&mlocks[mlock_idx]); // [P3修改] 索引来自 init 返回值。




}

void do_mutex_lock_release(int mlock_idx)
{
    /* TODO: [p2-task2] release mutex lock */



    extern void p3_mutex_release(mutex_lock_t *lock); // [P3修改] 释放或 FIFO 交接，不允许无持有权解锁。
    if (mlock_idx >= 0 && mlock_idx < LOCK_NUM && mlocks[mlock_idx].owner == current_running->pid) p3_mutex_release(&mlocks[mlock_idx]); // [P3修改] 持有者才释放。




}



// [P3必要配套修改开始] 框架 lock.h 只有 P3 声明，此处追加对象表、同步服务与退出清理。
#include <os/string.h> // [P3必要配套修改] 与本块的流程和接口配套。

static barrier_t p3_barriers[BARRIER_NUM]; // [P3必要配套修改] 固定大小对象表，不引入无关动态分配器。
static condition_t p3_conditions[CONDITION_NUM]; // [P3必要配套修改] 用户条件变量与信箱内嵌条件变量彼此独立。
static mailbox_t p3_mboxes[MBOX_NUM]; // [P3必要配套修改] 具名共享信箱表。
static int p3_mbox_refs[NUM_MAX_TASK][MBOX_NUM]; // [P3必要配套修改] 每个 PCB 槽的 open 次数，退出时只释放自己的引用。

void p3_mutex_acquire(mutex_lock_t *lock) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (spin_lock_try_acquire(&lock->lock)) { // [P3必要配套修改] 尝试原子占有空闲状态。
        lock->owner = current_running->pid; // [P3必要配套修改] 新取得者登记持有权。
    } else { // [P3必要配套修改] 已被占用，用户互斥锁不是大内核自旋锁，不能忙等占住 CPU。
        do_block(&current_running->list, &lock->block_queue); // [P3必要配套修改] 唤醒时 release 已经把 owner 直接交给本 PID。
    } // [P3必要配套修改] 与本块的流程和接口配套。
} // [P3必要配套修改] 与本块的流程和接口配套。

void p3_mutex_release(mutex_lock_t *lock) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (list_empty(&lock->block_queue)) { // [P3必要配套修改] 没有等待者才真正变为 UNLOCKED。
        lock->owner = 0; // [P3必要配套修改] 不再有持有者。
        spin_lock_release(&lock->lock); // [P3必要配套修改] 原子释放，后续 acquire 可成功。
    } else { // [P3必要配套修改] 存在等待者时保留 LOCKED，避免新来任务抢走已交接的锁。
        pcb_t *next = list_entry(lock->block_queue.next, pcb_t, list); // [P3必要配套修改] FIFO 选择队首。
        lock->owner = next->pid; // [P3必要配套修改] 在唤醒前完成持有权转移。
        do_unblock(&next->list); // [P3必要配套修改] 从锁等待队列移动到 ready_queue，之后被调度即可继续。
    } // [P3必要配套修改] 与本块的流程和接口配套。
} // [P3必要配套修改] 与本块的流程和接口配套。

void init_barriers(void) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    memset(p3_barriers, 0, sizeof(p3_barriers)); // [P3必要配套修改] 仅 CPU0 启动时清共享表。
    for (int i = 0; i < BARRIER_NUM; ++i) list_init(&p3_barriers[i].wait_queue); // [P3必要配套修改] 空队列必须自环。
} // [P3必要配套修改] 与本块的流程和接口配套。

int do_barrier_init(int key, int goal) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (goal <= 0) return -1; // [P3必要配套修改] 到齐人数必须为正。
    for (int i = 0; i < BARRIER_NUM; ++i) if (p3_barriers[i].used && p3_barriers[i].key == key) return i; // [P3必要配套修改] 同 key 不能重置进行中的轮次。
    for (int i = 0; i < BARRIER_NUM; ++i) { // [P3必要配套修改] 找一个尚未使用的固定槽。
        if (p3_barriers[i].used) continue; // [P3必要配套修改] 不覆盖现有对象。
        p3_barriers[i].used = 1; // [P3必要配套修改] 发布对象的生命周期。
        p3_barriers[i].key = key; // [P3必要配套修改] 保存查找键。
        p3_barriers[i].goal = goal; // [P3必要配套修改] 所有轮次使用同一到齐人数。
        p3_barriers[i].arrived = 0; // [P3必要配套修改] 新对象尚无人到达。
        p3_barriers[i].round = 0; // [P3必要配套修改] 从第 0 轮开始。
        list_init(&p3_barriers[i].wait_queue); // [P3必要配套修改] 复用槽时重建空队列。
        return i; // [P3必要配套修改] 返回稳定句柄。
    } // [P3必要配套修改] 与本块的流程和接口配套。
    return -1; // [P3必要配套修改] 对象表已满。
} // [P3必要配套修改] 与本块的流程和接口配套。

void do_barrier_wait(int idx) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (idx < 0 || idx >= BARRIER_NUM || !p3_barriers[idx].used) return; // [P3必要配套修改] 只操作有效句柄。
    barrier_t *bar = &p3_barriers[idx]; // [P3必要配套修改] 使用指定屏障。
    if (++bar->arrived == bar->goal) { // [P3必要配套修改] 最后一个参与者负责打开本轮屏障。
        bar->arrived = 0; // [P3必要配套修改] 先清计数，为下一轮做好准备。
        ++bar->round; // [P3必要配套修改] 标明当前轮已经完成。
        while (!list_empty(&bar->wait_queue)) do_unblock(bar->wait_queue.next); // [P3必要配套修改] 唤醒本轮全部先到者。
    } else { // [P3必要配套修改] 尚未到齐时让出 CPU，不在临界区空转。
        do_block(&current_running->list, &bar->wait_queue); // [P3必要配套修改] 唤醒后代表这一轮已到齐。
    } // [P3必要配套修改] 与本块的流程和接口配套。
} // [P3必要配套修改] 与本块的流程和接口配套。

void do_barrier_destroy(int idx) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (idx < 0 || idx >= BARRIER_NUM || !p3_barriers[idx].used) return; // [P3必要配套修改] 只销毁有效对象。
    while (!list_empty(&p3_barriers[idx].wait_queue)) do_unblock(p3_barriers[idx].wait_queue.next); // [P3必要配套修改] 不遗留挂在已销毁对象的节点。
    p3_barriers[idx].used = 0; // [P3必要配套修改] 槽重新可供 init 使用。
    p3_barriers[idx].arrived = 0; // [P3必要配套修改] 清除当前轮计数。
} // [P3必要配套修改] 与本块的流程和接口配套。

void init_conditions(void) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    memset(p3_conditions, 0, sizeof(p3_conditions)); // [P3必要配套修改] CPU0 统一初始化。
    for (int i = 0; i < CONDITION_NUM; ++i) list_init(&p3_conditions[i].wait_queue); // [P3必要配套修改] 初始无等待者。
} // [P3必要配套修改] 与本块的流程和接口配套。

int do_condition_init(int key) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    for (int i = 0; i < CONDITION_NUM; ++i) if (p3_conditions[i].used && p3_conditions[i].key == key) return i; // [P3必要配套修改] 同 key 共用且不清等待队列。
    for (int i = 0; i < CONDITION_NUM; ++i) { // [P3必要配套修改] 分配一个空槽。
        if (p3_conditions[i].used) continue; // [P3必要配套修改] 跳过已存在对象。
        p3_conditions[i].used = 1; // [P3必要配套修改] 标记有效。
        p3_conditions[i].key = key; // [P3必要配套修改] 保存名称键。
        list_init(&p3_conditions[i].wait_queue); // [P3必要配套修改] 重建空队列。
        return i; // [P3必要配套修改] 返回条件变量句柄。
    } // [P3必要配套修改] 与本块的流程和接口配套。
    return -1; // [P3必要配套修改] 没有可分配槽。
} // [P3必要配套修改] 与本块的流程和接口配套。

static void p3_condition_wait(condition_t *cond, mutex_lock_t *mutex) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    p3_mutex_release(mutex); // [P3必要配套修改] 大内核锁仍然持有，因此“解互斥锁→入条件队列”之间另一核不能 signal。
    do_block(&current_running->list, &cond->wait_queue); // [P3必要配套修改] 阻塞与调度仍在同一内核临界区完成。
    p3_mutex_acquire(mutex); // [P3必要配套修改] 被唤醒不等于得到互斥锁，返回前必须重新取得它。
} // [P3必要配套修改] 与本块的流程和接口配套。

static void p3_condition_broadcast(condition_t *cond) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    while (!list_empty(&cond->wait_queue)) do_unblock(cond->wait_queue.next); // [P3必要配套修改] 全部变 READY，调用方仍需 while 重检条件。
} // [P3必要配套修改] 与本块的流程和接口配套。

void do_condition_wait(int cond_idx, int mutex_idx) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (cond_idx < 0 || cond_idx >= CONDITION_NUM || !p3_conditions[cond_idx].used || mutex_idx < 0 || mutex_idx >= LOCK_NUM) return; // [P3必要配套修改] 句柄由 init 返回。
    if (mlocks[mutex_idx].owner != current_running->pid) return; // [P3必要配套修改] wait 必须在持有相关互斥锁时调用。
    p3_condition_wait(&p3_conditions[cond_idx], &mlocks[mutex_idx]); // [P3必要配套修改] 原子解锁/睡眠，醒后重新加锁。
} // [P3必要配套修改] 与本块的流程和接口配套。

void do_condition_signal(int idx) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (idx < 0 || idx >= CONDITION_NUM || !p3_conditions[idx].used) return; // [P3必要配套修改] 忽略无效对象。
    if (!list_empty(&p3_conditions[idx].wait_queue)) do_unblock(p3_conditions[idx].wait_queue.next); // [P3必要配套修改] FIFO 唤醒一个等待者。
} // [P3必要配套修改] 与本块的流程和接口配套。

void do_condition_broadcast(int idx) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (idx >= 0 && idx < CONDITION_NUM && p3_conditions[idx].used) p3_condition_broadcast(&p3_conditions[idx]); // [P3必要配套修改] 唤醒全部而非直接运行它们。
} // [P3必要配套修改] 与本块的流程和接口配套。

void do_condition_destroy(int idx) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (idx < 0 || idx >= CONDITION_NUM || !p3_conditions[idx].used) return; // [P3必要配套修改] 只销毁有效条件变量。
    p3_condition_broadcast(&p3_conditions[idx]); // [P3必要配套修改] 清空等待节点，避免悬挂。
    p3_conditions[idx].used = 0; // [P3必要配套修改] 归还固定槽。
} // [P3必要配套修改] 与本块的流程和接口配套。

void init_mbox(void) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    memset(p3_mboxes, 0, sizeof(p3_mboxes)); // [P3必要配套修改] 有名信箱初始均未创建。
    memset(p3_mbox_refs, 0, sizeof(p3_mbox_refs)); // [P3必要配套修改] 每个 PCB 的引用计数初始为空。
} // [P3必要配套修改] 与本块的流程和接口配套。

int do_mbox_open(char *name) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (!name || strlen(name) >= sizeof(p3_mboxes[0].name)) return -1; // [P3必要配套修改] 名称包含 NUL 后必须放得下。
    int idx = 0; // [P3必要配套修改] 先按名称查现有对象。
    while (idx < MBOX_NUM && (!p3_mboxes[idx].used || strcmp(name, p3_mboxes[idx].name))) ++idx; // [P3必要配套修改] 同名返回同槽。
    if (idx == MBOX_NUM) { // [P3必要配套修改] 尚不存在才新建。
        for (idx = 0; idx < MBOX_NUM && p3_mboxes[idx].used; ++idx) {} // [P3必要配套修改] 找空槽。
        if (idx == MBOX_NUM) return -1; // [P3必要配套修改] 表满时不能覆盖其他信箱。
        mailbox_t *box = &p3_mboxes[idx]; // [P3必要配套修改] 只初始化新分配槽。
        memset(box, 0, sizeof(*box)); // [P3必要配套修改] 清除旧缓冲、计数和名称。
        strcpy(box->name, name); // [P3必要配套修改] 保存用于后续 open 的名字。
        spin_lock_init(&box->mutex.lock); // [P3必要配套修改] 信箱自己的睡眠互斥锁初始空闲。
        list_init(&box->mutex.block_queue); // [P3必要配套修改] 没有锁等待者。
        list_init(&box->not_full.wait_queue); // [P3必要配套修改] 没有等待空闲空间的发送者。
        list_init(&box->not_empty.wait_queue); // [P3必要配套修改] 没有等待数据的接收者。
        box->used = 1; // [P3必要配套修改] 完整初始化后发布。
    } // [P3必要配套修改] 与本块的流程和接口配套。
    ++p3_mboxes[idx].references; // [P3必要配套修改] open 一次增加一次总引用。
    ++p3_mbox_refs[current_running - pcb][idx]; // [P3必要配套修改] 记录引用属于哪个进程，支持退出清理。
    return idx; // [P3必要配套修改] 信箱句柄供 send/recv/close 使用。
} // [P3必要配套修改] 与本块的流程和接口配套。

void do_mbox_close(int idx) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (idx < 0 || idx >= MBOX_NUM || !p3_mboxes[idx].used) return; // [P3必要配套修改] 必须为现存对象。
    int slot = current_running - pcb; // [P3必要配套修改] 当前用户进程对应的固定 PCB 槽。
    if (!p3_mbox_refs[slot][idx]) return; // [P3必要配套修改] 不能关闭其他进程的引用。
    --p3_mbox_refs[slot][idx]; // [P3必要配套修改] 释放本进程的一次 open。
    if (--p3_mboxes[idx].references == 0) p3_mboxes[idx].used = 0; // [P3必要配套修改] 最后一个引用离开才允许复用信箱槽。
} // [P3必要配套修改] 与本块的流程和接口配套。

static int p3_mbox_transfer(int idx, void *msg, int length, int send) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (idx < 0 || idx >= MBOX_NUM || !p3_mboxes[idx].used || length < 0 || length > MAX_MBOX_LENGTH) return -1; // [P3必要配套修改] 一次请求必须能装入完整缓冲。
    if (!p3_mbox_refs[current_running - pcb][idx]) return -1; // [P3必要配套修改] send/recv 只能用于当前进程已 open 的信箱。
    mailbox_t *box = &p3_mboxes[idx]; // [P3必要配套修改] 取得同名共享对象。
    unsigned char *bytes = msg; // [P3必要配套修改] 信箱传的是字节，不解析测试程序的私有消息格式。
    int blocked = 0; // [P3必要配套修改] 任务书测试要求返回阻塞次数，不是复制字节数。
    p3_mutex_acquire(&box->mutex); // [P3必要配套修改] 对 ring 指针、count、整段复制进行互斥保护。
    while (send ? MAX_MBOX_LENGTH - box->count < length : box->count < length) { // [P3必要配套修改] 必须满足整个请求；醒来后竞争会改变条件。
        ++blocked; // [P3必要配套修改] 记录一次睡眠等待。
        p3_condition_wait(send ? &box->not_full : &box->not_empty, &box->mutex); // [P3必要配套修改] 原子释放锁、等待、重新加锁。
    } // [P3必要配套修改] 与本块的流程和接口配套。
    for (int i = 0; i < length; ++i) { // [P3必要配套修改] 同一请求的字节一次完成，不与另一发送者交错。
        if (send) { // [P3必要配套修改] 向环形缓冲尾部写入。
            box->buffer[box->tail] = bytes[i]; // [P3必要配套修改] 写一个字节。
            box->tail = (box->tail + 1) % MAX_MBOX_LENGTH; // [P3必要配套修改] 末端回绕到 0。
        } else { // [P3必要配套修改] 从环形缓冲头部取出。
            bytes[i] = box->buffer[box->head]; // [P3必要配套修改] 读一个字节。
            box->head = (box->head + 1) % MAX_MBOX_LENGTH; // [P3必要配套修改] 末端回绕到 0。
        } // [P3必要配套修改] 与本块的流程和接口配套。
    } // [P3必要配套修改] 与本块的流程和接口配套。
    box->count += send ? length : -length; // [P3必要配套修改] 复制完成后统一提交已有字节数。
    p3_condition_broadcast(send ? &box->not_empty : &box->not_full); // [P3必要配套修改] 各请求长度不同，广播后让各自 while 重检。
    p3_mutex_release(&box->mutex); // [P3必要配套修改] 释放或交接信箱锁。
    return blocked; // [P3必要配套修改] 返回实际发生的阻塞次数。
} // [P3必要配套修改] 与本块的流程和接口配套。

int do_mbox_send(int idx, void *msg, int length) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    return p3_mbox_transfer(idx, msg, length, 1); // [P3必要配套修改] 复用整段发送路径。
} // [P3必要配套修改] 与本块的流程和接口配套。

int do_mbox_recv(int idx, void *msg, int length) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    return p3_mbox_transfer(idx, msg, length, 0); // [P3必要配套修改] 复用整段接收路径。
} // [P3必要配套修改] 与本块的流程和接口配套。

void p3_cleanup_locks(pid_t pid) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    for (int i = 0; i < LOCK_NUM; ++i) if (mlocks[i].owner == pid) p3_mutex_release(&mlocks[i]); // [P3必要配套修改] 退出者持有的用户锁逐个 FIFO 交接。
    int slot = 0; // [P3必要配套修改] 找到要清理的 PCB 槽，而不是误用调用 kill 的进程槽。
    while (slot < NUM_MAX_TASK && pcb[slot].pid != pid) ++slot; // [P3必要配套修改] PID 递增，与下标不相同。
    if (slot == NUM_MAX_TASK) return; // [P3必要配套修改] 只清理真实用户 PCB。
    for (int i = 0; i < MBOX_NUM; ++i) { // [P3必要配套修改] 处理每个信箱的锁持有权与引用。
        if (!p3_mboxes[i].used) continue; // [P3必要配套修改] 空对象不访问其未初始化队列。
        if (p3_mboxes[i].mutex.owner == pid) p3_mutex_release(&p3_mboxes[i].mutex); // [P3必要配套修改] 被杀进程可能在条件醒后持有信箱锁。
        p3_mboxes[i].references -= p3_mbox_refs[slot][i]; // [P3必要配套修改] 释放这个进程的全部 open 引用。
        p3_mbox_refs[slot][i] = 0; // [P3必要配套修改] 下个复用此 PCB 槽的进程从零开始。
        if (!p3_mboxes[i].references) p3_mboxes[i].used = 0; // [P3必要配套修改] 没有任何使用者后再回收命名对象。
    } // [P3必要配套修改] 与本块的流程和接口配套。
} // [P3必要配套修改] 与本块的流程和接口配套。
// [P3必要配套修改结束]
