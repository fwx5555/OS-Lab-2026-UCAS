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
    if (mlock_idx >= 0 && mlock_idx < LOCK_NUM && mlocks[mlock_idx].owner == current_running->pid) p3_mutex_release(&mlocks[mlock_idx]); 
    //   持有者才释放。

}


//p3
#include <os/string.h>

static barrier_t p3_barriers[BARRIER_NUM];
static condition_t p3_conditions[CONDITION_NUM];
static mailbox_t p3_mboxes[MBOX_NUM];//存放
static int p3_mbox_refs[NUM_MAX_TASK][MBOX_NUM];
    //哪个 PCB 槽对应的进程，打开了哪个信箱多少次

void p3_mutex_acquire(mutex_lock_t *lock)
{
    if (spin_lock_try_acquire(&lock->lock)) {
        //取出互斥锁结构体内保存锁状态的成员的地址给函数，尝试取锁
        lock->owner = current_running->pid;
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
        lock->owner = next->pid;//锁交给等待队列队首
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

    if (mlocks[mutex_idx].owner != current_running->pid)
        return;//检查当前进程是不是锁的持有者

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
//例p3_mbox_refs[2][3] = 1;
//PCB 槽 2 对应的进程，对信箱槽 3 有 1 次尚未关闭的 open。
}

int do_mbox_open(char *name)//打开或创建一个信箱
{
    if (!name || strlen(name) >= sizeof(p3_mboxes[0].name))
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
    ++p3_mbox_refs[current_running - pcb][idx];//当前进程对这个信箱的打开引用数加 1。

    return idx;
}

void do_mbox_close(int idx)//关闭一个信箱
{
    if (idx < 0 || idx >= MBOX_NUM || !p3_mboxes[idx].used)
        return;

    int slot = current_running - pcb;
    //找当前进程的 PCB 槽号

    if (!p3_mbox_refs[slot][idx])
        return;

    --p3_mbox_refs[slot][idx];

    if (--p3_mboxes[idx].references == 0)
        p3_mboxes[idx].used = 0;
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

    if (!p3_mbox_refs[current_running - pcb][idx])
        return -1;//检查当前进程是否打开过信箱

    mailbox_t *box = &p3_mboxes[idx];
    unsigned char *bytes = msg;
    int blocked = 0;//记录这次操作因为条件不满足而阻塞等待了多少次。

    p3_mutex_acquire(&box->mutex);

    while (send ? MAX_MBOX_LENGTH - box->count < length//总容量-已存字节数
                : box->count < length) {//已有的数据是否少于需要读取的字节数
        ++blocked;

        p3_condition_wait(send ? &box->not_full : &box->not_empty,
                          &box->mutex);
    }

    for (int i = 0; i < length; ++i) {
        if (send) {
            box->buffer[box->tail] = bytes[i];
            //把用户数据的第 i 个字节写到信箱缓冲区的 tail 位置
            box->tail = (box->tail + 1) % MAX_MBOX_LENGTH;
            //让写入位置向后移动一格。% 用来让位置走到末尾后回到开头
        } else {
            bytes[i] = box->buffer[box->head];
            //从信箱的 head 位置取出一个字节，放入用户提供的缓冲区。
            box->head = (box->head + 1) % MAX_MBOX_LENGTH;
        }
    }

    box->count += send ? length : -length;

    p3_condition_broadcast(send ? &box->not_empty : &box->not_full);
    p3_mutex_release(&box->mutex);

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




//进程退出或被杀时清理
void p3_cleanup_locks(pid_t pid)
{
    for (int i = 0; i < LOCK_NUM; ++i)
        if (mlocks[i].owner == pid)
            p3_mutex_release(&mlocks[i]);
    //释放它持有的普通互斥锁

    int slot = 0;//从 PCB 数组第 0 个槽开始找
//根据 PID 找对应的 PCB 槽
    while (slot < NUM_MAX_TASK && pcb[slot].pid != pid)
        ++slot;

    if (slot == NUM_MAX_TASK)
        return;

        //依次处理信箱表中的每一个槽。
    for (int i = 0; i < MBOX_NUM; ++i) {
        if (!p3_mboxes[i].used)
            continue;
//跳过未使用的
        if (p3_mboxes[i].mutex.owner == pid)
            p3_mutex_release(&p3_mboxes[i].mutex);
        //如果被清理进程持有信箱锁，就释放

        p3_mboxes[i].references -= p3_mbox_refs[slot][i];
        p3_mbox_refs[slot][i] = 0;//引用记录

        if (!p3_mboxes[i].references)
            p3_mboxes[i].used = 0;//总引用数变成 0，就把它标记为未使用
    }
}