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



  call get_current_cpu_id // [P3修改] 框架提供的叶函数，不依赖尚未建立的 C 栈。
  bnez a0, 2f // [P3修改] 从核不得再次清零已运行的全局 PCB、锁和队列。
  la t0, __bss_start // [P3修改] 主核独自负责 BSS 清零。
  la t1, __BSS_END__ // [P3修改] 链接脚本定义的 BSS 结束地址。
1: // [P3修改] 与本块的流程和接口配套。
  bgeu t0, t1, 2f // [P3修改] 地址到达末尾则结束。
  sd zero, 0(t0) // [P3修改] RV64 每次清 8 字节。
  addi t0, t0, 8 // [P3修改] 移到下一项。
  j 1b // [P3修改] 继续循环。
2: // [P3修改] 与本块的流程和接口配套。



/* TODO: [p1-task2] setup C environment */



  call get_current_cpu_id // [P3修改] 再取本核编号，选择互不重叠的启动栈。
  li sp, KERNEL_STACK // [P3修改] CPU0 保留原框架启动栈顶 0x50500000。
  beqz a0, 3f // [P3修改] 主核进入原来的 main 全局初始化流程。
  li t0, 4096 // [P3修改] mm.h 的 PAGE_SIZE=4096；从核启动栈在主核栈的下一个低地址页。
  sub sp, sp, t0 // [P3修改] CPU1 栈顶 0x504ff000，与 CPU0 栈和分配区不重叠。
  call main // [P3修改] CPU1也先进入main，由获准的核号分流只执行本核初始化。
  j loop // [P3修改] 正常不返回；保留框架 idle 后备路径。
3: // [P3修改] 与本块的流程和接口配套。
  call main // [P3修改] 仅 CPU0 执行全局启动。




loop:
  wfi
  j loop

END(_start)
