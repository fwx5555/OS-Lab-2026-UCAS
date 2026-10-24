#include <atomic.h>
#include <os/sched.h>
#include <os/smp.h>
#include <os/lock.h>
#include <os/kernel.h>

void smp_init()
{
    /* TODO: P3-TASK3 multicore*/



    if (get_current_cpu_id() == 0) { // [P3修改] 只有主核做过 main 中的全局初始化。
        p3_online[0] = 1; // [P3修改] 标记 CPU0 已就绪。
        bios_putstr("[P3] CPU0 online, global initialization ready.\n"); // [P3修改] 在唤醒从核前输出主核编号，便于验收观察。
        asm volatile("fence rw, rw" ::: "memory"); // [P3修改] 保证 PCB/锁/表初始化先于发布标记与 IPI 可见。
        p3_boot_ready = 1; // [P3修改] 从核被唤醒后才能继续。
        wakeup_other_hart(); // [P3修改] 使用框架 BIOS IPI 接口通知从核。
    } else { // [P3修改] 从核已由main开头分流到此，只做本核设置，不再次初始化共享表或队列。
        while (!p3_boot_ready) asm volatile("nop" ::: "memory"); // [P3修改] 等待主核发布完成。
        asm volatile("fence rw, rw" ::: "memory"); // [P3修改] 读取主核已经完成的共享初始化。
        p3_secondary_main(); // [P3修改] 独立 idle、异常 CSR 和 timer，然后开始等待调度。
    } // [P3修改] 与本块的流程和接口配套。




}

void wakeup_other_hart()
{
    /* TODO: P3-TASK3 multicore*/



    unsigned long mask = 1UL << 1; // [P3修改] bit1 选择 hart1；不是向自己重复发送。
    send_ipi(&mask); // [P3修改] common.h/common.c 提供的 BIOS_SEND_IPI 封装。




}

void lock_kernel()
{
    /* TODO: P3-TASK3 multicore*/



    extern spin_lock_t p3_big_lock; // [P3修改] 全局锁定义在获准追加的调度配套区，BSS 初值为 UNLOCKED。
    spin_lock_acquire(&p3_big_lock); // [P3修改] trap 已关闭本核 SIE，等待时不会被本核再次抢入造成自锁。




}

void unlock_kernel()
{
    /* TODO: P3-TASK3 multicore*/



    extern spin_lock_t p3_big_lock; // [P3修改] 所有核使用同一锁对象。
    spin_lock_release(&p3_big_lock); // [P3修改] 上一任务的 switch 帧保存完成后，返回路径才释放。




}
