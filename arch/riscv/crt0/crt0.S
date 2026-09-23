#include <asm.h>

.section ".entry_function","ax"
ENTRY(_start)

    /* TODO: [p1-task3] setup C runtime environment for the user program */
    addi sp, sp, -16
    sd   s0, 0(sp)                 //kernel 原 s0
    sd   ra, 8(sp)              //kernel 调 entry 后的返回地址，double 8B,store进sp＋8
    mv   s0, sp                 // s0 暂存sp,两个寄存器都是8B

    la sp, _start
    li t0, 0x10000
    add sp, sp, t0             //预留栈从0x50200000，10000,20000等使用的空间，每个应用64KB

    la t0, __bss_start
    la t1, __BSS_END__
1:
    bgeu t0, t1, 2f         //若 t0 ≥ t1 就跳转”；2f 是跳到后面的 2:，1b 是跳回前面的 1
    sd zero, 0(t0)
    addi t0, t0, 8
    j 1b
2:

    /* TODO: [p1-task3] enter main function */
    call main

    /* TODO: [p1-task3] finish task and return to the kernel, replace this in p3-task2! */
    mv   sp, s0
    ld   s0, 0(sp)
    ld   ra, 8(sp)
    addi sp, sp, 16
    ret                         // 回到 kernel 中调用 entry 的下一条指令
    /************************************************************/
	/* Do not touch this comment. Reserved for future projects. */
	/************************************************************/
// while(1) loop, unreachable here
loop:
    wfi
    j loop

END(_start)
