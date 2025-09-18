#include "klib.h"
#include "vme.h"
#include "cte.h"
#include "loader.h"
#include "disk.h"
#include "fs.h"
#include "x86/memory.h"
#include <elf.h>

uint32_t load_elf(PD *pgdir, const char *name) {
  Elf32_Ehdr elf;
  Elf32_Phdr ph;
  inode_t *inode = iopen(name, TYPE_NONE);  
  if (!inode) return -1;
  iread(inode, 0, &elf, sizeof(elf));
  if (*(uint32_t*)(&elf) != 0x464c457f) { // check ELF magic number
    iclose(inode);
    return -1;
  }

  // WEEK3-virtual-memory: Restore cr3 for convenient loading
  PD *oldpgdir = vm_curr();
  set_cr3(pgdir);
  
  for (int i = 0; i < elf.e_phnum; ++i) {
    iread(inode, elf.e_phoff + i * sizeof(ph), &ph, sizeof(ph));
    if (ph.p_type == PT_LOAD) {
      // WEEK1: Load segment to physical memory
      // TODO();
      // iread(inode, ph.p_offset, (void*)ph.p_addr, ph.p_filesz);
      // memset((void*)(ph.p_paddr + ph.p_filesz), 0, ph.p_memsz - ph.p_filesz);

      // WEEK3-virtual-memory: Load segment to virtual memory
      // TODO();
      vm_map(pgdir, ph.p_vaddr, ph.p_memsz, PTE_P | PTE_W | PTE_U);
      iread(inode, ph.p_offset, (void*)ph.p_vaddr, ph.p_filesz);
      if(ph.p_memsz > ph.p_filesz) memset((void*)(ph.p_vaddr + ph.p_filesz), 0, ph.p_memsz - ph.p_filesz);
    }
  }
  
  // TODO: WEEK3-virtual-memory alloc stack memory in pgdir
  vm_map(pgdir, USR_MEM - PGSIZE, PGSIZE, PTE_P | PTE_W | PTE_U);
  // WEEK3-virtual-memory: reset cr3
  set_cr3(oldpgdir);

  iclose(inode);
  return elf.e_entry;
}

#define MAX_ARGS_NUM 31

uint32_t load_arg(PD *pgdir, char *const argv[]) {
  // printf("%s", argv[0]);
  // WEEK2: Load argv to user stack directly in physical address
  // char *stack_top = (char *)(KER_MEM - 2 * PGSIZE); // (char*)vm_walk(pgdir, USR_MEM - PGSIZE, 7) + PGSIZE;
  char *stack_top = (char*)vm_walk(pgdir, USR_MEM - PGSIZE, 7) + PGSIZE; // change to me in WEEK3-virtual-memory

  size_t argv_va[MAX_ARGS_NUM + 1];
  int argc;
  for (argc = 0; argv && argv[argc]; ++argc) {
    assert(argc < MAX_ARGS_NUM);
    // WEEK2-interrupt: push the string of argv[argc] to stack, record its va to argv_va[argc]    
    stack_top = stack_top-strlen(argv[argc]) - 1;
    strcpy(stack_top, argv[argc]);
    // argv_va[argc] = (uint32_t)stack_top;
    // WEEK3-virtual-memory: start virtual memory mechanism
    // TODO();
    argv_va[argc] = USR_MEM - PGSIZE + ADDR2OFF(stack_top);
  }
  
  /*
      在压栈完所有字符串后，根据要求，我们将argv_va的下一项设为NULL，再将stack_top向下按4字节对齐。
      然后我们就需要倒序压栈argv_va数组，以构建用户栈中的argv数组。
  */
  argv_va[argc] = 0; // set last argv NULL
  stack_top -= ADDR2OFF(stack_top) % 4; // align to 4 bytes
  for (int i = argc; i >= 0; --i) {
    // push the address of argv_va[argc] to stack to make argv array
    stack_top -= sizeof(size_t);
    *(size_t*)stack_top = argv_va[i];
  }

  // WEEK2-interrupt: push the address of the argv array as argument for _start
  // TODO();
  // stack_top -= sizeof(size_t);
  // *(size_t*)stack_top = (uint32_t)argv_va;
   
  // WEEK3-virtual-memory: start virtual memory mechanism
  stack_top -= sizeof(size_t);
  *(size_t*)stack_top = USR_MEM - PGSIZE + ADDR2OFF(stack_top + sizeof(size_t));

  // push argc as argument for _start
  stack_top -= sizeof(size_t);
  *(size_t*)stack_top = argc;
  
  stack_top -= sizeof(size_t); // a hole for return value (useless but necessary)

  // return (uint32_t)stack_top; 
  return USR_MEM - PGSIZE + ADDR2OFF(stack_top); // change to me in WEEK3-virtual-memory
}

/*
  这个函数用于将name这个用户程序加载到pgdir这一页目录对应的虚拟地址空间中，然后构造ctx指向的中断上下文，argv参数目前可以忽略。
  如果成功返回0，如果失败（用户程序不存在）返回-1。
*/
int load_user(PD *pgdir, Context *ctx, const char *name, char *const argv[]) {
  size_t eip = load_elf(pgdir, name);
  if (eip == -1) return -1;
  ctx->cs = USEL(SEG_UCODE);
  ctx->ds = USEL(SEG_UDATA);
  ctx->eip = eip;
  // TODO: WEEK2 init ctx->ss and esp
  ctx->ss = USEL(SEG_UDATA);
  // ctx->esp = 0x200000-16;
  // TODO: WEEK2 load arguments
  /*
    load_arg的返回值恰好是用户程序开始时的ESP，因此要设置到中断上下文中。
  */
  ctx->esp = load_arg(pgdir, argv);
  ctx->eflags = 0x202; // TODO: WEEK2-interrupt change me to 0x202
  return 0;
}
