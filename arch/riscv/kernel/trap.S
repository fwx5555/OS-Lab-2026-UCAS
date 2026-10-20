#include <asm.h>
#include <csr.h>

ENTRY(setup_exception)

  /* TODO: [p2-task3] save exception_handler_entry into STVEC */



  la t0, exception_handler_entry 
  csrw CSR_STVEC, t0 //将地址写入 stvec
  csrw CSR_SSCRATCH, zero // 初始化时正在 S 态，把 sscratch 设为 0




  /* TODO: [p2-task4] enable interrupts globally */



  li t0, SIE_STIE 
  csrs CSR_SIE, t0
  jr ra // 启用定时中断源





ENDPROC(setup_exception)