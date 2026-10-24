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



    pcb_t *prev = current_running; // [P3修改] 先保留旧 PCB，switch_to 用来保存旧栈位置。
    unsigned core = (unsigned)get_current_cpu_id(); // [P3修改] 此次调度发生在哪个核。
    if (prev->pid != 0 && prev->status == TASK_RUNNING) { // [P3修改] 只把仍可运行的普通进程排回队尾。
        prev->status = TASK_READY; // [P3修改] 从 RUNNING 变回 READY。
        list_add_tail(&prev->list, &ready_queue); // [P3修改] 两核共享 FIFO 就绪队列，操作受大内核锁保护。
    } // [P3修改] 与本块的流程和接口配套。
    list_node_t *node = list_pop(&ready_queue); // [P3修改] 原子地取出一个尚未被另一个核领取的进程。
    pcb_t *next = node ? list_entry(node, pcb_t, list) : p3_this_idle(); // [P3修改] 队列为空选择本核 idle。
    next->status = TASK_RUNNING; // [P3修改] 新任务正在本核运行，不再留在 ready_queue 中。
    p3_current[core] = next; // [P3修改] 另一核据此判断栈是否仍被占用，不能只看 EXITED 标记。
    current_running = next; // [P3修改] 框架用 tp 绑定当前 PCB；汇编也会在换栈时更新它。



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



// [P3必要配套修改开始] 原框架仅在 sched.h 声明 P3 服务，此处追加实现；不移动原有 PCB 字段。
#include <os/loader.h> // [P3必要配套修改] 与本块的流程和接口配套。
#include <os/task.h> // [P3必要配套修改] 与本块的流程和接口配套。
#include <os/string.h> // [P3必要配套修改] 与本块的流程和接口配套。
#include <os/kernel.h> // [P3必要配套修改] 与本块的流程和接口配套。
#include <os/irq.h> // [P3必要配套修改] 与本块的流程和接口配套。
#include <os/smp.h> // [P3必要配套修改] 与本块的流程和接口配套。
#include <csr.h> // [P3必要配套修改] 与本块的流程和接口配套。

pcb_t *p3_current[2] = {0, 0}; // [P3必要配套修改] 每核实际正在使用的 PCB，不能让两核同时恢复同一栈。
volatile int p3_online[2] = {0, 0}; // [P3必要配套修改] ps/启动日志用于区分已启动的核。
volatile int p3_boot_ready = 0; // [P3必要配套修改] CPU0 完成全局初始化后发布。
pcb_t p3_idle1; // [P3必要配套修改] CPU1 独立 idle，不入共享就绪队列。
spin_lock_t p3_big_lock = {UNLOCKED}; // [P3必要配套修改] 大内核锁只保护内核，不串行执行用户计算。
static int p3_killed[NUM_MAX_TASK]; // [P3必要配套修改] 远端 RUNNING 进程的待退出标记，按 PCB 槽记录。
static int p3_loaded[TASK_MAXNUM]; // [P3必要配套修改] 同一 ELF 只装载一次，避免覆盖正在运行的同名程序。
static unsigned long p3_code_generation; // [P3必要配套修改] 新 ELF 写入内存时推进装载代次。
static unsigned long p3_code_seen[2]; // [P3必要配套修改] 每核记录已同步的代次，避免每次 trap 都刷新指令缓存。

pcb_t *p3_this_idle(void) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    return get_current_cpu_id() == 0 ? &pid0_pcb : &p3_idle1; // [P3必要配套修改] 两核各用自己的 idle 和栈。
} // [P3必要配套修改] 与本块的流程和接口配套。

static int p3_on_cpu(pcb_t *task) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    return p3_current[0] == task || p3_current[1] == task; // [P3必要配套修改] 即使 EXITED，尚未切走也不能重写其栈。
} // [P3必要配套修改] 与本块的流程和接口配套。

static pcb_t *p3_find_pid(pid_t pid) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    for (int i = 0; i < NUM_MAX_TASK; ++i) { // [P3必要配套修改] PID 与数组下标不同，必须按保存的 PID 查找。
        if (pcb[i].pid == pid && pcb[i].status != TASK_EXITED) return &pcb[i]; // [P3必要配套修改] 只返回仍有效进程。
    } // [P3必要配套修改] 与本块的流程和接口配套。
    return 0; // [P3必要配套修改] 查无此 PID 按任务书接口返回失败。
} // [P3必要配套修改] 与本块的流程和接口配套。

pid_t do_exec(char *name, int argc, char *argv[]) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (!name || argc < 0 || argc > 16 || (argc && !argv)) return 0; // [P3必要配套修改] 参数必须能装入一页用户栈。
    int app_count = *(volatile int *)0x50400000; // [P3必要配套修改] 继承 P1 bootblock/App Info 的任务数约定。
    int app = 0; // [P3必要配套修改] 从实际 App Info 按名称定位，而不是依赖固定编号。
    while (app < app_count && strcmp(name, tasks[app].name) != 0) ++app; // [P3必要配套修改] 查找匹配项。
    if (app == app_count) return 0; // [P3必要配套修改] 不存在的程序不能伪造入口执行。
    int slot = 0; // [P3必要配套修改] 选择不再被任一核占用的 EXITED PCB 槽。
    while (slot < NUM_MAX_TASK && (pcb[slot].status != TASK_EXITED || p3_on_cpu(&pcb[slot]))) ++slot; // [P3必要配套修改] 不复用尚在换栈中的栈。
    if (slot == NUM_MAX_TASK) return 0; // [P3必要配套修改] 没有可用 PCB，接口返回创建失败。
    pcb_t *task = &pcb[slot]; // [P3必要配套修改] 下文只初始化新进程，不影响其他进程。
    if (!task->kernel_stack_base) task->kernel_stack_base = allocKernelPage(1); // [P3必要配套修改] 每槽首次分配一页，退出后留在安全可复用池。
    if (!task->user_stack_base) task->user_stack_base = allocUserPage(1); // [P3必要配套修改] 用户栈与内核栈不同页，多实例互不覆盖局部变量。
    ptr_t user_top = task->user_stack_base + PAGE_SIZE; // [P3必要配套修改] 页基址加 PAGE_SIZE 才是向下增长的栈顶。
    ptr_t user_sp = user_top; // [P3必要配套修改] 从栈页高端向下拷贝参数字符串。
    ptr_t args[16]; // [P3必要配套修改] 内核临时保存每个子进程参数字符串的新地址。
    for (int i = argc - 1; i >= 0; --i) { // [P3必要配套修改] 从末个参数开始向低地址放置，字符串顺序由指针数组保持。
        int length = strlen(argv[i]) + 1; // [P3必要配套修改] 包含结尾的 NUL，子进程才能当 C 字符串使用。
        if ((ptr_t)length + (argc + 1) * sizeof(ptr_t) + 32 > user_sp - task->user_stack_base) return 0; // [P3必要配套修改] 字符串、指针表和对齐必须都在本页。
        user_sp -= length; // [P3必要配套修改] 留出本字符串空间。
        memcpy((uint8_t *)user_sp, (const uint8_t *)argv[i], length); // [P3必要配套修改] 深拷贝，父进程的临时 buf 随后可立即复用。
        args[i] = user_sp; // [P3必要配套修改] 记录的是子栈地址，不是父栈地址。
    } // [P3必要配套修改] 与本块的流程和接口配套。
    user_sp = ROUNDDOWN(user_sp - (argc + 1) * sizeof(ptr_t), 16); // [P3必要配套修改] RISC-V ABI 要求入 C 函数时 sp 按 16B 对齐。
    ptr_t *child_argv = (ptr_t *)user_sp; // [P3必要配套修改] argv 是一张位于子栈的指针表。
    for (int i = 0; i < argc; ++i) child_argv[i] = args[i]; // [P3必要配套修改] 表项依次指向各自的新字符串。
    child_argv[argc] = 0; // [P3必要配套修改] argv[argc] 必须为 NULL。
    if (!p3_loaded[app]) { // [P3必要配套修改] 只在第一个实例创建时从 SD 装入固定链接地址。
        if (!load_task_img(name)) return 0; // [P3必要配套修改] 沿用 P1-task4 名称加载器和字节紧凑布局。
        p3_loaded[app] = 1; // [P3必要配套修改] 后续同名实例共享代码映像，但拥有不同 PCB 和栈。
        ++p3_code_generation; // [P3必要配套修改] 只有真正新装载代码才要求两个核下一次返回前同步。
    } // [P3必要配套修改] 与本块的流程和接口配套。
    // [P3必要配套修改] 两核均在返回路径检查装载代次，执行新程序前各自同步指令视图。
    ptr_t kernel_top = task->kernel_stack_base + PAGE_SIZE; // [P3必要配套修改] 内核栈页的高端地址。
    regs_context_t *regs = (regs_context_t *)(kernel_top - sizeof(regs_context_t)); // [P3必要配套修改] 首次进入 U 态所需的 trap 帧。
    memset(regs, 0, sizeof(*regs)); // [P3必要配套修改] 消除被复用栈中的旧寄存器值。
    regs->regs[2] = user_sp; // [P3必要配套修改] x2/sp 指向参数表下方的对齐栈顶。
    regs->regs[10] = argc; // [P3必要配套修改] x10/a0 是 C main 的 argc。
    regs->regs[11] = (ptr_t)child_argv; // [P3必要配套修改] x11/a1 是 C main 的 argv。
    regs->sepc = tasks[app].entry; // [P3必要配套修改] 先进入应用 _start，由 crt0 调用 main。
    regs->sstatus = SR_SPIE; // [P3必要配套修改] SPP=0 返回 U 态，SPIE=1 允许用户计算被 timer 抢占。
    switchto_context_t *ctx = (switchto_context_t *)((ptr_t)regs - sizeof(switchto_context_t)); // [P3必要配套修改] trap 帧下方放 switch 帧。
    memset(ctx, 0, sizeof(*ctx)); // [P3必要配套修改] 首次没有旧的 callee-saved 寄存器。
    extern void ret_from_exception(void); // [P3必要配套修改] 汇编统一的恢复入口。
    ctx->regs[0] = (ptr_t)ret_from_exception; // [P3必要配套修改] switch_to 的 ra 恢复后进入此路径。
    ctx->regs[1] = (ptr_t)ctx; // [P3必要配套修改] 与 switch_to 恢复 sp 后再加 SWITCH_TO_SIZE 的协议一致。
    task->kernel_sp = (ptr_t)ctx; // [P3必要配套修改] PCB 保存首个可被 switch_to 恢复的帧位置。
    task->user_sp = user_sp; // [P3必要配套修改] 记录初始用户栈位置。
    task->pid = process_id++; // [P3必要配套修改] PID 不因 PCB 槽复用而倒退，pid0 留给 idle。
    task->status = TASK_READY; // [P3必要配套修改] 全部上下文准备好才向调度器发布。
    task->cursor_x = 0; // [P3必要配套修改] 光标是每个进程自己的状态。
    task->cursor_y = 0; // [P3必要配套修改] 应用可以自行移动到测试指定行。
    task->wakeup_time = 0; // [P3必要配套修改] 新进程没有待处理的 sleep。
    p3_killed[slot] = 0; // [P3必要配套修改] 复用槽时清除上一个 PID 的远端退出标记。
    list_init(&task->list); // [P3必要配套修改] 当前节点先独立。
    list_init(&task->wait_list); // [P3必要配套修改] 新 PID 的 waitpid 队列必须为空。
    list_add_tail(&task->list, &ready_queue); // [P3必要配套修改] 最后一步才加入共享就绪队列。
    return task->pid; // [P3必要配套修改] 按任务书返回新 PID；父进程可立即等待或后台继续。
} // [P3必要配套修改] 与本块的流程和接口配套。

static void p3_finish(pcb_t *task) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    list_del(&task->list); // [P3必要配套修改] 从 ready/锁等待/sleep/waitpid 队列中摘除，避免留下悬挂等待者。
    p3_cleanup_locks(task->pid); // [P3必要配套修改] 交接持有的用户/信箱互斥锁，并释放其信箱引用。
    task->status = TASK_EXITED; // [P3必要配套修改] 资源不再可运行；栈暂不改写，必须等实际切走。
    while (!list_empty(&task->wait_list)) do_unblock(task->wait_list.next); // [P3必要配套修改] 唤醒所有等待本 PID 退出的任务。
    p3_killed[task - pcb] = 0; // [P3必要配套修改] 结束远端待杀请求。
} // [P3必要配套修改] 与本块的流程和接口配套。

void do_exit(void) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    p3_finish(current_running); // [P3必要配套修改] 当前进程先清理队列与锁，再切换到下一任务。
    do_scheduler(); // [P3必要配套修改] EXITED 不会排回 ready_queue，之后不能返回旧用户代码。
    for (;;) asm volatile("wfi"); // [P3必要配套修改] 逻辑不可达：防止未来误修改调度器导致已退出进程继续执行。
} // [P3必要配套修改] 与本块的流程和接口配套。

void p3_check_killed(void) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    if (current_running->pid != 0 && p3_killed[current_running - pcb]) do_exit(); // [P3必要配套修改] 在已持大内核锁、尚未派发系统调用时安全退出。
} // [P3必要配套修改] 与本块的流程和接口配套。

int do_kill(pid_t pid) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    pcb_t *task = p3_find_pid(pid); // [P3必要配套修改] 根据当前仍有效的 PID 查找。
    if (!task) return 0; // [P3必要配套修改] 任务书规定不存在返回 0。
    if (task == current_running) do_exit(); // [P3必要配套修改] 自杀复用相同的退出清理，不返回用户态。
    if (p3_on_cpu(task)) { // [P3必要配套修改] 另一核正在用户态执行，不能在它仍使用的栈上直接回收。
        p3_killed[task - pcb] = 1; // [P3必要配套修改] 让目标在下一次 trap 入口自行清理并切走。
        while (task->pid == pid && task->status != TASK_EXITED) { // [P3必要配套修改] 只等待原PID；槽已被新PID复用说明原进程已退出，不能误等新进程。
            unlock_kernel(); // [P3必要配套修改] 不能拿着大内核锁等待另一个核进内核，否则死锁。
            for (volatile int pause = 0; pause < 64; ++pause) asm volatile("nop"); // [P3必要配套修改] 给另一核取得锁的机会。
            lock_kernel(); // [P3必要配套修改] 本进程仍是 RUNNING；重新进入保护区后再检查。
        } // [P3必要配套修改] 与本块的流程和接口配套。
    } else { // [P3必要配套修改] READY/BLOCKED 目标此刻没有核在使用，可直接清理其队列与锁。
        p3_finish(task); // [P3必要配套修改] 不重写栈，下一次 exec 再安全复用该槽。
    } // [P3必要配套修改] 与本块的流程和接口配套。
    return 1; // [P3必要配套修改] 目标已结束，按任务书返回成功。
} // [P3必要配套修改] 与本块的流程和接口配套。

int do_waitpid(pid_t pid) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    pcb_t *task = p3_find_pid(pid); // [P3必要配套修改] 查找尚未退出的目标，不假定必须是自己的直接子进程。
    if (!task || task == current_running) return 0; // [P3必要配套修改] 不存在或等待自身无法完成。
    do_block(&current_running->list, &task->wait_list); // [P3必要配套修改] 挂到目标退出队列并调度，让出 CPU 而不是忙等。
    return pid; // [P3必要配套修改] 目标退出唤醒后，返回曾经等待的 PID。
} // [P3必要配套修改] 与本块的流程和接口配套。

pid_t do_getpid(void) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    return current_running->pid; // [P3必要配套修改] 当前核的 tp 已指向自己的 PCB。
} // [P3必要配套修改] 与本块的流程和接口配套。

void do_process_show(void) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    int x = current_running->cursor_x; // [P3必要配套修改] 保存 Shell 自己的输入光标。
    int y = current_running->cursor_y; // [P3必要配套修改] ps 信息固定显示在上半屏，不冲掉 Shell 命令行。
    for (int row = 0; row < NUM_MAX_TASK + 3; ++row) { // [P3必要配套修改] 16个用户槽、最多2个idle和表头共19行，仍不覆盖第20行Shell。
        screen_move_cursor(0, row); // [P3必要配套修改] 逐行覆盖上次的进程表。
        screen_write("                                                                               "); // [P3必要配套修改] 清除旧的长状态行。
    } // [P3必要配套修改] 与本块的流程和接口配套。
    screen_move_cursor(0, 0); // [P3必要配套修改] 表头从上半屏第一行开始。
    screen_write("PID    STATUS    CORE\n"); // [P3必要配套修改] 报告状态与实际所在核。
    int row = 1; // [P3必要配套修改] 有效进程逐个占一行。
    for (int core = 0; core < 2; ++core) { // [P3必要配套修改] 课件要求ps显示PID0；双核各有自己的idle上下文。
        if (!p3_online[core]) continue; // [P3必要配套修改] 单核运行时不显示尚未启动的CPU1。
        pcb_t *idle = core == 0 ? &pid0_pcb : &p3_idle1; // [P3必要配套修改] idle不在普通pcb数组里，需单独展示。
        screen_move_cursor(0, row++); // [P3必要配套修改] 每个已启动核的idle显示一行。
        screen_write(p3_current[core] == idle ? "0      RUNNING   " : "0      IDLE      " ); // [P3必要配套修改] 由实际current判断是否正运行，IDLE不表示加入就绪队列。
        screen_write(core == 0 ? "0" : "1"); // [P3必要配套修改] PID同为0，以CORE列区分两个idle。
    } // [P3必要配套修改] 只增加显示，不改变idle状态、队列或调度规则。
    for (int i = 0; i < NUM_MAX_TASK; ++i) { // [P3必要配套修改] 不显示空闲或已退出槽。
        if (pcb[i].status == TASK_EXITED) continue; // [P3必要配套修改] 进程表只显示有效 PID。
        char number[16]; // [P3必要配套修改] PID 十进制格式的局部小缓冲。
        int n = 0; // [P3必要配套修改] 先反序收集十进制位，再按正序输出。
        int pid = pcb[i].pid; // [P3必要配套修改] 不直接把 PID 当数组下标。
        do { number[n++] = '0' + pid % 10; pid /= 10; } while (pid); // [P3必要配套修改] 将 PID 转为可读字符。
        screen_move_cursor(0, row++); // [P3必要配套修改] 下一条状态行。
        while (n) { char ch[2] = {number[--n], 0}; screen_write(ch); } // [P3必要配套修改] 输出十进制 PID。
        screen_write(pcb[i].status == TASK_RUNNING ? "      RUNNING   " : pcb[i].status == TASK_READY ? "      READY     " : "      BLOCKED   "); // [P3必要配套修改] 区分运行、就绪与等待。
        screen_write(p3_current[0] == &pcb[i] ? "0" : p3_current[1] == &pcb[i] ? "1" : "-"); // [P3必要配套修改] BLOCKED/READY 不属于任何运行核。
    } // [P3必要配套修改] 与本块的流程和接口配套。
    screen_move_cursor(x, y); // [P3必要配套修改] 恢复 Shell 光标，避免下一次输入写入进程表。
} // [P3必要配套修改] 与本块的流程和接口配套。

void p3_sync_icache(void) // [P3必要配套修改] 此时仍持大内核锁，装载代次不会在检查中途改变。
{ // [P3必要配套修改] 每核独立记录同步进度。
    unsigned core = (unsigned)get_current_cpu_id(); // [P3必要配套修改] 当前返回路径属于哪个核。
    if (p3_code_seen[core] != p3_code_generation) { // [P3必要配套修改] 只有新代码需要同步；本机QEMU将fence.i实现为结束当前翻译块，不等于全局清缓存。
        asm volatile("fence.i" ::: "memory"); // [P3必要配套修改] RISC-V 要求每个执行新代码的核都同步自己的取指视图。
        p3_code_seen[core] = p3_code_generation; // [P3必要配套修改] 本次代次已经处理，普通 syscall/timer 不再重复同步。
    } // [P3必要配套修改] 下一次新 ELF 装入后再同步。
} // [P3必要配套修改] 同步完成，调用方随后释放大内核锁。



void p3_secondary_main(void) // [P3必要配套修改] 与本块的流程和接口配套。
{ // [P3必要配套修改] 与本块的流程和接口配套。
    memset(&p3_idle1, 0, sizeof(p3_idle1)); // [P3必要配套修改] 第二核只初始化自己的 idle，不清全局 PCB 表。
    list_init(&p3_idle1.list); // [P3必要配套修改] idle 节点保持独立，不加入共享就绪队列。
    list_init(&p3_idle1.wait_list); // [P3必要配套修改] 结构保持完整。
    p3_idle1.status = TASK_RUNNING; // [P3必要配套修改] 本核从 idle 开始执行。
    current_running = &p3_idle1; // [P3必要配套修改] 本核 tp 与 CPU0 独立，不共享一个寄存器值。
    p3_current[1] = &p3_idle1; // [P3必要配套修改] 发布本核当前 PCB。
    setup_exception(); // [P3必要配套修改] 每核独立设置 stvec、sscratch 和 sie。
    bios_set_timer(get_ticks() + time_base / 100); // [P3必要配套修改] 每核有自己的下一次 timer 截止值。
    p3_online[1] = 1; // [P3必要配套修改] 观测证据：第二核确实执行了初始化。
    lock_kernel(); // [P3必要配套修改] 从核启动诊断也与主核的 screen/串口操作互斥。
    printk("[P3] CPU1 online, private idle and timer ready.\n"); // [P3必要配套修改] 仅用于启动诊断。
    unlock_kernel(); // [P3必要配套修改] 启动路径不把大内核锁带入 idle。
    enable_interrupt(); // [P3必要配套修改] 本核状态准备好后才允许中断。
    for (;;) { enable_preempt(); asm volatile("wfi"); } // [P3必要配套修改] 本核 idle 等待定时器，随后参与共享队列调度。
} // [P3必要配套修改] 与本块的流程和接口配套。
// [P3必要配套修改结束]
