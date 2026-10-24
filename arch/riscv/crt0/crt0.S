#include <asm.h>

.section ".entry_function","ax"
ENTRY(_start)

    /* TODO: [p1-task3] setup C runtime environment for the user program */



    // [P3修改] 首次 sret 已设置独立且按 16B 对齐的用户栈；不再把 sp 改成 ELF 地址槽顶部。
    // [P3修改] a0/argc、a1/argv 保留给下面的 call main；BSS 清零只使用 t0/t1。



    la t0, __bss_start
    la t1, __BSS_END__
1:
    bgeu t0, t1, 2f
    sd zero, 0(t0)
    addi t0, t0, 8
    j 1b
2:

    /* TODO: [p1-task3] enter main function */
    call main

    /* TODO: [p1-task3] finish task and return to the kernel, replace this in p3-task2! */



    // [P3修改] P3 的进程由 sret 启动，没有 P1 的内核 C 调用者，不能恢复旧 ra 后 ret。



    /************************************************************/
    /* TODO: [P3] call sys_exit */



    call sys_exit // [P3修改] 用户 main 正常返回也必须进入内核清理、唤醒 waitpid 和调度。




    /************************************************************/
// while(1) loop, unreachable here
loop:
    wfi
    j loop

END(_start)