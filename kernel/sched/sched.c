#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/mm.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>

pcb_t pcb[NUM_MAX_TASK];
const ptr_t pid0_stack = INIT_KERNEL_STACK + PAGE_SIZE;
pcb_t pid0_pcb = {
    .pid = 0,
    .kernel_sp = (ptr_t)pid0_stack,
    .user_sp = (ptr_t)pid0_stack
};

LIST_HEAD(ready_queue);
LIST_HEAD(sleep_queue);

/* global process id */
pid_t process_id = 1;

void do_scheduler(void)
{
    // TODO: [p2-task3] Check sleep queue to wake up PCBs



    check_sleeping(); // 每次调度先把已到截止时间的睡眠任务唤醒。





    /************************************************************/
    /* Do not touch this comment. Reserved for future projects. */
    /************************************************************/

    // TODO: [p2-task1] Modify the current_running pointer.



    pcb_t *prev = current_running; //   先保留旧 PCB，switch_to 用来保存旧栈位置。
    unsigned core = (unsigned)get_current_cpu_id(); //   此次调度发生在哪个核。
    if (prev->pid != 0 && prev->status == TASK_RUNNING) { //   只把仍可运行的普通进程排回队尾。
        prev->status = TASK_READY; //   从 RUNNING 变回 READY。
        list_add_tail(&prev->list, &ready_queue); //   两核共享 FIFO 就绪队列，操作受大内核锁保护。
    } //   与本块的流程和接口配套。
    list_node_t *node = list_pop(&ready_queue); //   原子地取出一个尚未被另一个核领取的进程。
    pcb_t *next = node ? list_entry(node, pcb_t, list) : p3_this_idle(); //   队列为空选择本核 idle。
    next->status = TASK_RUNNING; //   新任务正在本核运行，不再留在 ready_queue 中。
    p3_current[core] = next; //   另一核据此判断栈是否仍被占用，不能只看 EXITED 标记。
    current_running = next; //   框架用 tp 绑定当前 PCB；汇编也会在换栈时更新它。



// TODO: [p2-task1] switch_to current_running



    if (prev != next) { // 同一个任务无需无效的自我换栈。
        switch_to(prev, next); // 保存旧任务的 callee-saved 帧，恢复新任务的帧。
    } // 旧任务以后再次被调度时，从这次 switch_to 后继续执行。





}

void do_sleep(uint32_t sleep_time)
{
    // TODO: [p2-task3] sleep(seconds)
    // NOTE: you can assume: 1 second = 1 `timebase` ticks
    // 1. block the current_running
    // 2. set the wake up time for the blocked task
    // 3. reschedule because the current_running is blocked.



    current_running->wakeup_time = get_timer() + sleep_time; // PCB 字段约定为秒，保存绝对唤醒时间。
    do_block(&current_running->list, &sleep_queue); // 加入睡眠队列，并调度其他可运行任务。




}

void do_block(list_node_t *pcb_node, list_head *queue)
{
    // TODO: [p2-task2] block the pcb task into the block queue


//暂时取消任务的运行资格，并切走。
//pcb_node：要阻塞的任务，其 PCB 内部链表节点的地址。queue：要加入的等待队列头地址。
    pcb_t *task = list_entry(pcb_node, pcb_t, list); //节点地址 − list成员偏移 = PCB起始地址
    task->status = TASK_BLOCKED; //阻塞
    list_del(pcb_node); // 节点从当前链表中摘除
    list_add_tail(pcb_node, queue); // 按到达顺序加入指定等待队列。
    do_scheduler(); // 当前任务睡眠，切换到其他任务




}

void do_unblock(list_node_t *pcb_node)
{
    // TODO: [p2-task2] unblock the `pcb` from the block queue



    pcb_t *task = list_entry(pcb_node, pcb_t, list); 
    list_del(pcb_node); // 从锁等待队列中摘除。
    task->status = TASK_READY; 
    list_add_tail(pcb_node, &ready_queue); // 加入就绪队尾


}



#include <os/loader.h>
#include <os/task.h>
#include <os/string.h>
#include <os/kernel.h>
#include <os/irq.h>
#include <os/smp.h>
#include <csr.h>

pcb_t *p3_current[2] = {0, 0};
volatile int p3_online[2] = {0, 0};
volatile int p3_boot_ready = 0;//每核当前进程pcb，是否上线

pcb_t p3_idle1;
spin_lock_t p3_big_lock = {UNLOCKED};

static char *p3_process_names[NUM_MAX_TASK]; // [P3修改] 每个PCB槽记录程序信息表中长期有效的名称地址，供ps显示。
static int p3_killed[NUM_MAX_TASK];
static int p3_loaded[TASK_MAXNUM];

static unsigned long p3_code_generation;
static unsigned long p3_code_seen[2];


//CPU 没有普通任务可以运行时，需要有自己的空闲上下文。
//当前是 CPU0：返回 pid0_pcb 的地址。当前是 CPU1：返回 p3_idle1 的地址。
pcb_t *p3_this_idle(void)
{
    return get_current_cpu_id() == 0 ? &pid0_pcb : &p3_idle1;
}

//某个 PCB 是否还被 CPU 使用
static int p3_on_cpu(pcb_t *task)
{
    return p3_current[0] == task || p3_current[1] == task;
}

//按 PID 找进程
static pcb_t *p3_find_pid(pid_t pid)
{
    for (int i = 0; i < NUM_MAX_TASK; ++i) {
        if (pcb[i].pid == pid && pcb[i].status != TASK_EXITED)
            return &pcb[i];
    }

    return 0;
}





pid_t do_exec(char *name, int argc, char *argv[])
{
    if (!name || argc < 0 || argc > 16 || (argc && !argv))
        return 0;//1. 检查参数


        //从约定的内存位置读取应用总数
    int app_count = *(volatile int *)0x50400000;
    int app = 0;

    while (app < app_count && strcmp(name, tasks[app].name) != 0)
        ++app;

    if (app == app_count)
        return 0;// 2. 按名称找到应用

    int slot = 0;

    while (slot < NUM_MAX_TASK &&
           (pcb[slot].status != TASK_EXITED || p3_on_cpu(&pcb[slot])))
        ++slot;//不是退出状态，说明它仍被有效任务使用

    if (slot == NUM_MAX_TASK)
        return 0;// 3. 找一个可用的 PCB 槽

    pcb_t *task = &pcb[slot];

    if (!task->kernel_stack_base)//这个槽还没有记录内核栈页地址
        task->kernel_stack_base = allocPage(1) /* P4: 统一页分配接口 */;

    if (!task->user_stack_base)
        task->user_stack_base = allocPage(1) /* P4: 用户 VA 映射留待 task1 cont. */;

    ptr_t user_top = task->user_stack_base + PAGE_SIZE;
    ptr_t user_sp = user_top;//4准备用户栈和内核栈


    ptr_t args[16];//临时数组，用来记录：每个参数字符串被复制到子栈后的地址
    for (int i = argc - 1; i >= 0; --i) {
        int length = strlen(argv[i]) + 1;//计算字符串需要的字节数

        if ((ptr_t)length + (argc + 1) * sizeof(ptr_t) + 32 >
            user_sp - task->user_stack_base)
            return 0;//当前字符串需要的字节数+argv 指针数组需要的空间+额外预留的 32 字节
            //与从当前 user_sp 到栈页低端还剩多少空间比较

        user_sp -= length;

        memcpy((uint8_t *)user_sp,
               (const uint8_t *)argv[i],
               length);

        args[i] = user_sp;
    }//5把参数字符串复制进子进程的栈

    user_sp = ROUNDDOWN(
        user_sp - (argc + 1) * sizeof(ptr_t),//给 argc 个参数指针，以及最后的空指针预留空间。
        16//把地址向下调整到 16 字节对齐的位置
    );

    ptr_t *child_argv = (ptr_t *)user_sp;

    for (int i = 0; i < argc; ++i)
        child_argv[i] = args[i];

    child_argv[argc] = 0;
    //6建立子进程的 argv 表

    if (!p3_loaded[app]) {
        if (!load_task_img(name))
            return 0;

        p3_loaded[app] = 1;
        ++p3_code_generation;
    }//7如果这个应用尚未加载：按名称从镜像中加载程序

    ptr_t kernel_top = task->kernel_stack_base + PAGE_SIZE;
    //内核栈页基地址加一页大小，得到内核栈页高端。

    regs_context_t *regs =
        (regs_context_t *)(kernel_top - sizeof(regs_context_t));
//从内核栈高端向低地址留出一个 regs_context_t 的位置，让 regs 指向它。
    memset(regs, 0, sizeof(*regs));

    regs->regs[2] = user_sp;
    regs->regs[10] = argc;
    regs->regs[11] = (ptr_t)child_argv;
    regs->sepc = tasks[app].entry;
    regs->sstatus = SR_SPIE;
    //准备首次运行的寄存器现场

    switchto_context_t *ctx =
        (switchto_context_t *)(
            (ptr_t)regs - sizeof(switchto_context_t)
        );//在刚才的 regs 现场下面，再留出一个 switchto_context_t 空间。

    memset(ctx, 0, sizeof(*ctx));

    extern void ret_from_exception(void);

    ctx->regs[0] = (ptr_t)ret_from_exception;
    ctx->regs[1] = (ptr_t)ctx;

    task->kernel_sp = (ptr_t)ctx;
    task->user_sp = user_sp;//准备 switch_to 需要的现场

    p3_process_names[slot] = tasks[app].name; // [P3修改] 创建新进程时更新名称；PCB槽复用后显示新程序名。
    task->pid = process_id++;
    task->status = TASK_READY;

    task->cursor_x = 0;
    task->cursor_y = 0;
    task->wakeup_time = 0;

    p3_killed[slot] = 0;

    list_init(&task->list);
    list_init(&task->wait_list);

    list_add_tail(&task->list, &ready_queue);

    return task->pid;//分配 PID，并放入就绪队列
}

static void p3_finish(pcb_t *task)
{
    list_del(&task->list);
    p3_cleanup_locks(task->pid);
    task->status = TASK_EXITED;

    while (!list_empty(&task->wait_list))
        do_unblock(task->wait_list.next);

    p3_killed[task - pcb] = 0;
}//清理它持有的锁和相关信箱引用，唤醒等待这个进程者

void do_exit(void)
{
    p3_finish(current_running);
    do_scheduler();

    for (;;)
        asm volatile("wfi");
}//进程主动退出，清理，调度其他

void p3_check_killed(void)
{
    if (current_running->pid != 0 &&
        p3_killed[current_running - pcb])
        do_exit();
}//检查当前进程是否收到终止请求

int do_kill(pid_t pid)
{
    pcb_t *task = p3_find_pid(pid);

    if (!task)
        return 0;

    if (task == current_running)
        do_exit();

    if (p3_on_cpu(task)) {
        p3_killed[task - pcb] = 1;//设置待终止标记

        while (task->pid == pid &&
               task->status != TASK_EXITED) {
            unlock_kernel();//先释放大内核锁

            for (volatile int pause = 0; pause < 64; ++pause)
                asm volatile("nop");

            lock_kernel();
        }
    } else {
        p3_finish(task);
    }

    return 1;
}//终止指定 PID

int do_waitpid(pid_t pid)
{
    pcb_t *task = p3_find_pid(pid);

    if (!task || task == current_running)
        return 0;

    do_block(&current_running->list, &task->wait_list);

    return pid;
}//等待指定进程

pid_t do_getpid(void)
{
    return current_running->pid;
}

void do_process_show(void) 
{ 
    int x = current_running->cursor_x; 
    int y = current_running->cursor_y; 
    screen_move_cursor(0, y); 
    screen_write("PID    STATUS    CORE  NAME\n"); 
    int row = y + 1; 
    int idle0_running = p3_online[0] && p3_current[0] == &pid0_pcb;
    int idle1_running = p3_online[1] && p3_current[1] == &p3_idle1;
    screen_move_cursor(0, row++);
    screen_write(idle0_running || idle1_running ? "0      RUNNING   " : "0      -         ");
    screen_write(idle0_running && idle1_running ? "0,1" : idle0_running ? "0" : idle1_running ? "1" : "-");
    screen_write("    idle");
    for (int i = 0; i < NUM_MAX_TASK; ++i) { 
        if (pcb[i].status == TASK_EXITED) continue; // 不显示空槽或已结束的进程。
        char number[16]; 
        int n = 0; 
        int pid = pcb[i].pid;
        do { number[n++] = '0' + pid % 10; pid /= 10; } while (pid); // 先从个位倒序转换PID。
        screen_move_cursor(0, row++);\
        while (n) { char ch[2] = {number[--n], 0}; screen_write(ch); } // 正序打印PID。
        screen_write(pcb[i].status == TASK_RUNNING ? "      RUNNING   " : pcb[i].status == TASK_READY ? "      READY     " : "      BLOCKED   "); 
        screen_write(p3_current[0] == &pcb[i] ? "0" : p3_current[1] == &pcb[i] ? "1" : "-"); //显示正在使用此PCB的核；等待者显示横线。
        screen_write("     "); 
        screen_write(p3_process_names[i] ? p3_process_names[i] : "?"); //印exec记录的真实程序名称。
    } 
    screen_move_cursor(x, y); //Shell随后移到表格下方的新提示符。
} 

void p3_sync_icache(void)
{
    unsigned core = (unsigned)get_current_cpu_id();

    if (p3_code_seen[core] != p3_code_generation) {
        //p3_code_generation：当前代码装载代次
    // p3_code_seen[core]：当前核已经处理到的代次
        asm volatile("fence.i" ::: "memory");//执行指令视图同步
        p3_code_seen[core] = p3_code_generation;
    }
}//同步

void p3_secondary_main(void)
{
    memset(&p3_idle1, 0, sizeof(p3_idle1));
    //清空 CPU1 的空闲 PCB

    list_init(&p3_idle1.list);
    list_init(&p3_idle1.wait_list);
    //初始化 idle 中的链表

    p3_idle1.status = TASK_RUNNING;
    current_running = &p3_idle1;
    p3_current[1] = &p3_idle1;

    setup_exception();//设置 CPU1 的异常处理入口

    bios_set_timer(get_ticks() + time_base / 100);

    p3_online[1] = 1;

    lock_kernel();
    printk("[P3] CPU1 online, private idle and timer ready.\n");
    unlock_kernel();

    enable_interrupt();

    for (;;) {
        enable_preempt();
        asm volatile("wfi");
    }//进入空闲等待循环
}//cpu1启动后初始化