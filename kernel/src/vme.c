#include "klib.h"
#include "vme.h"
#include "proc.h"

static TSS32 tss;

typedef union free_page {
  union free_page *next;
  char buf[PGSIZE];
} page_t;

page_t *free_page_list;

void init_gdt() {
  static SegDesc gdt[NR_SEG];
  gdt[SEG_KCODE] = SEG32(STA_X | STA_R,   0,     0xffffffff, DPL_KERN);
  gdt[SEG_KDATA] = SEG32(STA_W,           0,     0xffffffff, DPL_KERN);
  gdt[SEG_UCODE] = SEG32(STA_X | STA_R,   0,     0xffffffff, DPL_USER);
  gdt[SEG_UDATA] = SEG32(STA_W,           0,     0xffffffff, DPL_USER);
  gdt[SEG_TSS]   = SEG16(STS_T32A,     &tss,  sizeof(tss)-1, DPL_KERN);
  set_gdt(gdt, sizeof(gdt[0]) * NR_SEG);
  set_tr(KSEL(SEG_TSS));
}

void set_tss(uint32_t ss0, uint32_t esp0) {
  tss.ss0 = ss0;
  tss.esp0 = esp0;
}

static PT kpt[PHY_MEM / PT_SIZE] __attribute__((used));

// WEEK3-virtual-memory
static PD kpd;

void init_page() {
  extern char end;
  panic_on((size_t)(&end) >= KER_MEM - PGSIZE, "Kernel too big (MLE)");
  static_assert(sizeof(PTE) == 4, "PTE must be 4 bytes");
  static_assert(sizeof(PDE) == 4, "PDE must be 4 bytes");
  static_assert(sizeof(PT) == PGSIZE, "PT must be one page");
  static_assert(sizeof(PD) == PGSIZE, "PD must be one page");


  // WEEK3-virtual-memory: init kpd and kpt, identity mapping of [0 (or 4096), PHY_MEM)
  // TODO();
  /*
      具体地，把kpd的第i个PDE对应到kpt[i]这个页表（可以使用MAKE_PDE这个宏，注意等号左边必须是一个PDE的val字段，宏第一个参数必须是页表的地址），
    权限设成1或者3都行（毕竟内核态不检查R/W位）……7也勉强行吧，虽然不太建议。
      然后，kpt[i]这个页表的第j个PTE（注意一个页表有NR_PTE即1024个PTE），
    其对应的虚拟页的“页目录号”是i（因为kpd的第i个PDE指向kpt[i]这个页表），
    “页表号”自然是j，所以虚拟页的地址是(i << DIR_SHIFT) | (j << TBL_SHIFT)，而因为我们要建立的是恒等映射，
    因此这个PTE要指向的物理页的地址也是这个（可以使用MAKE_PTE这个宏）。
      在初始化好kpd和kpt之后，把kpt[0]这个页表的第0个PTE清零了，这是为什么呢？
      这么做其实是取消了第0虚拟页[0, 4096)这块内存的映射。因为我们后面都不会访问这个范围的内存，
    所以取消掉映射不会对我们的OS造成影响，反而方便我们能更方便地发现访问空指针这一常见bug——因为第0虚拟页没有对应的物理页，
    解空指针会直接抛出页错误，而不会让执行流继续下去。
  */
  for (int i = 0; i < PHY_MEM / PT_SIZE; i++) {
    kpd.pde[i].val = MAKE_PDE(&kpt[i], PTE_P | PTE_W);
    for (int j = 0; j < NR_PTE; j++) {
      kpt[i].pte[j].val = MAKE_PTE((void*)((i << DIR_SHIFT) | (j << TBL_SHIFT)), PTE_P | PTE_W);
    }
  }
  kpt[0].pte[0].val = 0;
  set_cr3(&kpd);
  set_cr0(get_cr0() | CR0_PG);

  // WEEK3-virtual-memory: init free memory at [KER_MEM, PHY_MEM), a heap for kernel
  /*
    我们只需要在init_page里把空闲页（[KER_MEM, PHY_MEM)之间的物理页）都加入free_page_list这个链表，即可完成对这个数据结构的初始化
  */
  // TODO();
  free_page_list =  (void*)(KER_MEM);

  // free_page_list = NULL;
  // for (size_t pa = KER_MEM; pa + PGSIZE <= PHY_MEM; pa += PGSIZE) {
  //   page_t *page = (page_t*)pa;
  //   page->next = free_page_list;
  //   free_page_list = page;
  // }
  
  // page_t* p = free_page_list;
  // while (p) {
  //   printf("free page: %p\n", p);
  //   p = p->next;
  // } 
}

void *kalloc() {
  // WEEK3-virtual-memory: alloc a page from kernel heap, abort when heap empty
  // // TODO();
  // if (free_page_list == NULL) {
  //   panic("out of memory");
  // }
  // page_t *page = free_page_list;
  // // printf("free_page_list: %p\n, next: %p\n", free_page_list, free_page_list ? free_page_list->next : NULL);
  // free_page_list = free_page_list->next;
  // // printf("kalloc: %p\n", page);
  // return (void*)page;
  if ((size_t)free_page_list >= PHY_MEM) {
    panic("out of memory");
  }
  memset(free_page_list, 0, PGSIZE);
  free_page_list = (void*)((size_t)free_page_list + PGSIZE);
  return (void*)((size_t)free_page_list - PGSIZE);
}

void kfree(void *ptr) {
  // WEEK3-virtual-memory: free a page to kernel heap
  // you can just do nothing :)
  // TODO();

  // page_t *page = (page_t*)ptr;
  // page->next = free_page_list;
  // free_page_list = page;
}

PD *vm_alloc() {
  // WEEK3-virtual-memory: alloc a new pgdir, map memory under PHY_MEM identityly
  /*
      返回一个用户页目录，并映射[0, PHY_MEM)的恒等映射
      先用kalloc申请一页作为页目录，然后可以利用已经做好映射的kpt，
    把前32个PDE对应到kpt的32个页表上（类似初始化kpd那块代码，这部分内存是给内核用的，因此权限设为1或3比较好，当然5和7也行），
    其余PDE清零。
  */
  // TODO();、
  PD *pgdir = (PD*)kalloc();
  for (int i = 0; i < PHY_MEM / PT_SIZE; i++)
    pgdir->pde[i].val = MAKE_PDE(&kpt[i], PTE_P | PTE_W);
  for (int i = PHY_MEM / PT_SIZE; i < NR_PDE; i++)
    pgdir->pde[i].val = 0;
  return pgdir;
}

void vm_teardown(PD *pgdir) {
  // WEEK3-virtual-memory: free all pages mapping above PHY_MEM in pgdir, then free itself
  // you can just do nothing :)
  //TODO();
  /*
      把pgdir这一页目录下下辖的所有页表，和所映射到的所有物理页全部kfree。
      但是，前32个PDE对应的页表（即kpt）及其映射的物理页（即[0, PHY_MEM)）不要kfree，
    因为它们不是kalloc出来的（你可以认为除了这些页表和物理页之外，其余页表和物理页都是kalloc出来的）
      最后，kfree掉pgdir，因为它也是kalloc出来的。
  */

  // for (int i = PHY_MEM / PT_SIZE; i < NR_PDE; i++) {
  //   if (pgdir->pde[i].val) {
  //     PT *pt = (PT*)PDE2PT(pgdir->pde[i]);
  //     for (int j = 0; j < NR_PTE; j++) {
  //       if (pt->pte[j].val) {
  //         void *page = (void*)PTE2PG(pt->pte[j]);
  //         kfree(page);
  //       }
  //     }
  //     kfree(pt);      
  //   }
  // }
  // kfree(pgdir);
}

PD *vm_curr() {
  return (PD*)PAGE_DOWN(get_cr3());
}

PTE *vm_walkpte(PD *pgdir, size_t va, int prot) {
  // WEEK3-virtual-memory: return the pointer of PTE which match va
  // if not exist (PDE of va is empty) and prot&1, alloc PT and fill the PDE
  // if not exist (PDE of va is empty) and !(prot&1), return NULL
  // remember to let pde's prot |= prot, but not pte
  assert((prot & ~7) == 0);
  // TODO();
  /*
    返回pgdir这一页目录下，指向va这一虚拟地址对应的PTE的指针（怎么找在前面教过你们了哦）
    可以认为va一定不低于PHY_MEM（即它对应的页表和物理页如果存在一定是kalloc出来的）
    如果对应PTE不存在（因为对应PDE的有效位是0），如果prot不是0，那么就kalloc一页作为页表（记得这一页要清零），
  用prot作为权限设置这个PDE（可以用MAKE_PDE这个宏），然后再返回指向对应PTE的指针（但不用再设置PTE，直接返回指向它的指针即可）
    如果对应的PTE不存在且prot是0，直接返回NULL
    如果你打算实现比较完整的权限机制，在prot不是0的情况下，还要将PDE的标志位和prot按位相或（即pde->val |= prot，注意不是PTE），
  打算偷懒就可以不用管了，因为有效的PDE的标志位一定是7
    注意这个函数的返回值可能是NULL（仅当prot为0时），可能指向无效的PTE（有效位为0），可能指向有效的PTE；前两种表示这个地址并没有在pgdir这一页目录上被映射
  */
  PDE *pde = &pgdir->pde[ADDR2DIR(va)];
  if(pde->present == 0){
    if(prot!=0){
      PT *pt = (PT*)kalloc();
      pde->val = MAKE_PDE(pt, prot);
      return &pt->pte[ADDR2OFF(va)];
    }else{
      return NULL;
    }
  }

  PTE *pte = &PDE2PT(*pde)->pte[ADDR2OFF(va)];
  return pte;
}

void *vm_walk(PD *pgdir, size_t va, int prot) {
  // WEEK3-virtual-memory: translate va to pa
  // if prot&1 and prot voilation ((pte->val & prot & 7) != prot), call vm_pgfault
  // if va is not mapped and !(prot&1), return NULL
  /*
    返回pgdir这一页目录下，va这一虚拟地址对应的物理地址，如果没有被映射返回NULL。
    可以认为va一定不低于PHY_MEM（即它对应的页表和物理页如果存在一定是kalloc出来的）
    可以通过调用vm_walkpte来实现。
    如果你不打算实现完整的权限机制，这个函数基本没什么用，因为只要切换一下页目录我们就可以直接访问va对应的内存，可以不实现。
  */
  // TODO();
  PTE *pte = vm_walkpte(pgdir, va, prot);
  if (pte == NULL) return NULL;
  if (!(pte->val & PTE_P)) return NULL;
  if ((prot & 7) && ((pte->val & prot & 7) != (prot & 7))) {
    printf("vm_walk: prot violation for va = 0x%p, pte->val = 0x%p, prot = 0x%p\n", va, pte->val, prot);
    vm_pgfault(va, 0);
  }
  return (void*)((uint32_t)PTE2PG(*pte) | ADDR2OFF(va));
}

void vm_map(PD *pgdir, size_t va, size_t len, int prot) {
  // WEEK3-virtual-memory: map [PAGE_DOWN(va), PAGE_UP(va+len)) at pgdir, with prot
  // if have already mapped pages, just let pte->prot |= prot
  assert(prot & PTE_P);
  assert((prot & ~7) == 0);
  size_t start = PAGE_DOWN(va);
  size_t end = PAGE_UP(va + len);
  assert(end >= start);

  /*
      在pgdir这一页目录下，添加虚拟地址[PAGE_DOWN(va), PAGE_UP(va+len))这一范围的映射，对应物理页通过调用kalloc分配，
    要求设置这些页的权限为prot。
      可以认为va一定不低于PHY_MEM（即它对应的页表和物理页如果存在一定是kalloc出来的）
      可以通过遍历[PAGE_DOWN(va), PAGE_UP(va+len))这一范围内所有虚拟页，调用vm_walkpte获取对应的PTE，再用MAKE_PTE这个宏设置映射。
      注意，发现其中包含已经被映射的虚拟页的时候，如果你不打算实现完整的权限机制，可以直接忽略（因为有效的PTE的标志位一定是7），
    否则还需记得将对应PTE的标志位和prot按位相或（即pte->val |= prot），PDE的标志位可以交给vm_walkpte这个函数设置。
  */
  // TODO();
  for (size_t a = start; a < end; a += PGSIZE) {
    PTE *pte = vm_walkpte(pgdir, a, prot);
    if (pte == NULL) {
      // printf("vm_map: vm_walkpte returned NULL for va = 0x%p\n", a);
      panic("vm_map: vm_walkpte returned NULL");
    }
    if(pte->present == 0){
      void *page = kalloc();
      pte->val = MAKE_PTE(page, prot);
    } else {
      pte->val |= prot;
    }
  }
}

void vm_unmap(PD *pgdir, size_t va, size_t len) {
  // WEEK3-virtual-memory: unmap and free [va, va+len) at pgdir
  // you can just do nothing :)
  //assert(ADDR2OFF(va) == 0);
  //assert(ADDR2OFF(len) == 0);
  //TODO();
  /*
    在pgdir这一页目录下，取消[va, va+len)这一范围的映射，并且kfree掉它们映射的物理页。
    可以认为va一定不低于PHY_MEM（即它对应的页表和物理页如果存在一定是kalloc出来的），同时va和len一定是按页对齐的。
    如果其中包含没有被映射的虚拟页，直接略过即可。
    当然，正如同你可以不实现kfree一样，你也可以不实现这个函数。
    如果你打算实现这个函数，当pgdir为vm_curr()时，函数的末尾需要加一句set_cr3(vm_curr())冲刷TLB，否则可能有奇怪的bug！
  */

  // size_t start = va;
  // size_t end = va + len;
  // assert(end >= start);
  // for (size_t a = start; a < end; a += PGSIZE) {
  //   PTE *pte = vm_walkpte(pgdir, a, 0);
  //   if (pte && (pte->val & PTE_P)) {
  //     void *page = (void*)PTE2PG(*pte);
  //     kfree(page);
  //     pte->val = 0;
  //   }
  // }
  // if (pgdir == vm_curr()) {
  //   set_cr3(vm_curr());
  // }
}

void vm_copycurr(PD *pgdir) {
  // WEEK4-process-api: copy memory mapped in curr pd to pgdir
  TODO();
}

void vm_pgfault(size_t va, int errcode) {
  printf("pagefault @ 0x%p, errcode = %d\n", va, errcode);
  panic("pgfault");
}

// For WEEK12-network
void *mmio_map_region(uint32_t pa, uint32_t size){ 
  // WEEK12-network
  // Reserve size bytes in the DEVSPACE region. 
  // Return the base of the reserved region.  size does *not*
  // have to be multiple of PGSIZE. 
  return (void*)pa;
}
