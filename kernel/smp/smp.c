#include <atomic.h>
#include <os/sched.h>
#include <os/smp.h>
#include <os/lock.h>
#include <os/kernel.h>

void smp_init()
{
    /* TODO: P3-TASK3 multicore*/

    if (get_current_cpu_id() == 0) { 
        p3_online[0] = 1; 
        bios_putstr("[P3] CPU0 online, global initialization ready.\n");
         //   在唤醒从核前输出主核编号，便于观察。
        asm volatile("fence rw, rw" ::: "memory"); 
        //   保证 PCB/锁/表初始化先于后面的“准备完成”标记
        p3_boot_ready = 1; 
        //0：共享初始化还没有宣布完成1：共享初始化已完成，从核可以继续
        wakeup_other_hart(); 
    } else { 
        while (!p3_boot_ready) asm volatile("nop" ::: "memory");
        asm volatile("fence rw, rw" ::: "memory"); //   读取主核已经完成的共享初始化。
        p3_secondary_main(); // 进入从核自己的初始化流程
    } 




}

void wakeup_other_hart()
{
    /* TODO: P3-TASK3 multicore*/

    unsigned long mask = 1UL << 1; //mask = 0010：第 1 位为 1,选cpu1
    send_ipi(&mask); // 向 CPU1 发送核间中断


}

void lock_kernel()
{
    /* TODO: P3-TASK3 multicore*/

    extern spin_lock_t p3_big_lock; // 找到在sched.c定义好的锁
    spin_lock_acquire(&p3_big_lock); //把锁的地址传给自旋锁获取函数。如果锁空闲，当前核取得锁并继续。
//如果另一个核正在持有这把锁，当前核就在获取函数里等待，直到锁可用。

}

void unlock_kernel()
{
    /* TODO: P3-TASK3 multicore*/

    extern spin_lock_t p3_big_lock; 
    spin_lock_release(&p3_big_lock); // 释放大内核锁
}
