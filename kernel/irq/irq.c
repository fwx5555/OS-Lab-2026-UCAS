#include <os/irq.h>
#include <os/time.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/kernel.h>
#include <printk.h>
#include <assert.h>
#include <screen.h>

handler_t irq_table[IRQC_COUNT];
handler_t exc_table[EXCC_COUNT];

void interrupt_helper(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    // TODO: [p2-task3] & [p2-task4] interrupt handler.
    // call corresponding handler by the value of `scause`

//根据原因分发
    uint64_t code = scause & ~(1UL << 63); //去掉最高位，得到原因编号 code
    //1 是中断，0 是同步异常
    if (scause >> 63) { 
        if (code < IRQC_COUNT) irq_table[code](regs, stval, scause);//中断查 irq_table 
        else handle_other(regs, stval, scause); 
    } else { // 同步异常走 exception 表，例如 U 态 ecall=8。
        if (code < EXCC_COUNT) exc_table[code](regs, stval, scause); // 把本任务 trap 帧传给对应服务。
        else handle_other(regs, stval, scause); 
    } //先检查编号范围，超出范围交给默认诊断函数，避免越界




}

void handle_irq_timer(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    // TODO: [p2-task4] clock interrupt handler.
    // Note: use bios_set_timer to reset the timer and remember to reschedule

//处理定时中断

    bios_set_timer(get_ticks() + time_base / 100); //设置下一次定时：当前 tick 加约 10ms 的间隔，得到新的绝对截止值
    screen_reflush(); //屏幕刷新
    do_scheduler(); //检查睡眠到期任务，并按 RR 选择下一个任务




}

void init_exception()
{
    /* TODO: [p2-task3] initialize exc_table */
    /* NOTE: handle_syscall, handle_other, etc.*/



    for (int i = 0; i < EXCC_COUNT; ++i) { // 先给每个同步异常安装框架默认诊断。
        exc_table[i] = handle_other; 
    } // 异常表初始化。
    exc_table[EXCC_SYSCALL] = handle_syscall; // 例irq.h 定义 U 态 ecall 原因号 8。



    /* TODO: [p2-task4] initialize irq_table */
    /* NOTE: handle_int, handle_other, etc.*/



    for (int i = 0; i < IRQC_COUNT; ++i) { // 初始化整个中断表。
        irq_table[i] = handle_other; 
    } // 中断初始化。
    irq_table[IRQC_S_TIMER] = handle_irq_timer; // 例irq.h 定义 S 定时中断原因号 5。



    /* TODO: [p2-task3] set up the entrypoint of exceptions */

    setup_exception(); //调用trap.S：写入 stvec、初始化 sscratch、启用定时中断源。



}

void handle_other(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    char* reg_name[] = {
        "zero "," ra  "," sp  "," gp  "," tp  ",
        " t0  "," t1  "," t2  ","s0/fp"," s1  ",
        " a0  "," a1  "," a2  "," a3  "," a4  ",
        " a5  "," a6  "," a7  "," s2  "," s3  ",
        " s4  "," s5  "," s6  "," s7  "," s8  ",
        " s9  "," s10 "," s11 "," t3  "," t4  ",
        " t5  "," t6  "
    };
    for (int i = 0; i < 32; i += 3) {
        for (int j = 0; j < 3 && i + j < 32; ++j) {
            printk("%s : %016lx ",reg_name[i+j], regs->regs[i+j]);
        }
        printk("\n\r");
    }
    printk("sstatus: 0x%lx sbadaddr: 0x%lx scause: %lu\n\r",
           regs->sstatus, regs->sbadaddr, regs->scause);
    printk("sepc: 0x%lx\n\r", regs->sepc);
    printk("tval: 0x%lx cause: 0x%lx\n", stval, scause);
    assert(0);
}