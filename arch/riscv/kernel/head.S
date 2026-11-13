/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Copyright (C) 2012 Regents of the University of California
 */

#include <asm.h>
#include <csr.h>

#define KERNEL_STACK		0x50500000

.section ".entry_function","ax"
ENTRY(_start)
  /* Mask all interrupts */
  csrw CSR_SIE, zero
  csrw CSR_SIP, zero

  /* TODO: [p1-task2] clear BSS for flat non-ELF images */







 call get_current_cpu_id//当前核编号
bnez a0, 2f//cpu去2后面

la t0, __bss_start
la t1, __BSS_END__//主核清零 BSS

1:
    bgeu t0, t1, 2f
    sd zero, 0(t0)
    addi t0, t0, 8
    j 1b//检查是否到 BSS 末尾没有到：清 8 字节,地址加 8回到循环开头
2: 
/* TODO: [p1-task2] setup C environment */
 call get_current_cpu_id

    li sp, KERNEL_STACK
    /* P4: 高地址入口先换高地址栈，再撤销低地址临时映射。 */
    li t0, 0xffffffc000000000
    add sp, sp, t0//初始化栈指针寄存器
    beqz a0, 3f//主核去3

    li t0, 4096//从核把栈顶向低地址移动 4096 字节
    sub sp, sp, t0
    call main
    j loop

3:
    call main







loop:
  wfi
  j loop

END(_start)
