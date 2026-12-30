/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *            Copyright (C) 2018 Institute of Computing Technology, CAS
 *               Author : Han Shukai (email : hanshukai@ict.ac.cn)
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *         The kernel's entry, where most of the initialization work is done.
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * *
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy of this
 * software and associated documentation files (the "Software"), to deal in the Software
 * without restriction, including without limitation the rights to use, copy, modify,
 * merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit
 * persons to whom the Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 *
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *  * * * * * * * * * * */

#include <os/fs.h> /* p6: 文件系统调用入口 */
#include <common.h>
#include <asm.h>
#include <asm/unistd.h>
#include <os/loader.h>
#include <os/irq.h>
#include <os/sched.h>
#include <os/lock.h>
#include <os/kernel.h>
#include <os/task.h>
#include <os/string.h>
#include <os/mm.h>
#include <os/time.h>
#include <os/ioremap.h>
#include <sys/syscall.h>
#include <screen.h>
#include <e1000.h>
/* p5 begin: 初始化 PLIC 并注册网卡收发系统调用 */
// 引入初始化和收发接口。
// 这两个头文件让启动代码可以连接驱动初始化与收发系统调用。
#include <plic.h>
#include <os/net.h>
/* p5 end */
#include <printk.h>
#include <assert.h>
#include <type.h>
#include <csr.h>

extern void ret_from_exception();

// Task info array
task_info_t tasks[TASK_MAXNUM];
/* p4 begin: 缓存镜像目录头中的应用数和交换区起点 */
// 全局保存应用目录项数和交换区的起始扇区，供 loader 和缺页处理读取。
unsigned p4_task_count;
unsigned p4_swap_sector;
/* p4 end */


static void init_jmptab(void)
{
    volatile long (*(*jmptab))() = (volatile long (*(*))())KERNEL_JMPTAB_BASE;

    jmptab[CONSOLE_PUTSTR]  = (long (*)())port_write;
    jmptab[CONSOLE_PUTCHAR] = (long (*)())port_write_ch;
    jmptab[CONSOLE_GETCHAR] = (long (*)())port_read_ch;
    jmptab[SD_READ]         = (long (*)())sd_read;
    jmptab[SD_WRITE]        = (long (*)())sd_write;
    jmptab[QEMU_LOGGING]    = (long (*)())qemu_logging;
    jmptab[SET_TIMER]       = (long (*)())set_timer;
    jmptab[READ_FDT]        = (long (*)())read_fdt;
    jmptab[MOVE_CURSOR]     = (long (*)())screen_move_cursor;
    jmptab[PRINT]           = (long (*)())printk;
    jmptab[YIELD]           = (long (*)())do_scheduler;
    jmptab[MUTEX_INIT]      = (long (*)())do_mutex_lock_init;
    jmptab[MUTEX_ACQ]       = (long (*)())do_mutex_lock_acquire;
    jmptab[MUTEX_RELEASE]   = (long (*)())do_mutex_lock_release;

    // TODO: [p2-task1] (S-core) initialize system call table.



    jmptab[PRINT] = (long (*)())screen_write; // 早期 S-core 的字符串输出使用屏幕缓冲；A-core 最终改经 ecall。


}

static void init_task_info(void)
{
    // TODO: [p1-task4] Init 'tasks' array via reading app-info sector
    // NOTE: You need to get some related arguments from bootblock first
    /* p4 begin: 通过 KVA 读取目录与交换区元数据 */
    const uintptr_t app_info_mem = pa2kva(0x50400000); // P4: boot 缓冲区改用 KVA
    // 镜像目录先放两个 32 位头字段，后面接每个程序的记录。
    const uint32_t *header = (const uint32_t *)app_info_mem;
    p4_task_count = header[0];
    p4_swap_sector = header[1];
    // 先确认目录装得进任务表，跳过 8 字节头就到第一条记录。
    assert(p4_task_count <= TASK_MAXNUM);
    task_info_t *src = (task_info_t *)(app_info_mem + 8);

    // 遍历有效目录项，把元数据保存在内核的 tasks 数组。
    for (unsigned i = 0; i < p4_task_count; ++i) {
        tasks[i] = src[i];      // 复制后不再依赖 boot 临时缓冲区
    }
    /* p4 end */
}

/************************************************************/
static void init_pcb_stack(
    ptr_t kernel_stack, ptr_t user_stack, ptr_t entry_point,
    pcb_t *pcb)
{
     /* TODO: [p2-task3] initialization of registers on kernel stack
      * HINT: sp, ra, sepc, sstatus
      * NOTE: To run the task in user mode, you should set corresponding bits
      *     of sstatus(SPP, SPIE, etc.).
      */
    regs_context_t *pt_regs =
        (regs_context_t *)(kernel_stack - sizeof(regs_context_t));
        //在内核栈里留出寄存器现场

    memset(pt_regs, 0, sizeof(regs_context_t)); // 先清零
    pt_regs->regs[2] = user_stack; // 栈指针sp 的初始值为分配到的用户页高端地址。
    pt_regs->regs[4] = 0; // tp的用户初值为 0（内核里tp是保存当前任务的PCB指针的）
    pt_regs->sepc = entry_point; // 首次 sret 去 loader 返回的应用 _start
    pt_regs->sstatus = SR_SPIE; //SPP=0,SPIE=1返回到用户态，并使返回后的S态中断使能状态为开启

    /* TODO: [p2-task1] set sp to simulate just returning from switch_to
     * NOTE: you should prepare a stack, and push some values to
     * simulate a callee-saved context.
     */
    switchto_context_t *pt_switchto =
        (switchto_context_t *)((ptr_t)pt_regs - sizeof(switchto_context_t));
        //计算 switch 帧的位置
    memset(pt_switchto, 0, sizeof(switchto_context_t)); //将 switch 帧全部清零
    pt_switchto->regs[0] = (reg_t)ret_from_exception; //首次 switch_to 恢复完成 跳到 ret_from_exception
    pt_switchto->regs[1] = (reg_t)pt_switchto; //regs[1] 是框架约定的 sp 槽，保存 switch 帧自身的起始地址。
    pcb->kernel_sp = (reg_t)pt_switchto; // 第一次切换到它时，switch_to 从 PCB 取出这个地址，作为恢复现场的起点。
    pcb->user_sp = user_stack; //把用户栈位置登记到 PCB
}

static void init_pcb(void)
{
    /* TODO: [p2-task1] load needed tasks and init their corresponding PCB */
    // P4-task1 第一阶段只验证单核 VM 启动：PC/SP 均已到高地址。
    // SMP 后续必须等所有核离开低地址入口，再共同撤销该映射。
    // 早期已经切到高地址代码和栈，根表中低地址的临时入口可以撤销。
    PTE *kernel_pgdir = (PTE *)pa2kva(PGDIR_PA);
    kernel_pgdir[(0x50000000ul & VA_MASK) >> 30] = 0;
    // 清理低地址映射后同步刷新 TLB，避免旧翻译继续生效。
    local_flush_tlb_all();



    for (int i = 0; i < NUM_MAX_TASK; ++i) { //   初始空闲槽不是 READY，不能被调度运行。
        memset(&pcb[i], 0, sizeof(pcb_t)); //   首次启动清零；后续 exec 不会随意重置别的进程。
        pcb[i].status = TASK_EXITED; //   空槽/已退出槽可供 exec 在安全时复用。
        list_init(&pcb[i].list); //   独立节点自环，之后摘除也安全。
        list_init(&pcb[i].wait_list); //   每个目标进程有自己的退出等待队列。
    } //   与本块的流程和接口配套。



/* TODO: [p2-task1] remember to initialize 'current_running' */



    current_running = &pid0_pcb; //   启动内核仍是 CPU0 的 idle，先建立合法的 tp。
    pid0_pcb.status = TASK_RUNNING; //   idle 不参与普通任务的就绪队列。
    list_init(&pid0_pcb.list); //   初始化两类队列节点。
    list_init(&pid0_pcb.wait_list); //   pid0 没有用户退出等待者，但仍保持结构合法。
    p3_current[0] = &pid0_pcb; //   记录 CPU0 正在使用的 PCB，供双核回收检查。
    /* p4 begin: idle 持有内核根表，启动第一个用户进程 shell */
    // idle 保存内核根表，调度器切到 idle 时使用内核自己的地址空间。
    pid0_pcb.pgdir = (uintptr_t)kernel_pgdir;
    char *shell_args[] = {"shell"}; //   A-Core 参数包含程序名，argc=1。
    assert(do_exec("shell", 1, shell_args) == 1); //   只创建 PID1 Shell，其他程序由 exec 启动。
    /* p4 end */




}

/* p4 begin: 先用用户页表校验并拷贝输出字符串，再写虚拟屏幕 */
static long p4_write_user(const char *user_text)
{
    // 把要输出的内容暂存在内核栈，user 跟踪用户串的当前位置。
    char buffered[128];
    uintptr_t user = (uintptr_t)user_text;
    for (;;) {
        unsigned count;
        // 每轮最多读 127 字节，为内核缓冲结尾保留一个字节。
        for (count = 0; count < sizeof(buffered) - 1; ++count) {
            // 沿当前用户页表读一字节，地址读不到就返回写入错误。
            if (p4_copy_from_user(buffered + count, current_running->pgdir, user++, 1))
                return -1;
            // 读到终止符时输出最后这段，并结束系统调用。
            if (!buffered[count]) {
                screen_write(buffered);
                return 0;
            }
        }
        // 缓冲区填满就先补终止符、输出，继续从下一字节读取。
        buffered[count] = 0;
        screen_write(buffered);
    }
}
/* p4 end */

static void init_syscall(void)
{
    // TODO: [p2-task3] initialize system call table.



    syscall[SYSCALL_YIELD] = (long (*)())do_scheduler; // 编号来自 asm/unistd.h；a0–a4 参数交给 do_scheduler。
    syscall[SYSCALL_CURSOR] = (long (*)())screen_move_cursor; // 编号来自 asm/unistd.h；a0–a4 参数交给 screen_move_cursor。
    /* p4 begin: 用户指针通过页表转换，并登记线程系统调用 */
    // write 走带用户地址检查的处理函数，其余三个调用进入线程管理。
    syscall[SYSCALL_WRITE] = (long (*)())p4_write_user;
    syscall[SYSCALL_THREAD_CREATE] = (long (*)())do_thread_create;
    syscall[SYSCALL_THREAD_JOIN] = (long (*)())do_thread_join;
    syscall[SYSCALL_THREAD_EXIT] = (long (*)())do_thread_exit;
    /* p4 end */
    syscall[SYSCALL_REFLUSH] = (long (*)())screen_reflush; // 编号来自 asm/unistd.h；a0–a4 参数交给 screen_reflush。
    syscall[SYSCALL_LOCK_INIT] = (long (*)())do_mutex_lock_init; // 编号来自 asm/unistd.h；a0–a4 参数交给 do_mutex_lock_init。
    syscall[SYSCALL_LOCK_ACQ] = (long (*)())do_mutex_lock_acquire; // 编号来自 asm/unistd.h；a0–a4 参数交给 do_mutex_lock_acquire。
    syscall[SYSCALL_LOCK_RELEASE] = (long (*)())do_mutex_lock_release; // 编号来自 asm/unistd.h；a0–a4 参数交给 do_mutex_lock_release。
    syscall[SYSCALL_GET_TIMEBASE] = (long (*)())get_time_base; // 编号来自 asm/unistd.h；a0–a4 参数交给 get_time_base。
    syscall[SYSCALL_GET_TICK] = (long (*)())get_ticks; // 编号来自 asm/unistd.h；a0–a4 参数交给 get_ticks。
    syscall[SYSCALL_SLEEP] = (long (*)())do_sleep; // 编号来自 asm/unistd.h；a0–a4 参数交给 do_sleep。



    syscall[SYSCALL_EXEC] = (long (*)())do_exec; //   创建携带 argc/argv 的用户进程。
    syscall[SYSCALL_EXIT] = (long (*)())do_exit; //   当前进程退出并唤醒 waitpid。
    syscall[SYSCALL_KILL] = (long (*)())do_kill; //   请求/完成目标进程清理。
    syscall[SYSCALL_WAITPID] = (long (*)())do_waitpid; //   阻塞等待指定 PID 结束。
    syscall[SYSCALL_PS] = (long (*)())do_process_show; //   显示有效 PCB 和所在核。
    syscall[SYSCALL_GETPID] = (long (*)())do_getpid; //   返回当前 PCB 的编号。
    syscall[SYSCALL_READCH] = (long (*)())bios_getchar; //   Shell 轮询 UART；没有字符时仍返回 -1。
    syscall[SYSCALL_CLEAR] = (long (*)())screen_clear; //   保留框架已有的清屏服务编号。
    syscall[SYSCALL_BARR_INIT] = (long (*)())do_barrier_init; //   屏障创建/查找。
    syscall[SYSCALL_BARR_WAIT] = (long (*)())do_barrier_wait; //   当前轮到齐后一起继续。
    syscall[SYSCALL_BARR_DESTROY] = (long (*)())do_barrier_destroy; //   回收屏障槽。
    syscall[SYSCALL_COND_INIT] = (long (*)())do_condition_init; //   条件变量创建/查找。
    syscall[SYSCALL_COND_WAIT] = (long (*)())do_condition_wait; //   原子释放互斥锁并等待。
    syscall[SYSCALL_COND_SIGNAL] = (long (*)())do_condition_signal; //   唤醒一个条件等待者。
    syscall[SYSCALL_COND_BROADCAST] = (long (*)())do_condition_broadcast; //   唤醒全部条件等待者。
    syscall[SYSCALL_COND_DESTROY] = (long (*)())do_condition_destroy; //   回收条件变量槽。
    syscall[SYSCALL_MBOX_OPEN] = (long (*)())do_mbox_open; //   同名信箱共享并增加引用。
    syscall[SYSCALL_MBOX_CLOSE] = (long (*)())do_mbox_close; //   释放本进程的一次 open。
    syscall[SYSCALL_MBOX_SEND] = (long (*)())do_mbox_send; //   空间足够才复制完整请求。
    syscall[SYSCALL_MBOX_RECV] = (long (*)())do_mbox_recv; //   数据足够才取出完整请求。
    /* p5 begin: 用户态 ecall 63/64 进入内核的收发接口 */
    // 注册收发系统调用。
    // 内核系统调用表把用户 ecall 的编号分配给对应的 P5 实现。
    syscall[SYSCALL_NET_SEND] = (long (*)())do_net_send;
    syscall[SYSCALL_NET_RECV] = (long (*)())do_net_recv;
    /* p5 end */
    /* p6 begin: 用户 ecall 的编号在这里接到文件系统入口。 */
    syscall[SYSCALL_FS_MKFS] = (long (*)())do_fs_mkfs;
    syscall[SYSCALL_FS_CD] = (long (*)())do_fs_cd;
    syscall[SYSCALL_FS_CREATE] = (long (*)())do_fs_create;
    syscall[SYSCALL_FS_REMOVE] = (long (*)())do_fs_remove;
    syscall[SYSCALL_FS_LINK] = (long (*)())do_fs_link;
    /* 打开后的读写和定位都通过进程自己的描述符表。 */
    syscall[SYSCALL_FS_OPEN] = (long (*)())do_fs_open;
    syscall[SYSCALL_FS_CLOSE] = (long (*)())do_fs_close;
    syscall[SYSCALL_FS_READ] = (long (*)())do_fs_read;
    syscall[SYSCALL_FS_WRITE] = (long (*)())do_fs_write;
    syscall[SYSCALL_FS_STAT] = (long (*)())do_fs_stat;
    syscall[SYSCALL_FS_LS] = (long (*)())do_fs_ls;
    syscall[SYSCALL_FS_SEEK] = (long (*)())do_fs_seek;
    /* p6 end */









}
/************************************************************/

int main(void)
{



    if (get_current_cpu_id() != 0) { 
        extern void smp_init(void); //从核声明并调用 smp_init
        smp_init(); 
        return 0; //后备返回，确保从核不会落入CPU0的全局初始化流程。
    } 



    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info();

    /* p5 begin: 先映射设备，再创建 shell 根页表以共享高地址项 */
    // 读取板卡信息并先做 MMIO 映射。
    // 寄存器物理地址来自 BIOS 读取设备树。
    // 映射放在创建初始进程页表之前，让它继承已有的内核高地址项。
    time_base = bios_read_fdt(TIMEBASE);
    uint64_t eth_pa = bios_read_fdt(ETHERNET_ADDR);
    uint64_t plic_pa = bios_read_fdt(PLIC_ADDR);
    uint32_t nr_irqs = (uint32_t)bios_read_fdt(NR_IRQS);
    uintptr_t plic_addr = 0;
    /* p6 begin: 普通 QEMU 也有网卡设备树地址，不能据此直接访问寄存器。 */
#ifdef P6_FS_ONLY
    eth_pa = 0;
#endif
    /* p6 end */
    if (eth_pa && plic_pa && nr_irqs && nr_irqs < MAX_DEVICES) {
        plic_addr = (uintptr_t)ioremap(plic_pa, 0x4000 * NORMAL_PAGE_SIZE);
        if (plic_addr)
            e1000 = ioremap(eth_pa, 8 * NORMAL_PAGE_SIZE);
    }
    // init_pcb 建立 current_running 后才打印。
    init_pcb();
    printk("> [INIT] PCB initialization succeeded.\n");
    if (e1000)
        printk("> [INIT] IOremap: e1000 pa=%lx, plic pa=%lx.\n", eth_pa, plic_pa);
    /* p5 end */

    // Init lock mechanism o(´^｀)o
    init_locks();
    printk("> [INIT] Lock mechanism initialization succeeded.\n");

    // Init interrupt (^_^)
    init_exception();
    printk("> [INIT] Interrupt processing initialization succeeded.\n");

    /* p6 begin: 仅在隔离测试镜像启用，正常启动不执行格式化。 */
    #ifdef P6_STORAGE_TEST
    extern int p6_storage_test(void);
    printk("[P6 storage+map test] result=%d\n", p6_storage_test());
    #endif
    /* p6 end */
    /* p5 begin: PLIC 接好中断源后，才初始化会使能 RXDMT0 的网卡 */
    // 先接好 PLIC，再启网卡。
    // E1000 初始化会使能 RXDMT0，所以这里先准备 PLIC 的路由与中断源。
    if (e1000) {
        plic_init(plic_addr, nr_irqs);
        printk("> [INIT] PLIC initialized successfully. Ethernet IRQ=%u.\n", plic_e1000_irq);
        e1000_init();
        printk("> [INIT] E1000 device initialized successfully.\n");
    } else {
        printk("> [INIT] E1000 MMIO is not mapped.\n");
    }
    /* p5 end */

    // Init system call table (0_0)
    init_syscall();

    printk("> [INIT] System call initialized successfully.\n");

    // Init screen (QAQ)
    init_screen();
    /* p6 begin: 在启动 shell 前挂载，避免每次重启清空文件。 */
    int fs_state = p6_boot_fs();
    if (fs_state < 0) printk("[P6] mount failed, disk preserved\n");
    else printk("[P6] %s: start=1048576 blocks=131072 root=1\n",
                fs_state ? "mkfs" : "mounted");
    /* p6 end */
    printk("> [INIT] SCREEN initialization succeeded.\n");

    /*
     * Just start kernel with VM and print this string
     * in the first part of task 1 of project 4.
     * NOTE: if you use SMP, then every CPU core should call
     *  `kernel_brake()` to stop executing!
     */
    printk("> [INIT] CPU #%u has entered kernel with VM!\n",
        (unsigned int)get_current_cpu_id());
    // TODO: [p4-task1 cont.] remove the brake and continue to start user processes.
    /* p4 begin: A-Core 继续进入调度，用户页访问依照任务书设置 SUM */
    // 设置 SUM 后继续主线初始化，后续调度切进第一个用户进程。
    asm volatile("csrs sstatus, %0" :: "r"(SR_SUM) : "memory");
    /* p4 end */

    // TODO: [p2-task4] Setup timer interrupt and enable all interrupt globally
    // NOTE: The function of sstatus.sie is different from sie's



    extern void smp_init(void); //   框架提供的 P3 启动入口，在这里完成一次性初始化。
    init_barriers(); //   CPU0 初始化共享屏障表。
    init_conditions(); //   CPU0 初始化共享条件变量表。
    init_mbox(); //   CPU0 初始化有名信箱和引用表。
    smp_init(); //   发布全局就绪并唤醒 CPU1；单核运行也可使用同一内核。
    bios_set_timer(get_ticks() + time_base / 100); //   本核设置约 10ms 的绝对截止值。
    enable_interrupt(); //   全部共享状态初始化后才打开本核 SIE。



// TODO: Load tasks by either task id [p1-task3] or task name [p1-task4],
    //   and then execute them.





    // 任务书要求的例外：删除继承的 P1 输入名称后直接调用单程序循环。
    // P2 已在 init_pcb 中加载六个任务，由定时中断与 RR 调度进入 U 态，不再直接调用应用。



    // Infinite while loop, where CPU stays in a low-power state (QAQQQQQQQQQQQ)
    while (1)
    {
        // If you do non-preemptive scheduling, it's used to surrender control




        // 任务书要求的例外：抢占版本的 pid0 不主动调用调度器。





        // If you do preemptive scheduling, they're used to enable CSR_SIE and wfi




        enable_preempt(); // 任务书要求的例外：pid0 允许 sie 中断源，队列全空时仍能被 timer 唤醒。
        asm volatile("wfi"); // 任务书要求的例外：idle 等待中断，不用忙循环占 CPU。




    }

    return 0;
}
