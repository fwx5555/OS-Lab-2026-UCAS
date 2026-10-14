#include <asm.h>
#include <csr.h>

ENTRY(setup_exception)

  /* TODO: [p2-task3] save exception_handler_entry into STVEC */



  la t0, exception_handler_entry // 入口由 asm.h 的 ENTRY 保证 4 字节对齐。
  csrw CSR_STVEC, t0 // 低两位为 0，选择 Direct 模式，所有异常共用入口。
  csrw CSR_SSCRATCH, zero // 初始化阶段在 S 态，按与 SAVE_CONTEXT 一致的协议标记。





  /* TODO: [p2-task4] enable interrupts globally */



  li t0, SIE_STIE // csr.h 给出 STIE=1<<IRQ_S_TIMER，只先选中 S 定时中断。
  csrs CSR_SIE, t0 // 打开定时中断源；全局 SIE 等 main 完成系统调用表和屏幕后再开放。
  jr ra // setup_exception 是 C 调用，配置完成必须返回 init_exception。





ENDPROC(setup_exception)