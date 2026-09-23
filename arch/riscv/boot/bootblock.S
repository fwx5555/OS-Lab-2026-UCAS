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

	// TODO: [p1-task1] call BIOS to print string "It's bootblock!"
	la a0, msg                 // a0: 字符串首地址
	li a7, BIOS_PUTSTR         // a7 选择 BIOS 服务
	jal bios_func_entry

	// TODO: [p1-task2] call BIOS to read kernel in SD card
	li t0, os_size_loc
	lhu a1, 0(t0)             // Task 3：这里直接存 kernel 扇区数
	li a0, kernel
	li a2, 1                  // sector 0 属于 bootblock
	li a7, BIOS_SDREAD
	jal bios_func_entry

	// TODO: [p1-task4] load task-related arguments and pass them to kernel

	// TODO: [p1-task2] jump to kernel to start UCAS-OS
	li t0, kernel
	jr t0                      // 不需要返回到 bootblock
	/************************************************************/
	/* Do not touch this comment. Reserved for future projects. */
	/************************************************************/
// while(1) --> stop here
stop:
	j stop
	nop

.data

msg: .string "It's a fanwanxiang24's bootloader...\n\r"