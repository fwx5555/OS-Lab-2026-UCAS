#include <asm/biosdef.h>

// os size location (os_size could be sectors [p1-task3] or bytes [p1-task4])
.equ os_size_loc, 0x502001fc

// kernel address (move kernel to here, and jmp here to start kernel)
.equ kernel, 0x50201000

// BIOS function entry (jump here to use BIOS APIs)
.equ bios_func_entry, 0x50150000

.text
.global main

main:
	// fence on all memory and I/O
	fence
    // a0 is mhartid
	bnez a0, secondary

	// TODO: [p1-task1] call BIOS to print string "It's bootblock!"
	la a0, msg                 // a0: 字符串首地址
	li a7, BIOS_PUTSTR         // a7 选择 BIOS 服务
	jal bios_func_entry

	// TODO: [p1-task2] call BIOS to read kernel in SD card
	li t0, os_size_loc
	lhu a1, 0(t0)             // Task 4 中这里记录 kernel 字节数
	addi a1, a1, 511
	srli a1, a1, 9            // 向上取整为 512B 扇区数
	li a0, kernel
	li a2, 1                  // sector 0 属于 bootblock
	li a7, BIOS_SDREAD
	jal bios_func_entry

	// TODO: [p1-task4] load task-related arguments and pass them to kernel
	.equ task_num_loc, 0x502001f6
	.equ app_info_offset_loc, 0x502001f8
	.equ app_info_mem, 0x50400000

	li t0, app_info_offset_loc
	lwu t1, 0(t0)             // App Info 在 image 中的字节偏移
	andi t2, t1, 511          // 记录它在首个扇区内的位置
	srli a2, t1, 9            // a2: App Info 起始扇区

	li t3, task_num_loc
	lhu t4, 0(t3)
	li t5, 48                 // sizeof(task_info_t)
	mul t4, t4, t5
	addi t4, t4, 8            // 8B header + task_info_t 数组
	add t4, t4, t2
	addi a1, t4, 511
	srli a1, a1, 9            // 覆盖 App Info 的全部扇区

	li a0, app_info_mem
	sub a0, a0, t2            // 让真正的 header 恰好落在 0x50400000
	li a7, BIOS_SDREAD
	jal bios_func_entry

	// TODO: [p1-task2] jump to kernel to start UCAS-OS
	li t0, kernel
	jr t0                      // 不需要返回到 bootblock
	/************************************************************/
secondary:
	/* TODO [P3-task3]: 
	 * 1. Mask all interrupts
	 * 2. let stvec pointer to kernel_main
	 * 3. enable software interrupt for ipi
	 */



    csrw 0x104, zero // [P3修改] csr.h: CSR_SIE=0x104，先屏蔽所有中断源。
    csrw 0x144, zero // [P3修改] CSR_SIP=0x144，清除启动残留的 S pending。
    li t0, kernel // [P3修改] 使用本文件已有 kernel=0x50201000，不能另猜一个入口。
    csrw 0x105, t0 // [P3修改] CSR_STVEC=0x105，IPI 陷入时直接进入已由主核装入的 _start。
    li t0, 2 // [P3修改] csr.h: SIE_SSIE 和 SR_SIE 均为 bit1。
    csrs 0x104, t0 // [P3修改] 只开放 S software interrupt，用于主核唤醒。
    csrs 0x100, t0 // [P3修改] CSR_SSTATUS=0x100，开放 S 态中断接收。





wait_for_wakeup:
	wfi
	j wait_for_wakeup

	/************************************************************/
// while(1) --> stop here
stop:
	j stop
	nop

.data

msg: .string "It's a fanwanxiang24's bootloader...\n\r"

