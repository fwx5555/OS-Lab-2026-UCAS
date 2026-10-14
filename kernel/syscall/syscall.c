#include <sys/syscall.h>

long (*syscall[NUM_SYSCALLS])();

void handle_syscall(regs_context_t *regs, uint64_t interrupt, uint64_t cause)
{
    /* TODO: [p2-task3] handle syscall exception */
    /**
     * HINT: call syscall function like syscall[fn](arg0, arg1, arg2),
     * and pay attention to the return value and sepc
     */



    uint64_t fn = regs->regs[17]; // x17 即 a7，保存的用户帧中携带系统调用编号。
    regs->sepc += 4; // ecall 固定 4 字节，返回时执行其下一条指令；必须在可能阻塞前推进。
    if (fn < NUM_SYSCALLS && syscall[fn] != 0) { // 只派发已登记且未越过表长的服务。
        regs->regs[10] = syscall[fn](regs->regs[10], regs->regs[11], regs->regs[12], regs->regs[13], regs->regs[14]); // a0-a4 传参，结果写回用户 a0。
    } else { // 未登记的服务不能当作函数地址跳转。
        regs->regs[10] = (reg_t)-1; // 给无效服务返回 -1，不破坏其他寄存器。
    } // trap 恢复会把用户 a0 和推进后的 sepc 带回 U 态。



}