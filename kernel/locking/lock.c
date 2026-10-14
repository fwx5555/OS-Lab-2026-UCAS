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

    mutex_lock_t *mlock = &mlocks[mlock_idx]; //找到指定锁槽，并用指针 mlock 指向它
    if (!spin_lock_try_acquire(&mlock->lock)) { 
        do_block(&current_running->list, &mlock->block_queue); 
        //当前任务标为BLOCKED 进入锁等待队列并调度其他任务

    }


}

void do_mutex_lock_release(int mlock_idx)
{
    /* TODO: [p2-task2] release mutex lock */


    mutex_lock_t *mlock = &mlocks[mlock_idx]; // 找到需要释放的锁。
    if (list_empty(&mlock->block_queue)) { // 没有等待者才真正置为未锁定。
        spin_lock_release(&mlock->lock); // 后续任务可直接取得锁。
    } else { // 有等待者时保留 LOCKED，防止新任务抢走交接中的锁。
        do_unblock(mlock->block_queue.next); // FIFO 唤醒队首并将锁直接交给该任务。
    }



}