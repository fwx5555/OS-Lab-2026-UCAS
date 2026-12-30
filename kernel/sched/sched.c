#include <os/fs.h> /* p6: 进程退出时关闭文件，新进程继承工作目录。 */
#include <os/list.h>
#include <os/lock.h>
#include <os/sched.h>
#include <os/time.h>
#include <os/mm.h>
#include <screen.h>
#include <printk.h>
#include <assert.h>

/* p4 begin: 调度器使用页表操作，并延后回收已切离 CPU 的栈 */
// 页表头提供 satp、TLB 和物理地址转换接口。
#include <pgtable.h>
// 先声明回收函数，调度器切换任务前会调用它。
static void p4_reap_exited(void);
/* p4 end */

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
    /* p4 begin: 只回收已经切离 CPU 的退出任务 */
    p4_reap_exited();
    /* p4 end */




    /************************************************************/
    // TODO: [p5-task3] Check send/recv queue to unblock PCBs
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
        /* p4 begin: 跨地址空间切换 satp；同进程线程共用根表 */
        // 普通任务用所属进程根表，没挂根表的 idle 用内核根表。
        uintptr_t prev_root = prev->pgdir ? prev->pgdir : pa2kva(PGDIR_PA);
        uintptr_t next_root = next->pgdir ? next->pgdir : pa2kva(PGDIR_PA);
        // 只有跨地址空间才切换 satp，同进程的线程沿用当前根表。
        if (prev_root != next_root) {
            // 用进程槽分配 ASID，idle 的槽号为 -1，因此 ASID 为 0。
            unsigned asid = p4_process_slot(next) + 1;
            // satp 需要 Sv39 模式、ASID 和根表的物理页号。
            set_satp(SATP_MODE_SV39, asid, kva2pa(next_root) >> NORMAL_PAGE_SHIFT);
            // 清掉切换前可能缓存的地址翻译。
            local_flush_tlb_all();
        }
        /* p4 end */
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

static int p3_killed[NUM_MAX_TASK];

/* p4 begin: 进程记录拥有根表、名称和所有线程共享的状态 */
typedef struct p4_process {
    // 根表、进程号和程序名由同一个进程的线程共享。
    uintptr_t pgdir;
    pid_t pid;
    char name[sizeof(tasks[0].name)];
    // live 统计尚未退出的线程，references 还包括未回收的 PCB。
    unsigned live;
    unsigned references;
    // exiting 标记整组正在退出，wait_list 留给 waitpid 的调用者。
    int exiting;
    list_head wait_list;
} p4_process_t;

// 进程表存一组共享资源，TID 则按每条执行流单独编号。
static p4_process_t processes[NUM_MAX_TASK];
static pid_t next_tid = 1;
/* p4 end */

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

/* p4 begin: 按进程管理地址空间，退出后由调度器延迟释放资源 */
int p4_process_slot(const pcb_t *task)
{
    // 有进程记录就用指针差算它的槽号，idle 等无记录时返回 -1。
    return task->process ? (int)(task->process - processes) : -1;
}

static void p4_reap_exited(void)
{
    // 扫描 PCB，先找退出后已经安全离开 CPU 的任务。
    for (int i = 0; i < NUM_MAX_TASK; ++i) {
        pcb_t *task = &pcb[i];
        p4_process_t *process = task->process;
        // 已退出但栈还在某个 CPU 上使用的线程，等下次再回收。
        if (!process || task->status != TASK_EXITED || p3_on_cpu(task))
            continue;

        // 栈地址仍有值说明没处理过，内核栈和私有用户栈一起归还。
        if (task->kernel_stack_base) {
            freePage(task->kernel_stack_base);
            p4_unmap_user_page(task->pgdir, task->user_stack_base);
            // 清掉内核栈记录，保留待 join 的 PCB 时也不会再次释放。
            task->kernel_stack_base = 0;
        }

        // 线程已经结束也保留 TID，直到 join 或整个进程退出。
        if (task->joinable && !process->exiting)
            continue;
        // 该 PCB 可以回收了，先解除它对进程和根表的关联。
        task->process = 0;
        task->pgdir = 0;

        // 最后一个 PCB 引用消失后再销毁进程的用户页表。
        if (--process->references == 0) {
            p4_destroy_pgdir(process->pgdir);
            process->pgdir = 0;
        }
    }
}

static pcb_t *p4_free_task(void)
{
    // 挑空 PCB 前先清理能回收的任务。
    p4_reap_exited();
    // 可重用的槽要已退出、脱离进程，并且没有 CPU 在使用。
    for (int i = 0; i < NUM_MAX_TASK; ++i)
        if (pcb[i].status == TASK_EXITED && !pcb[i].process && !p3_on_cpu(&pcb[i]))
            return &pcb[i];
    return 0;
}

static p4_process_t *p4_find_process(pid_t pid)
{
    // 只有仍有活线程且持有根表的进程能按 PID 查到。
    for (int i = 0; i < NUM_MAX_TASK; ++i)
        if (processes[i].pgdir && processes[i].live && processes[i].pid == pid)
            return &processes[i];
    return 0;
}

static void p4_init_task(pcb_t *task, p4_process_t *process,
                         ptr_t kernel_base, ptr_t user_top, ptr_t user_sp,
                         ptr_t entry, ptr_t a0, ptr_t a1, ptr_t return_pc)
{
    // 内核栈顶部放 trap 现场，下方紧接 switch_to 恢复用的现场。
    regs_context_t *regs = (regs_context_t *)(kernel_base + PAGE_SIZE - sizeof(*regs));
    switchto_context_t *ctx = (switchto_context_t *)((ptr_t)regs - sizeof(*ctx));
    // 第一次切进任务时，借用异常返回入口进入用户代码。
    extern void ret_from_exception(void);

    // 先清空寄存器现场，再设置用户代码一开始需要的参数和地址。
    memset(regs, 0, sizeof(*regs));
    // x1 是线程函数返回地址，x2 是第一次进入用户态的栈指针。
    regs->regs[1] = return_pc;
    regs->regs[2] = user_sp;
    // x10、x11 对应 a0、a1，用来给入口函数传参。
    regs->regs[10] = a0;
    regs->regs[11] = a1;
    // 首次 sret 返回 U 态并按 SPIE 恢复中断，再从 sepc 指定入口执行。
    regs->sstatus = SR_SPIE | SR_SUM;
    regs->sepc = entry;
    // 新任务的换栈现场模拟一次从 switch_to 返回。
    memset(ctx, 0, sizeof(*ctx));
    // 先恢复到 ret_from_exception，栈指针指向下方的切换现场。
    ctx->regs[0] = (ptr_t)ret_from_exception;
    ctx->regs[1] = (ptr_t)ctx;

    // 清除旧 PCB 内容，重新记录本任务持有的两块栈。
    memset(task, 0, sizeof(*task));
    task->kernel_stack_base = kernel_base;
    task->user_stack_base = user_top - PAGE_SIZE;
    // 内核 sp 用于第一次换栈，用户 sp 用于恢复用户现场。
    task->kernel_sp = (ptr_t)ctx;
    task->user_sp = user_sp;
    // 登记共享的进程对象、根表和 PID。
    task->process = process;
    task->pgdir = process->pgdir;
    task->pid = process->pid;
    // 每个线程分配一个 TID，有用户返回入口的工作线程可 join。
    task->tid = next_tid++;
    task->joinable = !!return_pc;
    // 置为就绪，同时清掉这个 PCB 槽上次使用时的终止标记。
    task->status = TASK_READY;
    p3_killed[task - pcb] = 0;
    // 新 PCB 同时增加一个活线程和一个进程对象引用。
    ++process->live;
    ++process->references;
    // 初始化运行队列节点和 join 等待队列，最后放到就绪队尾。
    list_init(&task->list);
    list_init(&task->wait_list);
    list_add_tail(&task->list, &ready_queue);
}

static int p4_read_exec_string(char *out, size_t capacity, const char *input)
{
    // 空指针没有字符串可读，直接返回失败。
    if (!input)
        return -1;
    // 普通进程提供用户指针，沿当前进程的页表读字符串。
    if (current_running->pid)
        return p4_read_user_string(out, capacity, current_running->pgdir,
                                   (uintptr_t)input);

    // 启动 shell 时 name 和 argv 都由内核提供。
    // 内核启动 Shell 的参数可直接读，长度要加上结尾的空字符。
    size_t length = strlen(input) + 1;
    if (length > capacity)
        return -1;
    // 确认容量足够后，再复制内核提供的字符串。
    memcpy((uint8_t *)out, (const uint8_t *)input, length);
    return length;
}

static ptr_t p4_build_argv(ptr_t stack_kva, int argc, char **argv)
{
    // stack 指向子栈页的 KVA，offset 从该页顶端向下推进。
    char *stack = (char *)stack_kva;
    size_t offset = PAGE_SIZE;
    // 给全部 argv 指针和最后的 16 字节对齐留出空间。
    size_t reserved = (argc + 1) * sizeof(ptr_t) + 15;
    // 临时表保存最多 16 个参数地址和一个空指针。
    ptr_t args[17];

    // 从最后一个参数开始放字符串，逐段向子栈低地址移动。
    for (int i = argc - 1; i >= 0; --i) {
        char *source;
        // 普通调用从父进程的页表读出 argv[i] 指针本身。
        if (current_running->pid) {
            if (p4_copy_from_user(&source, current_running->pgdir,
                                  (uintptr_t)argv + i * sizeof(source), sizeof(source)))
                return 0;
        } else {
            // 启动 Shell 的参数表来自内核，直接取指针。
            source = argv[i];
        }

        // 暂借新栈低端，加上保留空间可保证最终的参数表仍放得下。
        int length = p4_read_exec_string(stack, offset - reserved, source);
        // 字符串读失败或栈空间不够时，放弃构造这次参数栈。
        if (length < 0)
            return 0;
        // 算出字符串在子栈中的最终位置，倒着复制允许首尾重叠。
        offset -= length;
        for (int byte = length - 1; byte >= 0; --byte)
            stack[offset + byte] = stack[byte];
        // 子进程拿到的是字符串所在的用户 VA。
        args[i] = USER_STACK_ADDR - PAGE_SIZE + offset;
    }

    // 参数表以空指针结尾，写入前把新的栈顶向下对齐。
    args[argc] = 0;
    offset = ROUNDDOWN(offset - (argc + 1) * sizeof(ptr_t), 16);
    // 内核通过子栈 KVA 写入参数指针表。
    memcpy((uint8_t *)stack + offset, (const uint8_t *)args,
           (argc + 1) * sizeof(ptr_t));
    // 返回子进程看到的栈顶地址，这里也是 argv 表的起点。
    return USER_STACK_ADDR - PAGE_SIZE + offset;
}

pid_t do_exec(char *name, int argc, char *argv[])
{
    // 按镜像目录里的名字字段大小准备临时程序名。
    char program[sizeof(tasks[0].name)];
    // 拒绝非法参数个数和不可读取的程序名。
    if (argc < 0 || argc > 16 || (argc && !argv) ||
        p4_read_exec_string(program, sizeof(program), name) < 0)
        return 0;

    // 创建一个进程需要空闲 PCB，也需要空闲进程槽。
    pcb_t *task = p4_free_task();
    int slot = 0;
    // 根表仍存在说明进程槽还在用，继续找下一项。
    while (slot < NUM_MAX_TASK && processes[slot].pgdir)
        ++slot;
    // 两种槽只要缺一种，就无法创建进程。
    if (!task || slot == NUM_MAX_TASK)
        return 0;

    // 先建子进程根表，分配失败时还没有栈需要回收。
    uintptr_t pgdir = p4_create_pgdir();
    if (!pgdir)
        return 0;

    // 内核栈直接分配页框，用户栈映射进子进程的根表。
    uintptr_t kernel_base = allocPage(1);
    uintptr_t stack_kva = alloc_page_helper(USER_STACK_ADDR - PAGE_SIZE, pgdir);
    // 有用户栈才构造 argv，两块栈准备好后才按名读程序。
    ptr_t user_sp = stack_kva ? p4_build_argv(stack_kva, argc, argv) : 0;
    uintptr_t entry = kernel_base && user_sp ? load_task_img(program, pgdir) : 0;
    // 任一步导致入口无效，都回收内核栈和子进程页表。
    if (!entry) {
        if (kernel_base)
            freePage(kernel_base);
        p4_destroy_pgdir(pgdir);
        return 0;
    }

    // 装载成功后才发布进程对象，登记根表和新 PID。
    p4_process_t *process = &processes[slot];
    memset(process, 0, sizeof(*process));
    process->pgdir = pgdir;
    process->pid = process_id++;
    // 保存程序名供 ps 使用，并初始化进程退出等待队列。
    strcpy(process->name, program);
    list_init(&process->wait_list);
    // p6: 新进程带走父进程的工作目录，文件描述符不继承。
    p6_svc_spawn(p4_process_slot(current_running), slot);
    // 主线程的 a0 是 argc，a1 指向栈上的 argv 表。
    p4_init_task(task, process, kernel_base, USER_STACK_ADDR, user_sp,
                 entry, argc, user_sp, 0);
    // 通知取指同步逻辑出现新代码，再向父进程返回 PID。
    ++p3_code_generation;
    return process->pid;
}

static void p4_finish_task(pcb_t *task)
{
    // 保存所属进程，先把该线程从当前队列移走并标记退出。
    p4_process_t *process = task->process;
    list_del(&task->list);
    task->status = TASK_EXITED;
    // 清掉终止请求，归还这个线程持有的锁。
    p3_killed[task - pcb] = 0;
    p4_cleanup_thread_locks(task);

    // 线程退出即唤醒等它的 join 调用者。
    while (!list_empty(&task->wait_list))
        do_unblock(task->wait_list.next);

    // 最后一个活线程退出时再关闭进程引用的信箱。
    if (--process->live == 0) {
        p4_cleanup_process_mboxes(p4_process_slot(task));
        // p6: 最后一个线程离开时才关掉进程共享的文件。
        p6_svc_cleanup(p4_process_slot(task));
        // 整组线程都结束后，才唤醒按 PID 等待的进程。
        while (!list_empty(&process->wait_list))
            do_unblock(process->wait_list.next);
    }
}

static void p4_switch_after_exit(void)
{
    // 让出当前内核栈，正常情况下退出的线程不会继续执行。
    do_scheduler();
    for (;;)
        asm volatile("wfi");
}

static void p4_exit_process(p4_process_t *process)
{
    // 先关掉本进程创建新线程的入口，再逐个结束它的 PCB。
    process->exiting = 1;
    for (int i = 0; i < NUM_MAX_TASK; ++i) {
        pcb_t *task = &pcb[i];
        // 只处理同一个进程中仍未退出的线程。
        if (task->process != process || task->status == TASK_EXITED)
            continue;
        // 远端 CPU 正在运行的任务先记终止标记，其余可以就地结束。
        if (task != current_running && p3_on_cpu(task))
            p3_killed[i] = 1;
        else
            p4_finish_task(task);
    }

    // 调用者也是被结束的进程成员时，切到其他任务。
    if (current_running->process == process)
        p4_switch_after_exit();
}

void do_exit(void)
{
    // exit 按共享进程对象结束整个线程组。
    p4_exit_process(current_running->process);
}

void p3_check_killed(void)
{
    // 收到终止请求的线程在安全的内核入口完成退出。
    if (current_running->pid && p3_killed[current_running - pcb]) {
        p4_finish_task(current_running);
        p4_switch_after_exit();
    }
}

int do_kill(pid_t pid)
{
    // kill 查目标进程，查不到返回 0，找到后结束整组。
    p4_process_t *process = p4_find_process(pid);
    if (!process)
        return 0;
    p4_exit_process(process);
    return 1;
}

int do_waitpid(pid_t pid)
{
    // waitpid 只能等待另一个仍存在的进程。
    p4_process_t *process = p4_find_process(pid);
    if (!process || process == current_running->process)
        return 0;
    // 把自己挂到目标进程的退出队列，醒来再把 PID 返回。
    do_block(&current_running->list, &process->wait_list);
    return pid;
}
/* p4 end */

/* p4 begin: 用户线程共享页表，独立栈、执行现场和退出等待队列 */
pid_t do_thread_create(uintptr_t entry, uintptr_t arg, uintptr_t return_pc)
{
    // 创建线程沿用当前进程，检查入口和返回地址都能在用户态取指。
    p4_process_t *process = current_running->process;
    if (!process || process->exiting ||
        !p4_user_access(process->pgdir, entry, _PAGE_EXEC) ||
        !p4_user_access(process->pgdir, return_pc, _PAGE_EXEC))
        return -1;

    // 每个线程单独占一个 PCB，并持有自己的内核栈。
    pcb_t *task = p4_free_task();
    if (!task)
        return -1;
    uintptr_t kernel_base = allocPage(1);
    if (!kernel_base)
        return -1;

    // 按 PCB 槽为线程选用户栈，相邻线程栈之间留一页作保护。
    ptr_t user_top = USER_STACK_ADDR - 2 * (task - pcb + 1) * PAGE_SIZE;
    // 用户栈映射失败时，撤回已经分配的内核栈。
    if (!alloc_page_helper(user_top - PAGE_SIZE, process->pgdir)) {
        freePage(kernel_base);
        return -1;
    }

    // 把线程入口、参数和退出入口写进新现场，返回 TID。
    p4_init_task(task, process, kernel_base, user_top, user_top,
                 entry, arg, 0, return_pc);
    return task->tid;
}

int do_thread_join(pid_t tid)
{
    // 禁止等待自己，避免当前线程一直等自己的退出。
    if (tid == current_running->tid)
        return -1;

    // 沿 PCB 查同进程里 TID 匹配、允许 join 且无人认领的目标。
    for (int i = 0; i < NUM_MAX_TASK; ++i) {
        pcb_t *task = &pcb[i];
        if (task->tid != tid || task->process != current_running->process ||
            !task->joinable || task->join_claimed)
            continue;
        // 先登记认领，防止另一个线程同时等待同一目标。
        task->join_claimed = 1;
        // 目标尚未退出才挂到它的等待队列。
        if (task->status != TASK_EXITED)
            do_block(&current_running->list, &task->wait_list);
        // 确认目标退出后允许回收它的记录，随后运行回收器。
        task->joinable = 0;
        p4_reap_exited();
        return 0;
    }
    // 遍历完仍没有符合条件的线程，返回失败。
    return -1;
}

void do_thread_exit(void)
{
    // 主线程没有工作线程的返回入口，走整进程退出路径。
    if (!current_running->joinable) {
        do_exit();
        return;
    }
    // 工作线程只结束自己的执行流，然后立即让出 CPU。
    p4_finish_task(current_running);
    p4_switch_after_exit();
}

static int p4_ps_priority(task_status_t status)
{
    // 显示进程代表时优先选运行中、就绪、阻塞的线程。
    switch (status) {
        case TASK_RUNNING: return 3;
        case TASK_READY: return 2;
        case TASK_BLOCKED: return 1;
        default: return 0;
    }
}

static int p4_ps_representative(int slot)
{
    // 已退出的 PCB 不参与 ps 的代表选择。
    pcb_t *task = &pcb[slot];
    if (task->status == TASK_EXITED)
        return 0;
    // 逐个比同进程的线程，优先级更高或同级且槽号更小的胜出。
    int priority = p4_ps_priority(task->status);
    for (int i = 0; i < NUM_MAX_TASK; ++i) {
        if (pcb[i].process != task->process || i == slot)
            continue;
        int peer = p4_ps_priority(pcb[i].status);
        if (peer > priority || (peer == priority && i < slot))
            return 0;
    }
    // 没有同组线程排在前面，这个 PCB 就代表进程显示。
    return 1;
}
/* p4 end */


pid_t do_getpid(void)
{
    return current_running->pid;
}

/* p4 begin: 每个进程一行，将下一空行返回给 Shell */
int do_process_show(void)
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
        // 只输出每个进程选中的代表，主线程和工作线程共用同一行。
        if (!p4_ps_representative(i)) continue;
        char number[16]; 
        int n = 0; 
        int pid = pcb[i].pid;
        do { number[n++] = '0' + pid % 10; pid /= 10; } while (pid); // 先从个位倒序转换PID。
        screen_move_cursor(0, row++);\
        while (n) { char ch[2] = {number[--n], 0}; screen_write(ch); } // 正序打印PID。
        screen_write(pcb[i].status == TASK_RUNNING ? "      RUNNING   " : pcb[i].status == TASK_READY ? "      READY     " : "      BLOCKED   "); 
        screen_write(p3_current[0] == &pcb[i] ? "0" : p3_current[1] == &pcb[i] ? "1" : "-"); //显示正在使用此PCB的核；等待者显示横线。
        screen_write("     "); 
        // 程序名来自整个进程的记录，跟选中了哪个线程无关。
        screen_write(pcb[i].process->name);
    } 
    screen_move_cursor(x, y); // Shell 随后移到表格下方的新提示符。
    // 交给 Shell 下一个空行的位置，让提示符跟在表格后面。
    return row;
}
/* p4 end */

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
