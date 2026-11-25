#include <asm/biosdef.h>
/* p4 begin: 读取新的应用目录记录大小 */
// 从共享镜像布局取得应用目录条目的字节数。
#include "../../../include/os/image_layout.h"
/* p4 end */

// os size location (os_size could be sectors [p1-task3] or bytes [p1-task4])
.equ os_size_loc, 0x502001fc

// kernel address (move kernel to here, and jmp here to start kernel)
// 内核读入的物理地址，也是随后跳入的入口地址。
.equ kernel, 0x50202000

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
	/* p4 begin: BIOS 单次最多读取 64 个扇区 */
	// 从镜像头读内核字节数，加 511 后右移 9 位，向上取整成扇区数。
	li t0, os_size_loc
	lhu s1, 0(t0)
	addi s1, s1, 511
	srli s1, s1, 9
	// s0 记录本批写入地址，s2 记录当前读盘扇区，内核从扇区 1 开始。
	li s0, kernel
	li s2, 1
.Lp4_read_kernel:
	// 还有扇区才继续，每批取剩余量与 64 的较小值。
	beqz s1, .Lp4_kernel_read_done
	li s3, 64
	bgeu s1, s3, .Lp4_read_chunk
	mv s3, s1
.Lp4_read_chunk:
	// 按 BIOS 约定传目标物理地址、本批扇区数和起始扇区。
	mv a0, s0
	mv a1, s3
	mv a2, s2
	li a7, BIOS_SDREAD
	jal bios_func_entry
	// 一扇区是 512 字节，更新下批地址、扇区和剩余量。
	slli t0, s3, 9
	add s0, s0, t0
	sub s1, s1, s3
	add s2, s2, s3
	j .Lp4_read_kernel
.Lp4_kernel_read_done:
	/* p4 end */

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
	/* p4 begin: 目录记录包含 p_memsz 和 p_flags */
	// 每条目录现在还带驻内存长度和权限，读取长度按新大小算。
	li t5, P4_TASK_RECORD_BYTES
	/* p4 end */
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
	/* p4 begin: boot_kernel 接收的是主核 hartid */
	// BIOS 调用已用过 a0，跳转前放回主核的 hartid。
	li a0, 0
	/* p4 end */
	li t0, kernel
	jr t0                      // 不需要返回到 bootblock
	/************************************************************/





secondary://从核入口
	
	
	
	
	/* TODO [P3-task3]: 
	 * 1. Mask all interrupts
	 * 2. let stvec pointer to kernel_main
	 * 3. enable software interrupt for ipi
	 */



    csrw 0x104, zero //把 zero 的值0写入编号为 0x104 的 CSR 寄存器。先屏蔽所有中断源。
    csrw 0x144, zero // 把启动时残留的 S 态待处理状态清理掉。
    li t0, kernel // 内核入口地址装入 t0
    csrw 0x105, t0 //这个地址写进 stvec,从核收到相应中断时，进入这个内核入口
    li t0, 2 // 第 1 位为 1
    csrs 0x104, t0 //允许接收软件中断,用于主核唤醒。
    csrs 0x100, t0 // 打开 S 态中断接收的总开关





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

