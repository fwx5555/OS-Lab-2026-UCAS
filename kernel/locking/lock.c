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
        mlocks[i].owner = 0; //   启动时无持有者；重复 init(key) 不会清掉别人的持锁状态。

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



    extern void p3_mutex_acquire(mutex_lock_t *lock); //   复用同一睡眠锁协议，信箱也可嵌入该结构。
    if (mlock_idx >= 0 && mlock_idx < LOCK_NUM) p3_mutex_acquire(&mlocks[mlock_idx]); //   索引来自 init 返回值。




}

void do_mutex_lock_release(int mlock_idx)
{
    /* TODO: [p2-task2] release mutex lock */



    extern void p3_mutex_release(mutex_lock_t *lock); //   释放或 FIFO 交接，不允许无持有权解锁。
    /* p4 begin: 只有持锁的线程才能释放 */
    // 槽号有效且调用线程正是 owner 时，才执行释放。
    if (mlock_idx >= 0 && mlock_idx < LOCK_NUM &&
        mlocks[mlock_idx].owner == current_running->tid)
        p3_mutex_release(&mlocks[mlock_idx]);
    /* p4 end */

}


//p3
#include <os/string.h>
/* p4 begin: 信箱系统调用使用页表跨地址空间拷贝 */
#include <os/mm.h>
/* p4 end */

static barrier_t p3_barriers[BARRIER_NUM];
static condition_t p3_conditions[CONDITION_NUM];
static mailbox_t p3_mboxes[MBOX_NUM];//存放
/* p4 begin: 同一进程的线程共享信箱打开次数 */
static int p3_mbox_refs[NUM_MAX_TASK][MBOX_NUM]; // 按进程槽与信箱槽索引。
// 每个 PCB 单独记进行中的收发，真实下标加一以留出 0 表示空。
static int p4_mbox_in_flight[NUM_MAX_TASK]; // PCB 槽中的临时引用，以信箱下标 + 1 编码。

static void p4_drop_mbox_reference(int idx)
{
    // 扣掉一个引用，最后一个引用消失时就能重用信箱槽。
    if (--p3_mboxes[idx].references == 0)
        p3_mboxes[idx].used = 0;
}

static void p4_finish_mbox_transfer(int task_slot)
{
    // 减一还原信箱下标，线程没有未完成的收发时结果为 -1。
    int idx = p4_mbox_in_flight[task_slot] - 1;
    if (idx >= 0) {
        // 先清除 PCB 上的标记，再放下这次收发的临时引用。
        p4_mbox_in_flight[task_slot] = 0;
        p4_drop_mbox_reference(idx);
    }
}
/* p4 end */

void p3_mutex_acquire(mutex_lock_t *lock)
{
    if (spin_lock_try_acquire(&lock->lock)) {
        //取出互斥锁结构体内保存锁状态的成员的地址给函数，尝试取锁
        /* p4 begin: 记录真正获得这把锁的线程 */
        // 用 TID 记录锁归谁，同一个进程的多个线程也要分别竞争。
        lock->owner = current_running->tid;
        /* p4 end */
    } else {
        do_block(&current_running->list, &lock->block_queue);
        //当前进程放入这把锁的等待队列
    }
}

void p3_mutex_release(mutex_lock_t *lock)
{
    if (list_empty(&lock->block_queue)) {//锁的等待队列是空
        lock->owner = 0;
        spin_lock_release(&lock->lock);//清除持有者记录。把锁状态改为空闲。
    } else {
        pcb_t *next = list_entry(lock->block_queue.next, pcb_t, list);
        /* p4 begin: FIFO 直接交给队首的线程 */
        // 把 owner 直接改成队首线程的 TID，唤醒后它就拥有锁。
        lock->owner = next->tid;
        /* p4 end */
        do_unblock(&next->list);//唤醒这个进程
    }
}

void init_barriers(void)//准备屏障表
{
    memset(p3_barriers, 0, sizeof(p3_barriers));//清零

    for (int i = 0; i < BARRIER_NUM; ++i)
        list_init(&p3_barriers[i].wait_queue);
    //因为等待队列使用自环链表，需要初始化
}

int do_barrier_init(int key, int goal)//找到或者创建
{
    if (goal <= 0)
        return -1;

    for (int i = 0; i < BARRIER_NUM; ++i)
        if (p3_barriers[i].used && p3_barriers[i].key == key)
            return i;//第 i 个槽正在被使用,保存的 key 和传入的 key 相同

    for (int i = 0; i < BARRIER_NUM; ++i) {
        if (p3_barriers[i].used)
            continue;//找未使用的槽

        p3_barriers[i].used = 1;
        p3_barriers[i].key = key;
        p3_barriers[i].goal = goal;
        p3_barriers[i].arrived = 0;
        p3_barriers[i].round = 0;//第几轮
        list_init(&p3_barriers[i].wait_queue);//初始化这个屏障自己的等待队列

        return i;
    }

    return -1;
}

void do_barrier_wait(int idx)//到达屏障,idx 是前面 do_barrier_init 返回的屏障槽号
{
    if (idx < 0 || idx >= BARRIER_NUM || !p3_barriers[idx].used)
        return;

    barrier_t *bar = &p3_barriers[idx];

    if (++bar->arrived == bar->goal) {
        bar->arrived = 0;
        ++bar->round;

        while (!list_empty(&bar->wait_queue))
            do_unblock(bar->wait_queue.next);
        //只要等待队列不为空，就不断取队首进程并唤醒它。
    } else {
        do_block(&current_running->list, &bar->wait_queue);
        //加入等待队列，阻塞该进程
    }
}

void do_barrier_destroy(int idx)
{
    if (idx < 0 || idx >= BARRIER_NUM || !p3_barriers[idx].used)
        return;

    while (!list_empty(&p3_barriers[idx].wait_queue))
        do_unblock(p3_barriers[idx].wait_queue.next);
    //如果销毁时还有进程在等待，这份代码会先把它们逐个唤醒

    p3_barriers[idx].used = 0;
    p3_barriers[idx].arrived = 0;
}

void init_conditions(void)
{
    memset(p3_conditions, 0, sizeof(p3_conditions));
    //一排条件变量槽used：这个槽是否在使用key：用于查找这个条件变量wait_queue：等待这个条件的进程队列

    for (int i = 0; i < CONDITION_NUM; ++i)
        list_init(&p3_conditions[i].wait_queue);//初始化为空列表
}

int do_condition_init(int key)
{
    for (int i = 0; i < CONDITION_NUM; ++i)
        if (p3_conditions[i].used && p3_conditions[i].key == key)
            return i;

    for (int i = 0; i < CONDITION_NUM; ++i) {
        if (p3_conditions[i].used)
            continue;

        p3_conditions[i].used = 1;
        p3_conditions[i].key = key;
        list_init(&p3_conditions[i].wait_queue);

        return i;
    }

    return -1;
}

static void p3_condition_wait(condition_t *cond, mutex_lock_t *mutex)
{//当前要等待的条件变量，与这个条件配合使用的互斥锁
    p3_mutex_release(mutex);
    do_block(&current_running->list, &cond->wait_queue);
    //加入条件变量等待队列并阻塞
    p3_mutex_acquire(mutex);//被唤醒后重新取得互斥锁
}

static void p3_condition_broadcast(condition_t *cond)
{
    while (!list_empty(&cond->wait_queue))
        do_unblock(cond->wait_queue.next);
}//唤醒所有等待者

void do_condition_wait(int cond_idx, int mutex_idx)
{//条件变量在 p3_conditions 数组中的下标,互斥锁在 mlocks 数组中的下标
    if (cond_idx < 0 || cond_idx >= CONDITION_NUM ||
        !p3_conditions[cond_idx].used ||
        mutex_idx < 0 || mutex_idx >= LOCK_NUM)
        return;

    /* p4 begin: 条件等待先验证调用线程的持锁权 */
    // 条件等待会先释放锁，所以只有当前持锁线程能进入。
    if (mlocks[mutex_idx].owner != current_running->tid)
        return;
    /* p4 end */

    p3_condition_wait(&p3_conditions[cond_idx], &mlocks[mutex_idx]);
}

void do_condition_signal(int idx)
{
    if (idx < 0 || idx >= CONDITION_NUM || !p3_conditions[idx].used)
        return;

    if (!list_empty(&p3_conditions[idx].wait_queue))
        do_unblock(p3_conditions[idx].wait_queue.next);
}//如果等待队列不为空,唤醒队首的一个进程。

void do_condition_broadcast(int idx)
{
    if (idx >= 0 && idx < CONDITION_NUM && p3_conditions[idx].used)
        p3_condition_broadcast(&p3_conditions[idx]);
}//唤醒全部进程

void do_condition_destroy(int idx)
{
    if (idx < 0 || idx >= CONDITION_NUM || !p3_conditions[idx].used)
        return;

    p3_condition_broadcast(&p3_conditions[idx]);
    //唤醒条件变量等待队列中的进程
    p3_conditions[idx].used = 0;
}

void init_mbox(void)
{
    memset(p3_mboxes, 0, sizeof(p3_mboxes));
//信箱表里面是信箱槽name	信箱名称
//used	这个槽是否正在使用
//buffer	存放数据的缓冲区
//head	下一次从哪里读取数据
//tail	下一次往哪里写入数据
//count	当前信箱里有多少字节
//mutex	保护信箱数据的互斥锁
//not_full	等待信箱有足够空间的条件变量
//not_empty	等待信箱有足够数据的条件变量
//references	信箱总共被打开了多少次、尚未关闭
    memset(p3_mbox_refs, 0, sizeof(p3_mbox_refs));
    /* p4 begin: 清空线程正在进行的信箱操作引用 */
    memset(p4_mbox_in_flight, 0, sizeof(p4_mbox_in_flight));
    /* p4 end */
}

/* p4 begin: 读取用户的信箱名，引用归到整个进程 */
int do_mbox_open(char *user_name)//打开或创建一个信箱
{
    // 找调用者所属进程槽，并按目录字段宽度准备内核侧名字缓冲。
    int slot = p4_process_slot(current_running);
    char name[sizeof(p3_mboxes[0].name)];
    // 沿用户页表复制信箱名，找不到进程或名字无效就失败。
    if (slot < 0 || p4_read_user_string(name, sizeof(name), current_running->pgdir,
                                       (uintptr_t)user_name) < 0)
        return -1;

    int idx = 0;

    while (idx < MBOX_NUM &&
           (!p3_mboxes[idx].used || strcmp(name, p3_mboxes[idx].name)))
        ++idx;

    if (idx == MBOX_NUM) {//查到数组末尾
        for (idx = 0; idx < MBOX_NUM && p3_mboxes[idx].used; ++idx) {}

        if (idx == MBOX_NUM)
            return -1;

        mailbox_t *box = &p3_mboxes[idx];//用指针指向新信箱

        memset(box, 0, sizeof(*box));
        strcpy(box->name, name);
        spin_lock_init(&box->mutex.lock);
        list_init(&box->mutex.block_queue);
        list_init(&box->not_full.wait_queue);
        list_init(&box->not_empty.wait_queue);

        box->used = 1;
    }

    ++p3_mboxes[idx].references;//这个信箱的总打开引用数加 1
    ++p3_mbox_refs[slot][idx];//当前进程对这个信箱的打开引用数加 1。

    return idx;
}
/* p4 end */

void do_mbox_close(int idx)//关闭一个信箱
{
    if (idx < 0 || idx >= MBOX_NUM || !p3_mboxes[idx].used)
        return;

    /* p4 begin: 减少共享的进程引用 */
    // 同进程线程共享打开次数，只有这个进程打开过才允许关闭。
    int slot = p4_process_slot(current_running);
    if (slot < 0 || !p3_mbox_refs[slot][idx])
        return;
    // 同时扣掉进程的打开记录和信箱的总引用。
    --p3_mbox_refs[slot][idx];
    p4_drop_mbox_reference(idx);
    /* p4 end */
}

//idx	信箱编号
//msg	数据所在的内存地址
//length	要发送或接收的字节数
//send	1 表示发送，0 表示接收
static int p3_mbox_transfer(int idx, void *msg, int length, int send)
{
    if (idx < 0 || idx >= MBOX_NUM || !p3_mboxes[idx].used ||
        length < 0 || length > MAX_MBOX_LENGTH)
        return -1;

    /* p4 begin: 检查进程引用，发送时先读出用户字节 */
    // 收发前确认进程已经打开此信箱。
    int slot = p4_process_slot(current_running);
    if (slot < 0 || !p3_mbox_refs[slot][idx])
        return -1;
    // 记下用户页表，消息先经内核缓冲再进出环形区。
    uintptr_t pgdir = current_running->pgdir;
    unsigned char bytes[MAX_MBOX_LENGTH];
    // 发送数据先复制进内核，用户缓冲读取失败就不开始收发。
    if (send && p4_copy_from_user(bytes, pgdir, (uintptr_t)msg, length))
        return -1;
    // 临时引用挂在调用者 PCB 上，阻塞或被终止时也能追踪。
    int task_slot = current_running - pcb;
    p4_mbox_in_flight[task_slot] = idx + 1;
    ++p3_mboxes[idx].references;
    /* p4 end */

    mailbox_t *box = &p3_mboxes[idx];
    int blocked = 0;//记录这次操作因为条件不满足而阻塞等待了多少次。

    p3_mutex_acquire(&box->mutex);

    while (send ? MAX_MBOX_LENGTH - box->count < length//总容量-已存字节数
                : box->count < length) {//已有的数据是否少于需要读取的字节数
        ++blocked;

        p3_condition_wait(send ? &box->not_full : &box->not_empty,
                          &box->mutex);
    }

    /* p4 begin: 先验证接收缓冲区并完成复制，再消费信箱数据 */
    if (send) {
        // 发送逐字节推进写位置，到缓冲区末尾便绕回开头。
        for (int i = 0; i < length; ++i) {
            box->buffer[box->tail] = bytes[i];
            box->tail = (box->tail + 1) % MAX_MBOX_LENGTH;
        }
    } else {
        // 接收先预读到临时缓冲，信箱的正式读位置留到复制成功再动。
        for (int i = 0; i < length; ++i)
            bytes[i] = box->buffer[(box->head + i) % MAX_MBOX_LENGTH];
        // 用户缓冲写入失败时释放锁和临时引用，信箱里的消息仍可读。
        if (p4_copy_to_user(pgdir, (uintptr_t)msg, bytes, length)) {
            p3_mutex_release(&box->mutex);
            p4_finish_mbox_transfer(task_slot);
            return -1;
        }
        // 整段消息交付成功，读位置一次向前推进相同长度。
        box->head = (box->head + length) % MAX_MBOX_LENGTH;
    }
    /* p4 end */

    box->count += send ? length : -length;

    p3_condition_broadcast(send ? &box->not_empty : &box->not_full);
    p3_mutex_release(&box->mutex);
    /* p4 begin: 阻塞期间即使别的线程 close，信箱也活到本次操作结束 */
    p4_finish_mbox_transfer(task_slot);
    /* p4 end */

    return blocked;
}

int do_mbox_send(int idx, void *msg, int length)
{
    return p3_mbox_transfer(idx, msg, length, 1);//把 msg 指向的 length 个字节发送到 idx 号信箱。
}

int do_mbox_recv(int idx, void *msg, int length)
{
    return p3_mbox_transfer(idx, msg, length, 0);//从 idx 号信箱取出 length 个字节，写入 msg 指向的内存
}




/* p4 begin: 线程退出释放所属锁，进程最后一个线程退出时关闭信箱引用 */
void p4_cleanup_thread_locks(pcb_t *task)
{
    pid_t tid = task->tid;
    // 退出线程只交还 owner 等于本线程 TID 的普通互斥锁。
    for (int i = 0; i < LOCK_NUM; ++i)
        if (mlocks[i].owner == tid)
            p3_mutex_release(&mlocks[i]);
    // 信箱内部互斥锁也按 TID 清理，随后取消正在做的收发。
    for (int i = 0; i < MBOX_NUM; ++i)
        if (p3_mboxes[i].used && p3_mboxes[i].mutex.owner == tid)
            p3_mutex_release(&p3_mboxes[i].mutex);
    p4_finish_mbox_transfer(task - pcb);
}

void p4_cleanup_process_mboxes(int slot)
{
    // 进程结束时逐个撤掉它的信箱打开次数，其他进程的引用继续保留。
    for (int i = 0; i < MBOX_NUM; ++i) {
        if (!p3_mboxes[i].used)
            continue;
        p3_mboxes[i].references -= p3_mbox_refs[slot][i];
        p3_mbox_refs[slot][i] = 0;

        // 总引用清零时才将信箱槽标为空闲。
        if (!p3_mboxes[i].references)
            p3_mboxes[i].used = 0;
    }
}
/* p4 end */
