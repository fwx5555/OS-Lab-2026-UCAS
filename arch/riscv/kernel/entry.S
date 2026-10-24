#include <asm.h>
#include <csr.h>
#include <asm/regs.h>

.macro SAVE_CONTEXT
  /* TODO: [p2-task3] save all general purpose registers here! */
  /* HINT: Pay attention to the function of tp and sp, and save them carefully! */


//U态路径	找回PCB，保存用户sp，换内核栈 用户程序进入内核后，需要使用自己的内核栈
//S态路径	保持当前内核栈，保存被打断时的sp	内核已经在用栈，不能重新加载旧位置
  csrrw tp, CSR_SSCRATCH, tp // 交换tp和sscratch。
  beqz tp, .Lsave_kernel\@  // tp为0时，跳到S态保存分支。

  sd sp, PCB_USER_SP(tp)    // 把当前用户sp存入PCB。
  ld sp, PCB_KERNEL_SP(tp)  // 从PCB取出内核sp，切换栈。
  addi sp, sp, -OFFSET_SIZE // sp减288，留出trap帧。

  sd t0, OFFSET_REG_T0(sp)  // 保存原t0。
  csrr t0, CSR_SSCRATCH     // 读取sscratch中的原用户tp。
  sd t0, OFFSET_REG_TP(sp)  // 将原用户tp存入trap帧。
  ld t0, PCB_USER_SP(tp)    // 从PCB读取原用户sp。
  sd t0, OFFSET_REG_SP(sp)  // 将原用户sp存入trap帧。

  csrw CSR_SSCRATCH, zero   // sscratch写0，标记正在内核态。
  j .Lsave_regs\@           // 跳到公共保存段。

.Lsave_kernel\@:            // S态分支；\@使宏展开后的标签不重名。
  csrrw tp, CSR_SSCRATCH, tp // 再交换一次：tp恢复PCB，sscratch恢复0。
  addi sp, sp, -OFFSET_SIZE  // 当前内核sp减288，留出trap帧。
  sd t0, OFFSET_REG_T0(sp)   // 保存原t0。
  addi t0, sp, OFFSET_SIZE  // t0=sp+288，算出压帧前的sp。
  sd t0, OFFSET_REG_SP(sp)  // 将原S态sp存入trap帧。
  sd tp, OFFSET_REG_TP(sp)  // 将原S态tp存入trap帧。

.Lsave_regs\@:               // U态、S态路径在这里汇合。
  sd zero, OFFSET_REG_ZERO(sp) // 向trap帧的x0槽写入0。
  sd ra, OFFSET_REG_RA(sp) 
  sd gp, OFFSET_REG_GP(sp) 
  sd t1, OFFSET_REG_T1(sp) 
  sd t2, OFFSET_REG_T2(sp) 
  sd s0, OFFSET_REG_S0(sp) 
  sd s1, OFFSET_REG_S1(sp)
  sd a0, OFFSET_REG_A0(sp) 
  sd a1, OFFSET_REG_A1(sp) 
  sd a2, OFFSET_REG_A2(sp)
  sd a3, OFFSET_REG_A3(sp) 
  sd a4, OFFSET_REG_A4(sp) 
  sd a5, OFFSET_REG_A5(sp) 
  sd a6, OFFSET_REG_A6(sp) 
  sd a7, OFFSET_REG_A7(sp)
  sd s2, OFFSET_REG_S2(sp)
  sd s3, OFFSET_REG_S3(sp) 
  sd s4, OFFSET_REG_S4(sp)
  sd s5, OFFSET_REG_S5(sp) 
  sd s6, OFFSET_REG_S6(sp) 
  sd s7, OFFSET_REG_S7(sp) 
  sd s8, OFFSET_REG_S8(sp) 
  sd s9, OFFSET_REG_S9(sp)
  sd s10, OFFSET_REG_S10(sp) 
  sd s11, OFFSET_REG_S11(sp)
  sd t3, OFFSET_REG_T3(sp) 
  sd t4, OFFSET_REG_T4(sp)
  sd t5, OFFSET_REG_T5(sp)
  sd t6, OFFSET_REG_T6(sp) 





  /*
   * Disable user-mode memory access as it should only be set in the
   * actual user copy routines.
   *
   * Disable the FPU to detect illegal usage of floating point in kernel
   * space.
   */
  li t0, SR_SUM | SR_FS

  /* TODO: [p2-task3] save sstatus, sepc, stval and scause on kernel stack */



  csrrc t1, CSR_SSTATUS, t0 // 读取陷入状态并清除框架指定 SUM/FS 位；t0 的旧值已保存。
  sd t1, OFFSET_REG_SSTATUS(sp) // 保存 SPP/SPIE 等返回状态。
  csrr t0, CSR_SEPC // 读取 sepc；scause 区分中断与异常。
  sd t0, OFFSET_REG_SEPC(sp) // 按 regs_context_t 的实际成员偏移保存。
  csrr t0, CSR_STVAL // 读取 stval；scause 区分中断与异常。
  sd t0, OFFSET_REG_SBADADDR(sp) // 按 regs_context_t 的实际成员偏移保存。
  csrr t0, CSR_SCAUSE // 读取 scause；scause 区分中断与异常。
  sd t0, OFFSET_REG_SCAUSE(sp) // 按 regs_context_t 的实际成员偏移保存。





.endm

.macro RESTORE_CONTEXT
  /* TODO: Restore all general purpose registers and sepc, sstatus */
  /* HINT: Pay attention to sp again! */



  ld t0, OFFSET_REG_SSTATUS(sp) // 从trap帧读取保存的sstatus。
  csrw CSR_SSTATUS, t0          // 将该值写回CPU的sstatus。
  ld t1, OFFSET_REG_SEPC(sp)    // 从trap帧读取返回地址。
  csrw CSR_SEPC, t1            // 将返回地址写入CPU的sepc。

  andi t0, t0, SR_SPP           // 只保留SPP位：0返回U态，非0返回S态。
  bnez t0, .Lrestore_kernel\@   // 非0时，跳到S态返回分支。

  addi t0, sp, OFFSET_SIZE      // t0=sp+288，算出trap帧上方的位置。
  sd t0, PCB_KERNEL_SP(tp)      // 把这个位置保存为PCB的内核sp。
  csrw CSR_SSCRATCH, tp         // 将PCB地址存入sscratch。
  j .Lrestore_regs\@            // 跳到公共寄存器恢复段。

.Lrestore_kernel\@:             // 返回S态的分支。
  csrw CSR_SSCRATCH, zero       // sscratch写0，维持S态约定。

.Lrestore_regs\@:               // U态、S态共用的恢复段。
  ld ra, OFFSET_REG_RA(sp) 
  ld gp, OFFSET_REG_GP(sp) 
  ld t1, OFFSET_REG_T1(sp) 
  ld t2, OFFSET_REG_T2(sp) 
  ld s0, OFFSET_REG_S0(sp)
  ld s1, OFFSET_REG_S1(sp) 
  ld a0, OFFSET_REG_A0(sp) //恢复a0
  ld a1, OFFSET_REG_A1(sp) 
  ld a2, OFFSET_REG_A2(sp) 
  ld a3, OFFSET_REG_A3(sp) 
  ld a4, OFFSET_REG_A4(sp) 
  ld a5, OFFSET_REG_A5(sp) 
  ld a6, OFFSET_REG_A6(sp)
  ld a7, OFFSET_REG_A7(sp)
  ld s2, OFFSET_REG_S2(sp) 
  ld s3, OFFSET_REG_S3(sp) 
  ld s4, OFFSET_REG_S4(sp) 
  ld s5, OFFSET_REG_S5(sp)
  ld s6, OFFSET_REG_S6(sp) 
  ld s7, OFFSET_REG_S7(sp) 
  ld s8, OFFSET_REG_S8(sp)
  ld s9, OFFSET_REG_S9(sp) 
  ld s10, OFFSET_REG_S10(sp) 
  ld s11, OFFSET_REG_S11(sp) 
  ld t3, OFFSET_REG_T3(sp) 
  ld t4, OFFSET_REG_T4(sp)
  ld t5, OFFSET_REG_T5(sp) 
  ld t6, OFFSET_REG_T6(sp) 
  ld tp, OFFSET_REG_TP(sp) // 恢复用户 tp 或 S 态 PCB；此前已完成所有依赖 PCB 的操作。
  ld t0, OFFSET_REG_T0(sp) // 恢复临时寄存器 t0。
  ld sp, OFFSET_REG_SP(sp) // 最后换回原栈；此后不能再以原异常帧 sp 读取数据。




.endm

ENTRY(enable_preempt)
  not t0, x0
  csrs CSR_SIE, t0
  jr ra
ENDPROC(enable_preempt)

ENTRY(disable_preempt)
  csrw CSR_SIE, zero
  jr ra
ENDPROC(disable_preempt)

ENTRY(enable_interrupt)
  li t0, SR_SIE
  csrs CSR_SSTATUS, t0
  jr ra
ENDPROC(enable_interrupt)

ENTRY(disable_interrupt)
  li t0, SR_SIE
  csrc CSR_SSTATUS, t0
  jr ra
ENDPROC(disable_interrupt)

// NOTE: the address of previous pcb in a0
// NOTE: the address of next pcb in a1
ENTRY(switch_to)
  addi sp, sp, -(SWITCH_TO_SIZE)

  /* TODO: [p2-task1] save all callee save registers on kernel stack,
   * see the definition of `struct switchto_context` in sched.h*/



  sd ra, SWITCH_TO_RA(sp) 
  sd sp, SWITCH_TO_SP(sp) 
  sd s0, SWITCH_TO_S0(sp) 
  sd s1, SWITCH_TO_S1(sp) 
  sd s2, SWITCH_TO_S2(sp) 
  sd s3, SWITCH_TO_S3(sp) 
  sd s4, SWITCH_TO_S4(sp) 
  sd s5, SWITCH_TO_S5(sp) 
  sd s6, SWITCH_TO_S6(sp) 
  sd s7, SWITCH_TO_S7(sp) 
  sd s8, SWITCH_TO_S8(sp) 
  sd s9, SWITCH_TO_S9(sp) 
  sd s10, SWITCH_TO_S10(sp) 
  sd s11, SWITCH_TO_S11(sp) 
  sd sp, PCB_KERNEL_SP(a0) // 把旧任务的寄存器值存进旧任务自己的栈，把旧任务的 switch 帧地址写入旧 PCB





  /* TODO: [p2-task1] restore all callee save registers from kernel stack,
   * see the definition of `struct switchto_context` in sched.h*/



  mv tp, a1 // 内核 tp 始终指向新的 current_running PCB。
  ld sp, PCB_KERNEL_SP(a1) // 放入sp，切到新任务保存的 switch 帧。
  ld ra, SWITCH_TO_RA(sp) 
  ld s0, SWITCH_TO_S0(sp) 
  ld s1, SWITCH_TO_S1(sp) 
  ld s2, SWITCH_TO_S2(sp)
  ld s3, SWITCH_TO_S3(sp)
  ld s4, SWITCH_TO_S4(sp) 
  ld s5, SWITCH_TO_S5(sp) 
  ld s6, SWITCH_TO_S6(sp) 
  ld s7, SWITCH_TO_S7(sp) 
  ld s8, SWITCH_TO_S8(sp) 
  ld s9, SWITCH_TO_S9(sp)
  ld s10, SWITCH_TO_S10(sp) 
  ld s11, SWITCH_TO_S11(sp) 
  ld sp, SWITCH_TO_SP(sp) // 恢复记录的 switch 帧基址；框架下一行加 112 回收此帧。
  //恢复ra、s0—s11、sp，sp加112，撤掉B的switch帧，ret，沿着ra继续执行





  addi sp, sp, SWITCH_TO_SIZE
  jr ra
ENDPROC(switch_to)

ENTRY(ret_from_exception)
  /* TODO: [p2-task3] restore context via provided macro and return to sepc */
  /* HINT: remember to check your sp, does it point to the right address? */



  call p3_sync_icache // [P3修改] 有新 ELF 装入才在本核 fence.i；检查时仍持大内核锁。
  call unlock_kernel // [P3修改] 换栈和共享状态修改已经结束，恢复用户寄存器前释放大内核锁。







  RESTORE_CONTEXT // 此时 sp 指向 288B trap 帧，统一恢复首次/中断/系统调用现场。
  sret // 按 sepc 跳回代码，按 SPP 选择 U/S 态，SPIE 恢复中断开关。




ENDPROC(ret_from_exception)

ENTRY(exception_handler_entry)

  /* TODO: [p2-task3] save context via the provided macro */



  SAVE_CONTEXT // 必须先保存原寄存器，再准备 C 函数实参。



  call lock_kernel // [P3修改] 先在本核私有栈保存现场，再等待大内核锁，不能把用户计算也锁住。
  call p3_check_killed // [P3修改] 远端 kill 在安全内核入口生效，避免回收仍被使用的栈。










  /* TODO: [p2-task3] load ret_from_exception into $ra so that we can return to
   * ret_from_exception when interrupt_help complete.
   */



  la ra, ret_from_exception // 给 C 异常服务预置返回地址，服务返回后统一恢复。






  /* TODO: [p2-task3] call interrupt_helper
   * NOTE: don't forget to pass parameters for it.
   */



  mv a0, sp // 第一个 C 参数指向本任务 trap 帧。
  ld a1, OFFSET_REG_SBADADDR(sp) // 第二个参数是 stval。
  ld a2, OFFSET_REG_SCAUSE(sp) // 第三个参数是 scause。
  tail interrupt_helper // 尾跳不覆盖预置 ra；helper 返回至 ret_from_exception。






ENDPROC(exception_handler_entry)