#ifndef __CTE_H__
#define __CTE_H__

#include <stdint.h>

// TODO: WEEK2: adjust the struct to the correct order
// TODO: WEEK2: add esp and ss
typedef struct Context {
  /*
    重新排列kernel/include/cte.h中Context结构体的各成员，使其与我们在kernel/src/trap.S中通过压栈构造的中断上下文意义一致
    trap:
      pushl %eax
      pushl %ebx
      pushl %ecx
      pushl %edx
      pushl %esi
      pushl %edi
      pushl %ebp
      movw  %ds, %ax
      pushl %eax
      movw  $KSEL(SEG_KDATA), %ax
      movw  %ax, %ds
      movw  %ax, %es
      pushl %esp                  # esp is treated as a parameter
      call  irq_handle            # should never return
    .L0:
      jmp   .L0
    从上到下分别是EFLAGS、CS、EIP（这仨是硬件压栈的）、错误码（或“伪错误码”）、中断号、EAX、EBX、ECX、EDX、ESI、EDI、EBP、DS，这些东西意义不同，所以当成结构体比数组好一些。
    压栈是从高向低压，而一个结构体里的成员顺序是按地址从低到高的排列，所以这个结构体里成员的顺序应该和上面压栈的顺序是相反的。
    修改kernel/include/cte.h中Context结构体的定义，在其末尾添加esp和ss成员
  */
  uint32_t 
          //  eax, ebx, ecx, edx, esi, 
          //  edi, ebp, eip, cs, ds, 
          //  eflags, irq, errcode,
           ds, ebp, edi, esi, edx, ecx, ebx, eax, irq, errcode, eip, cs, eflags,
           esp, ss;
} Context;

void init_cte();
void irq_iret(Context *ctx) __attribute__((noreturn));

void do_syscall(Context *ctx);
void exception_debug_handler(Context *ctx);

#endif
