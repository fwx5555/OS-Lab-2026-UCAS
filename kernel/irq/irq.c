#include <os/irq.h>
#include <os/time.h>
#include <os/sched.h>
#include <os/string.h>
#include <os/kernel.h>
#include <printk.h>
#include <assert.h>
#include <screen.h>
/* p5 begin: S 态外部中断通过 PLIC 转到网卡 */
// 引入外部中断接口。
// PLIC 提供设备编号与应答，net 提供网卡原因分发和时钟补查。
#include <plic.h>
#include <os/net.h>
/* p5 end */
/* p4 begin: 缺页异常处理需要页表和特权状态 */
#include <os/mm.h>
#include <csr.h>
/* p4 end */

handler_t irq_table[IRQC_COUNT];
handler_t exc_table[EXCC_COUNT];

void interrupt_helper(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    // TODO: [p2-task3] & [p2-task4] interrupt handler.
    // call corresponding handler by the value of `scause`



    if (scause == ((1UL << 63) | IRQC_S_SOFT)) { //这次进入内核的原因，是不是 S 态软件中断
        asm volatile("csrc sip, %0" :: "r"(2UL) : "memory"); //   清除软件中断待处理标记,避免反复进入同一软件中断。
        return; 
    } //   与本块的流程和接口配套。






    uint64_t code = scause & ~(1UL << 63); // RV64 scause 第 63 位是中断标志，其余位是原因号。
    if (scause >> 63) { // 最高位为 1 时走 IRQ 表。
        if (code < IRQC_COUNT) irq_table[code](regs, stval, scause); // 使用 irq.h 的表长和原因号。
        else handle_other(regs, stval, scause); // 未支持的原因交给框架诊断，不越界访问表。
    } else { // 同步异常走 exception 表，例如 U 态 ecall=8。
        if (code < EXCC_COUNT) exc_table[code](regs, stval, scause); // 把本任务 trap 帧传给对应服务。
        else handle_other(regs, stval, scause); // 框架打印未处理异常现场。
    } // 处理完成沿 entry.S 的预置 ra 恢复现场。




}

void handle_irq_timer(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    // TODO: [p2-task4] clock interrupt handler.
    // Note: use bios_set_timer to reset the timer and remember to reschedule



    bios_set_timer(get_ticks() + time_base / 100); // BIOS 接收绝对 tick 截止值；频率/100 是约 10ms，先重设再调度。
    /* p5 begin: 单包或尾部少量帧未达到半环中断阈值时的补充检查 */
    // 时钟补查的调用点。
    // 这个调用属于定时器中断路径，只在网络层判断确有帧可读时才唤醒等待者。
    net_poll_rx_waiters();
    /* p5 end */
    screen_reflush(); // 把各 PCB 的屏幕写入汇总刷新，屏幕框架本身保持不变。
    do_scheduler(); // 唤醒到期睡眠任务，再执行 RR；没有主动 yield 也能换任务。




}

/* p4 begin: 用户态取指、读和写缺页统一处理，成功后重试原指令 */
static void handle_page_fault(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    // SPP 表明异常前在 S 态时，交给通用内核异常诊断。
    if (regs->sstatus & SR_SPP) {
        handle_other(regs, stval, scause);
        return;
    }
    // 取指要求 X，写入要求 W，其余的读缺页要求 R。
    unsigned permission = scause == EXCC_INST_PAGE_FAULT ? _PAGE_EXEC :
                          scause == EXCC_STORE_PAGE_FAULT ? _PAGE_WRITE : _PAGE_READ;
    // 用当前进程根表处理 stval 中的故障地址，成功后保留 sepc 重试。
    if (p4_resolve_page_fault(current_running->pgdir, stval, permission) == 0)
        return;

    // 无法修复时记录 PID、地址和原因，结束发生故障的进程。
    printk("[p4] user page fault: pid=%d va=0x%lx cause=%lu\n",
           current_running->pid, stval, scause);
    do_exit();
}
/* p4 end */

void handle_irq_ext(regs_context_t *regs, uint64_t stval, uint64_t scause)
{
    /* p5 begin: 先 claim 取得外设 ID，处理原因后归还同一个 ID */
    // 认领、分发、完成。
    // 外部中断源编号由 PLIC 给出。
    // 处理设备原因后，将同一个编号写回完成寄存器。
    uint32_t source = plic_claim();
    if (!source)
        return;
    if (source == plic_e1000_irq)
        net_handle_irq();
    plic_complete(source);
    /* p5 end */
}

void init_exception()
{
    /* TODO: [p2-task3] initialize exc_table */
    /* NOTE: handle_syscall, handle_other, etc.*/



    for (int i = 0; i < EXCC_COUNT; ++i) { // 先给每个同步异常安装框架默认诊断。
        exc_table[i] = handle_other; // 没有空函数指针。
    } // 完成异常表默认初始化。
    exc_table[EXCC_SYSCALL] = handle_syscall; // irq.h 定义 U 态 ecall 原因号 8。
    /* p4 begin: 挂接三种 RISC-V 缺页原因 */
    // 三种硬件缺页异常都交给同一个处理入口。
    exc_table[EXCC_INST_PAGE_FAULT] = handle_page_fault;
    exc_table[EXCC_LOAD_PAGE_FAULT] = handle_page_fault;
    exc_table[EXCC_STORE_PAGE_FAULT] = handle_page_fault;
    /* p4 end */





    /* TODO: [p2-task4] initialize irq_table */
    /* NOTE: handle_int, handle_other, etc.*/



    for (int i = 0; i < IRQC_COUNT; ++i) { // 初始化整个中断表。
        irq_table[i] = handle_other; // 未实现中断保留框架诊断。
    } // 结束默认中断初始化。
    irq_table[IRQC_S_TIMER] = handle_irq_timer; // irq.h 定义 S 定时中断原因号 5。
    /* p5 begin: scause 的 S 态外部中断进入 PLIC 分发 */
    // 登记 S 态外部中断。
    // 异常分发表用 scause 的中断类型索引找到这个处理函数。
    irq_table[IRQC_S_EXT] = handle_irq_ext;
    /* p5 end */





    /* TODO: [p2-task3] set up the entrypoint of exceptions */



    setup_exception(); // 安装 Direct stvec；全局 SIE 在 main 最后开放。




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
