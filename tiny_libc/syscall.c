#include <syscall.h>
#include <stdint.h>
#include <kernel.h>
#include <unistd.h>
//负责把用户程序的请求，通过 ecall 交给内核
static const long IGNORE = 0L;

static long invoke_syscall(long sysno, long arg0, long arg1, long arg2,
                           long arg3, long arg4)
{
    /* TODO: [p2-task3] implement invoke_syscall via inline assembly */



    register long a0 asm("a0") = arg0; 
    register long a1 asm("a1") = arg1; 
    register long a2 asm("a2") = arg2; 
    register long a3 asm("a3") = arg3; 
    register long a4 asm("a4") = arg4; 
    register long a7 asm("a7") = sysno; // 服务号来自 syscall.h，交给内核选择服务。
    asm volatile("ecall" // 从 U 态陷入 S 态，不直接调用内核地址。
                 : "+r"(a0) // a0 既是输入，也是内核写回的返回值。
                 : "r"(a1), "r"(a2), "r"(a3), "r"(a4), "r"(a7) // 声明传参寄存器。
                 : "memory"); // 防止编译器跨系统调用重排可见内存访问。
    return a0; // 异常恢复后从 a0 取结果。



}

void sys_yield(void)
{
    /* TODO: [p2-task1] call call_jmptab to implement sys_yield */
    /* TODO: [p2-task3] call invoke_syscall to implement sys_yield */


    invoke_syscall(SYSCALL_YIELD, IGNORE, IGNORE, IGNORE, IGNORE, IGNORE); 


}

void sys_move_cursor(int x, int y)
{
    /* TODO: [p2-task1] call call_jmptab to implement sys_move_cursor */
    /* TODO: [p2-task3] call invoke_syscall to implement sys_move_cursor */

    invoke_syscall(SYSCALL_CURSOR, x, y, IGNORE, IGNORE, IGNORE); 

} // [修复] 补回sys_move_cursor的函数结束括号。

/* p6 begin */ void sys_screen_write(char *buff) /* p6 end */
{
    /* TODO: [p2-task1] call call_jmptab to implement sys_screen_write */
    /* TODO: [p2-task3] call invoke_syscall to implement sys_write */

    invoke_syscall(SYSCALL_WRITE, (long)buff, IGNORE, IGNORE, IGNORE, IGNORE); //调用ecall


}

void sys_reflush(void)
{
    /* TODO: [p2-task1] call call_jmptab to implement sys_reflush */
    /* TODO: [p2-task3] call invoke_syscall to implement sys_reflush */

    invoke_syscall(SYSCALL_REFLUSH, IGNORE, IGNORE, IGNORE, IGNORE, IGNORE); 


}

int sys_mutex_init(int key)
{
    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_init */
    /* TODO: [p2-task3] call invoke_syscall to implement sys_mutex_init */

    return invoke_syscall(SYSCALL_LOCK_INIT, key, IGNORE, IGNORE, IGNORE, IGNORE); 


}

void sys_mutex_acquire(int mutex_idx)
{
    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_acquire */
    /* TODO: [p2-task3] call invoke_syscall to implement sys_mutex_acquire */

    invoke_syscall(SYSCALL_LOCK_ACQ, mutex_idx, IGNORE, IGNORE, IGNORE, IGNORE); 


}

void sys_mutex_release(int mutex_idx)
{
    /* TODO: [p2-task2] call call_jmptab to implement sys_mutex_release */
    /* TODO: [p2-task3] call invoke_syscall to implement sys_mutex_release */

    invoke_syscall(SYSCALL_LOCK_RELEASE, mutex_idx, IGNORE, IGNORE, IGNORE, IGNORE); 

}

long sys_get_timebase(void)
{
    /* TODO: [p2-task3] call invoke_syscall to implement sys_get_timebase */

    return invoke_syscall(SYSCALL_GET_TIMEBASE, IGNORE, IGNORE, IGNORE, IGNORE, IGNORE);


}

long sys_get_tick(void)
{
    /* TODO: [p2-task3] call invoke_syscall to implement sys_get_tick */

    return invoke_syscall(SYSCALL_GET_TICK, IGNORE, IGNORE, IGNORE, IGNORE, IGNORE); 

}

void sys_sleep(uint32_t time)
{
    /* TODO: [p2-task3] call invoke_syscall to implement sys_sleep */
    invoke_syscall(SYSCALL_SLEEP, time, IGNORE, IGNORE, IGNORE, IGNORE);


}

/************************************************************/
#ifdef S_CORE
pid_t  sys_exec(int id, int argc, uint64_t arg0, uint64_t arg1, uint64_t arg2)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_exec for S_CORE */


    return invoke_syscall(SYSCALL_EXEC, id, argc, arg0, arg1, arg2); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}    
#else
pid_t  sys_exec(char *name, int argc, char **argv)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_exec */



    return invoke_syscall(SYSCALL_EXEC, (long)name, argc, (long)argv, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}
#endif

void sys_exit(void)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_exit */



    invoke_syscall(SYSCALL_EXIT, IGNORE, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

int  sys_kill(pid_t pid)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_kill */



    return invoke_syscall(SYSCALL_KILL, pid, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

int  sys_waitpid(pid_t pid)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_waitpid */



    return invoke_syscall(SYSCALL_WAITPID, pid, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}


/* p4 begin: 传回内核返回的第一空行 */
int sys_ps(void)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_ps */



    // 把内核的返回值交给 Shell，它是表格后可写提示符的行号。
    return invoke_syscall(SYSCALL_PS, IGNORE, IGNORE, IGNORE, IGNORE, IGNORE);




}

/* p4 end */
pid_t sys_getpid()
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_getpid */



    return invoke_syscall(SYSCALL_GETPID, IGNORE, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

int  sys_getchar(void)
{
    /* TODO: [p3-task1] call invoke_syscall to implement sys_getchar */



    return invoke_syscall(SYSCALL_READCH, IGNORE, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

int  sys_barrier_init(int key, int goal)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_barrier_init */



    return invoke_syscall(SYSCALL_BARR_INIT, key, goal, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

void sys_barrier_wait(int bar_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_barrie_wait */



    invoke_syscall(SYSCALL_BARR_WAIT, bar_idx, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

void sys_barrier_destroy(int bar_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_barrie_destory */



    invoke_syscall(SYSCALL_BARR_DESTROY, bar_idx, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

int sys_condition_init(int key)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_condition_init */



    return invoke_syscall(SYSCALL_COND_INIT, key, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

void sys_condition_wait(int cond_idx, int mutex_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_condition_wait */



    invoke_syscall(SYSCALL_COND_WAIT, cond_idx, mutex_idx, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

void sys_condition_signal(int cond_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_condition_signal */



    invoke_syscall(SYSCALL_COND_SIGNAL, cond_idx, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

void sys_condition_broadcast(int cond_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_condition_broadcast */



    invoke_syscall(SYSCALL_COND_BROADCAST, cond_idx, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

void sys_condition_destroy(int cond_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_condition_destroy */



    invoke_syscall(SYSCALL_COND_DESTROY, cond_idx, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

int sys_semaphore_init(int key, int init)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_semaphore_init */
}

void sys_semaphore_up(int sema_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_semaphore_up */
}

void sys_semaphore_down(int sema_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_semaphore_down */
}

void sys_semaphore_destroy(int sema_idx)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_semaphore_destroy */
}

int sys_mbox_open(char * name)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_mbox_open */



    return invoke_syscall(SYSCALL_MBOX_OPEN, (long)name, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

void sys_mbox_close(int mbox_id)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_mbox_close */



    invoke_syscall(SYSCALL_MBOX_CLOSE, mbox_id, IGNORE, IGNORE, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

int sys_mbox_send(int mbox_idx, void *msg, int msg_length)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_mbox_send */



    return invoke_syscall(SYSCALL_MBOX_SEND, mbox_idx, (long)msg, msg_length, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

int sys_mbox_recv(int mbox_idx, void *msg, int msg_length)
{
    /* TODO: [p3-task2] call invoke_syscall to implement sys_mbox_recv */



    return invoke_syscall(SYSCALL_MBOX_RECV, mbox_idx, (long)msg, msg_length, IGNORE, IGNORE); //   按 syscall.h 编号经 a7/ecall 进入内核，参数仍走 a0-a4。




}

/* p4 begin: 复用已有 ecall 通道 */
pid_t sys_thread_create(void (*entry)(void *), void *arg, void (*return_pc)(void))
{
    // 依次传线程函数、参数和函数返回后要去的入口。
    return invoke_syscall(SYSCALL_THREAD_CREATE, (long)entry, (long)arg,
                          (long)return_pc, IGNORE, IGNORE);
}

int sys_thread_join(pthread_t thread)
{
    // 只传 TID，内核负责检查目标并在它退出前阻塞调用者。
    return invoke_syscall(SYSCALL_THREAD_JOIN, thread, IGNORE, IGNORE, IGNORE, IGNORE);
}

void sys_thread_exit(void)
{
    // 线程函数跑完后调用这个入口，让内核收尾并切走当前线程。
    invoke_syscall(SYSCALL_THREAD_EXIT, IGNORE, IGNORE, IGNORE, IGNORE, IGNORE);
}
/* p4 end */

void* sys_shmpageget(int key)
{
    /* TODO: [p4-task4] call invoke_syscall to implement sys_shmpageget */
}

void sys_shmpagedt(void *addr)
{
    /* TODO: [p4-task4] call invoke_syscall to implement sys_shmpagedt */
}

int sys_net_send(void *txpacket, int length)
{
    /* p5 begin: a0/a1 分别传帧缓冲区与长度，a0 返回写入字节数 */
    // 发送参数。
    // 发送只需把帧起址和长度传给内核。
    // 函数返回后，用户程序取得内核返回的提交字节数或错误。
    return invoke_syscall(SYSCALL_NET_SEND, (long)txpacket, length, IGNORE, IGNORE, IGNORE);
    /* p5 end */
}

int sys_net_recv(void *rxbuffer, int pkt_num, int *pkt_lens)
{
    /* p5 begin: 第三个参数给出用户长度表，返回累计接收字节数 */
    // 接收参数。
    // 接收传三个数据参数，第三项是每帧长度的用户数组，便于按边界解析连续存放的帧。
    return invoke_syscall(SYSCALL_NET_RECV, (long)rxbuffer, pkt_num, (long)pkt_lens,
                          IGNORE, IGNORE);
    /* p5 end */
}
/************************************************************/
/* p6 begin: 用户态封装只传参数，路径和内存由内核检查。 */
int sys_statfs(void) { return invoke_syscall(SYSCALL_FS_STAT, IGNORE, IGNORE, IGNORE, IGNORE, IGNORE); }
int p6_ls_rows(const char *path, int detail)
{
    return invoke_syscall(SYSCALL_FS_LS, (long)path, detail, IGNORE, IGNORE, IGNORE);
}

int sys_ls(const char *path, int detail)
{
    return p6_ls_rows(path, detail) < 0 ? -1 : 0;
}
int sys_mkfs(void)
{
    int rc = invoke_syscall(SYSCALL_FS_MKFS, IGNORE, IGNORE, IGNORE, IGNORE, IGNORE);
    if (!rc)
        sys_screen_write("mkfs: mounted 512 MiB, start=1048576, block=4096 B, root=1\n");
    return rc;
}
int sys_cd(const char *path) { return invoke_syscall(SYSCALL_FS_CD, (long)path, IGNORE, IGNORE, IGNORE, IGNORE); }
/* 1 是普通文件，2 是目录；创建和删除共用内核入口。 */
int sys_mkdir(const char *path) { return invoke_syscall(SYSCALL_FS_CREATE, (long)path, 2, IGNORE, IGNORE, IGNORE); }
int sys_touch(const char *path) { return invoke_syscall(SYSCALL_FS_CREATE, (long)path, 1, IGNORE, IGNORE, IGNORE); }
int sys_rmdir(const char *path) { return invoke_syscall(SYSCALL_FS_REMOVE, (long)path, 2, IGNORE, IGNORE, IGNORE); }
int sys_rm(const char *path) { return invoke_syscall(SYSCALL_FS_REMOVE, (long)path, 1, IGNORE, IGNORE, IGNORE); }
int sys_ln(const char *old, const char *newpath) { return invoke_syscall(SYSCALL_FS_LINK, (long)old, (long)newpath, IGNORE, IGNORE, IGNORE); }
/* 描述符属于当前进程；返回负数表示内核拒绝了操作。 */
int sys_fopen(const char *path, int mode) { return invoke_syscall(SYSCALL_FS_OPEN, (long)path, mode, IGNORE, IGNORE, IGNORE); }
int sys_fclose(int fd) { return invoke_syscall(SYSCALL_FS_CLOSE, fd, IGNORE, IGNORE, IGNORE, IGNORE); }
/* 读写返回实际字节数；lseek 只移动位置，不会分配空洞。 */
int sys_fread(int fd, char *buf, int size) { return invoke_syscall(SYSCALL_FS_READ, fd, (long)buf, size, IGNORE, IGNORE); }
int sys_fwrite(int fd, const char *buf, int size) { return invoke_syscall(SYSCALL_FS_WRITE, fd, (long)buf, size, IGNORE, IGNORE); }
int sys_lseek(int fd, int offset, int whence) { return invoke_syscall(SYSCALL_FS_SEEK, fd, offset, whence, IGNORE, IGNORE); }
/* p6 end */

/* p6 begin: 屏幕输出走 sys_screen_write，文件 I/O 使用 fd。 */
int sys_open(const char *p, int mode) { return sys_fopen(p, mode); }
void sys_close(int fd) { (void)sys_fclose(fd); }
int sys_read(int fd, void *buffer, int count) { return sys_fread(fd, buffer, count); }
int sys_write(int fd, const void *buffer, int count) { return sys_fwrite(fd, buffer, count); }

/* 文件输出和 Shell 共用同一条读路径。遇到 NUL 仍继续输出后续文本。 */
int p6_cat_rows(const char *path)
{
    char buf[128];
    int fd = sys_open(path, O_RDONLY);
    int n, rows = 1;
    if (fd < 0) return -1;
    while ((n = sys_read(fd, buf, sizeof(buf) - 1)) > 0) {
        int start = 0;
        buf[n] = 0;
        for (int i = 0; i <= n; ++i) {
            if (buf[i] == '\n') ++rows;
            if (buf[i] == 0) {
                if (i > start) sys_screen_write(buf + start);
                start = i + 1;
            }
        }
    }
    sys_close(fd);
    return n < 0 ? -1 : rows;
}

int sys_cat(const char *path)
{
    return p6_cat_rows(path) < 0 ? -1 : 0;
}
/* p6 end */
