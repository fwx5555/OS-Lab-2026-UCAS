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
#include <sys/syscall.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>
#include <type.h>
#include <csr.h>

extern void ret_from_exception();

// Task info array
task_info_t tasks[TASK_MAXNUM];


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
    const uintptr_t app_info_mem = 0x50400000;
    int tasknum = *(volatile int *)app_info_mem;
    task_info_t *src = (task_info_t *)(app_info_mem + 8);

    for (int i = 0; i < tasknum; ++i) {
        tasks[i] = src[i];      // 复制后不再依赖 boot 临时缓冲区
    }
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



    char *task_names[] = {"print1", "print2", "fly", "lock1", "lock2", "sleep"}; //选择任务书 1–4 的六个框架测试。
    int task_count = sizeof(task_names) / sizeof(task_names[0]); //数组总字节数 ÷ 一个数组元素的字节数 = 元素数量,48 ÷ 8 = 6
    for (int i = 0; i < task_count; ++i) { //每个应用创建独立 PCB、用户栈和内核栈。
        ptr_t entry = load_task_img(task_names[i]); //加载器按名称查找 App Info，将程序从镜像加载到内存，并返回程序入口地址
        assert(entry != 0); //入口地址不是0
        ptr_t kernel_stack = allocKernelPage(1) + PAGE_SIZE; //4096B，例0x50501000到初始栈顶0x50502000
        ptr_t user_stack = allocUserPage(1) + PAGE_SIZE; //用户程序执行 C 函数时，局部变量、返回地址等使用用户栈。
        pcb[i].pid = process_id++; //设置任务编号
        pcb[i].status = TASK_READY; // 新任务尚未运行，先排入就绪队列。
        pcb[i].cursor_x = 0; // 初始化任务自己的光标位置
        pcb[i].cursor_y = 0; 
        pcb[i].wakeup_time = 0; //新任务还没有调用 sleep，所以先设为 0
        list_init(&pcb[i].list); //取这个PCB 内部的链表节点地址，让它的前后指针指向自身。
        init_pcb_stack(kernel_stack, user_stack, entry, &pcb[i]); //提前构造一份首次运行的现场。
        list_add_tail(&pcb[i].list, &ready_queue); //放入就绪队列尾部
    } 






    /* TODO: [p2-task1] remember to initialize 'current_running' */


//初始化 pid0，idle空闲任务
    current_running = &pid0_pcb; //内核启动时，先将当前执行环境视为 pid0，后续再切换到普通任务。
    pid0_pcb.status = TASK_RUNNING; // idle不用ready等，直接running
    list_init(&pid0_pcb.list); // 初始化 pid0 的链表节点，但调度时不把它排到 ready_queue。
    //就绪队列有普通任务 → 运行普通任务,就绪队列为空     → 运行 pid0





}

static void init_syscall(void)
{
    // TODO: [p2-task3] initialize system call table.



    syscall[SYSCALL_YIELD] = (long (*)())do_scheduler; // 编号来自 asm/unistd.h；a0–a4 参数交给 do_scheduler。
    syscall[SYSCALL_CURSOR] = (long (*)())screen_move_cursor; // 编号来自 asm/unistd.h；a0–a4 参数交给 screen_move_cursor。
    syscall[SYSCALL_WRITE] = (long (*)())screen_write; // 编号来自 asm/unistd.h；a0–a4 参数交给 screen_write。
    syscall[SYSCALL_REFLUSH] = (long (*)())screen_reflush; // 编号来自 asm/unistd.h；a0–a4 参数交给 screen_reflush。
    syscall[SYSCALL_LOCK_INIT] = (long (*)())do_mutex_lock_init; // 编号来自 asm/unistd.h；a0–a4 参数交给 do_mutex_lock_init。
    syscall[SYSCALL_LOCK_ACQ] = (long (*)())do_mutex_lock_acquire; // 编号来自 asm/unistd.h；a0–a4 参数交给 do_mutex_lock_acquire。
    syscall[SYSCALL_LOCK_RELEASE] = (long (*)())do_mutex_lock_release; // 编号来自 asm/unistd.h；a0–a4 参数交给 do_mutex_lock_release。
    syscall[SYSCALL_GET_TIMEBASE] = (long (*)())get_time_base; // 编号来自 asm/unistd.h；a0–a4 参数交给 get_time_base。
    syscall[SYSCALL_GET_TICK] = (long (*)())get_ticks; // 编号来自 asm/unistd.h；a0–a4 参数交给 get_ticks。
    syscall[SYSCALL_SLEEP] = (long (*)())do_sleep; // 编号来自 asm/unistd.h；a0–a4 参数交给 do_sleep。




}
/************************************************************/

int main(void)
{
    // Init jump table provided by kernel and bios(ΦωΦ)
    init_jmptab();

    // Init task information (〃'▽'〃)
    init_task_info();

    // Init Process Control Blocks |•'-'•) ✧
    init_pcb();
    printk("> [INIT] PCB initialization succeeded.\n");

    // Read CPU frequency (｡•ᴗ-)_
    time_base = bios_read_fdt(TIMEBASE);

    // Init lock mechanism o(´^｀)o
    init_locks();
    printk("> [INIT] Lock mechanism initialization succeeded.\n");

    // Init interrupt (^_^)
    init_exception();
    printk("> [INIT] Interrupt processing initialization succeeded.\n");

    // Init system call table (0_0)
    init_syscall();
    printk("> [INIT] System call initialized successfully.\n");

    // Init screen (QAQ)
    init_screen();
    printk("> [INIT] SCREEN initialization succeeded.\n");

    // TODO: [p2-task4] Setup timer interrupt and enable all interrupt globally
    // NOTE: The function of sstatus.sie is different from sie's



    bios_set_timer(get_ticks() + time_base / 100); // 按实际 time_base 设置首次约 10ms 的绝对 tick 截止值。
    enable_interrupt(); // 所有表、栈和屏幕初始化后才开放 sstatus.SIE。




    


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