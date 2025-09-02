#include "boot.h"
#include <assert.h>

// DO NOT DEFINE ANY NON-LOCAL VARIBLE!

void load_kernel() {
  // comment us in WEEK-1-os-start.
  // char hello[] = {'\n', 'h', 'e', 'l', 'l', 'o', '\n', 0};
  // putstr(hello);
  // while (1) ;
  // remove both lines above before write codes below
  Elf32_Ehdr *elf = (void *)0x8000;
  copy_from_disk(elf, 255 * SECTSIZE, SECTSIZE);
  Elf32_Phdr *ph, *eph;
  ph = (void*)((uint32_t)elf + elf->e_phoff);
  eph = ph + elf->e_phnum;
  for (; ph < eph; ph++) {
    if (ph->p_type == PT_LOAD) {
      // TODO: Week 1, Load kernel and jump
      /*

      读入位于ELF文件最开始位置（偏移量为0）处的ELF头，并根据其中的值e_phoff定位程序头表在ELF文件中的位置； 
      顺序扫描程序头表中的每一个表项，遇到需要装载的表项时，根据表项描述的内容将相应的数据拷贝到内存相应位置。
      对于类型为PT_LOAD类型的表项，我们需要对其进行装载。
      装载过程可以简述为，对于p_type == PT_LOAD的表项，
      将ELF文件中起始于p_offset，大小为p_filesz字节的数据拷贝到内存中起始于p_vaddr的位置，
      并将内存中剩余的p_memsz - p_filesz字节的内容清零。
      另外我们在boot.h里提供了memcpy和memset两个辅助函数，可以直接使用。
      加载的时候一定要注意p_offset是相对于哪里的偏移量，此外一定要小心指针加法。
      */
      // TODO();
      memcpy((void *)ph->p_vaddr, (void *)elf + ph->p_offset, ph->p_filesz);
      if (ph->p_memsz > ph->p_filesz) {
        memset((void *)ph->p_vaddr + ph->p_filesz, 0, ph->p_memsz - ph->p_filesz);
      }
    }
  }
  uint32_t entry = elf->e_entry; // change me in WEEK1-os-start
  ((void(*)())entry)();
}
