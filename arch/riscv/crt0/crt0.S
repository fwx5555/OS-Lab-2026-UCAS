#include <asm.h>

.section ".entry_function","ax"
ENTRY(_start)

    /* TODO: [p1-task3] setup C runtime environment for the user program */
    addi sp, sp, -32
    sd ra, 24(sp)
    sd s0, 16(sp)
    mv s0, sp                  // s0 暂存 kernel 栈帧

    la sp, _start
    li t0, 0x10000
    add sp, sp, t0             // 每个应用拥有 64 KiB 地址槽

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
    mv sp, s0
    ld s0, 16(sp)
    ld ra, 24(sp)
    addi sp, sp, 32
    ret                         // 回到 kernel 中调用 entry 的下一条指令
    /************************************************************/
	/* Do not touch this comment. Reserved for future projects. */
	/************************************************************/
// while(1) loop, unreachable here
loop:
    wfi
    j loop

END(_start)
