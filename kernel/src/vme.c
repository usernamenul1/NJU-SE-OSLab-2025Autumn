#include "klib.h"
#include "vme.h"
#include "proc.h"
#include "x86/memory.h"
#include <string.h>

static TSS32 tss;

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
static PD kpd;

typedef union free_page {
  union free_page *next;
  char buf[PGSIZE];
} page_t;

page_t *free_page_list;

// WEEK3-virtual-memory

void init_page() {
  extern char end;
  panic_on((size_t)(&end) >= KER_MEM - PGSIZE, "Kernel too big (MLE)");
  static_assert(sizeof(PTE) == 4, "PTE must be 4 bytes");
  static_assert(sizeof(PDE) == 4, "PDE must be 4 bytes");
  static_assert(sizeof(PT) == PGSIZE, "PT must be one page");
  static_assert(sizeof(PD) == PGSIZE, "PD must be one page");


  // WEEK3-virtual-memory: init kpd and kpt, identity mapping of [0 (or 4096), PHY_MEM)
  // TODO();
  for(int i = 0; i < PHY_MEM / PT_SIZE; i++) {
    kpd.pde[i].val = MAKE_PDE(&kpt[i], PTE_P | PTE_W);
    for(int j = 0; j < NR_PTE; j++) {
      kpt[i].pte[j].val = MAKE_PTE((i << DIR_SHIFT) | (j << TBL_SHIFT), PTE_P | PTE_W);
    }
  }
  kpt[0].pte[0].val = 0;
  set_cr3(&kpd);
  set_cr0(get_cr0() | CR0_PG);


  // WEEK3-virtual-memory: init free memory at [KER_MEM, PHY_MEM), a heap for kernel
  // TODO();
  free_page_list = (void*) PHY_MEM - PGSIZE;
  for(size_t addr = PHY_MEM - PGSIZE; addr >= KER_MEM; addr -= PGSIZE) {
    page_t *page = (page_t*)addr;
    page->next = free_page_list;
    free_page_list = page;
  }
}

void *kalloc() {
  // WEEK3-virtual-memory: alloc a page from kernel heap, abort when heap empty
  // TODO();
  if(free_page_list==NULL || (uint32_t)free_page_list>=PHY_MEM) panic("out of memory");
  page_t *page=free_page_list;
  free_page_list = free_page_list->next;
  memset(page,0,PGSIZE);
  return page;
}

void kfree(void *ptr) {
  // WEEK3-virtual-memory: free a page to kernel heap
  // you can just do nothing :)
  // TODO();
  if(ptr==NULL || (uint32_t)ptr< KER_MEM || (uint32_t)ptr>=PHY_MEM) panic("kfree");
  page_t *page=(page_t*)ptr;
  page->next=free_page_list;
  free_page_list=page;
}

PD *vm_alloc() {
  // WEEK3-virtual-memory: alloc a new pgdir, map memory under PHY_MEM identityly
  // TODO();
  PD *pgdir = (PD*)kalloc();
  if(!pgdir) return NULL;
  for(int i=0; i < PHY_MEM / PT_SIZE; ++i){
    pgdir->pde[i].val=MAKE_PDE(&kpt[i], PTE_P | PTE_W);
  }
  for(int i=PHY_MEM / PT_SIZE;i<NR_PDE;++i)
    pgdir->pde[i].val=0;
  return pgdir;
}

void vm_teardown(PD *pgdir) {
  // WEEK3-virtual-memory: free all pages mapping above PHY_MEM in pgdir, then free itself
  // you can just do nothing :)
  //TODO();
  //把pgdir这一页目录下下辖的所有页表，和所映射到的所有物理页全部kfree。
// 但是，前32个PDE对应的页表（即kpt）及其映射的物理页（即[0, PHY_MEM)）不要kfree，因为它们不是kalloc出来的（你可以认为除了这些页表和物理页之外，其余页表和物理页都是kalloc出来的）
// 最后，kfree掉pgdir，因为它也是kalloc出来的。
  for(int i=PHY_MEM / PT_SIZE;i<NR_PDE;++i){
    PDE pde=pgdir->pde[i];
    if(pde.present){
      PT *pt=PDE2PT(pde);
      for(int j=0;j<NR_PTE;++j){
        PTE pte=pt->pte[j];
        if(pte.present){
          kfree(PTE2PG(pte));
        }
      }
      kfree(pt);
    }
  }
  kfree(pgdir);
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
  PDE *pde = &pgdir->pde[ADDR2DIR(va)];
  if(pde->present == 0){
    if(prot != 0) {
      PT *pt = (PT*)kalloc();
      memset(pt, 0, sizeof(PT));
      pde->val = MAKE_PDE(pt, prot);
      return &pt->pte[ADDR2TBL(va)];
    }
    return NULL;
  }
  PT *pt = PDE2PT(*pde);
  return &pt->pte[ADDR2TBL(va)];
}

void *vm_walk(PD *pgdir, size_t va, int prot) {
  // WEEK3-virtual-memory: translate va to pa
  // if prot&1 and prot voilation ((pte->val & prot & 7) != prot), call vm_pgfault
  // if va is not mapped and !(prot&1), return NULL
  // TODO();

  PTE* pte=vm_walkpte(pgdir,va,prot);
  void *page = PTE2PG(*pte); 
  void *pa = (void*)((uint32_t)page | ADDR2OFF(va));
  return pa;
}

void vm_map(PD *pgdir, size_t va, size_t len, int prot) {
  // WEEK3-virtual-memory: map [PAGE_DOWN(va), PAGE_UP(va+len)) at pgdir, with prot
  // if have already mapped pages, just let pte->prot |= prot
  assert(prot & PTE_P);
  assert((prot & ~7) == 0);
  size_t start = PAGE_DOWN(va);
  size_t end = PAGE_UP(va + len);
  assert(end >= start);

  for(size_t addr = start; addr < end; addr += PGSIZE) {
    PTE *pte = vm_walkpte(pgdir, addr, prot);
    if(!pte) panic("vm_map: out of memory");
    if(pte->present == 0){
      void *page = kalloc();
      pte->val = MAKE_PTE((size_t)page, prot);
    } else {
      pte->val |= prot;
    }
  }
  // TODO();
}

void vm_unmap(PD *pgdir, size_t va, size_t len) {
  // WEEK3-virtual-memory: unmap and free [va, va+len) at pgdir
  // you can just do nothing :)
  //assert(ADDR2OFF(va) == 0);
  //assert(ADDR2OFF(len) == 0);
  //TODO();

  //在pgdir这一页目录下，取消[va, va+len)这一范围的映射，并且kfree掉它们映射的物理页。
  // 可以认为va一定不低于PHY_MEM（即它对应的页表和物理页如果存在一定是kalloc出来的），同时va和len一定是按页对齐的。
  // 如果其中包含没有被映射的虚拟页，直接略过即可。
  // 当然，正如同你可以不实现kfree一样，你也可以不实现这个函数。
  // 如果你打算实现这个函数，当pgdir为vm_curr()时，函数的末尾需要加一句set_cr3(vm_curr())冲刷TLB，否则可能有奇怪的bug！

  size_t start = PAGE_DOWN(va);
  size_t end = PAGE_UP(va + len);
  assert(end >= start);
  for(size_t addr = start; addr < end; addr += PGSIZE) {
    PTE *pte = vm_walkpte(pgdir, addr, 0);
    if(!pte) continue;
    if(pte->present == 1){
      kfree(PTE2PG(*pte));
      pte->val = 0;
    }
  }
  if(pgdir == vm_curr()) set_cr3(vm_curr());
}

void vm_copycurr(PD *pgdir) {
  // WEEK4-process-api: copy memory mapped in curr pd to pgdir
  // TODO();
  /*
      因为我们的用户程序用的虚拟地址空间在PHY_MEM以上，而栈在USR_MEM以下，
    所以用户程序的虚拟地址空间范围是[PHY_MEM, USR_MEM)，
    你只需要遍历这个范围内的虚拟页，用vm_walkpte尝试在当前页目录中找这个虚拟页对应的PTE，
    如果PTE存在且有效的话（即这个虚拟地址在当前页目录中存在映射），
    代表这一页需要复制并在pgdir中添加映射。
      复制的时候，首先调用vm_map添加这一虚拟页在pgdir中的映射，
    然后用vm_walk或vm_walkpte查出其在pgdir中映射到的物理页，
    接着调用memcpy把原来虚拟页的内容复制到这一新物理页即可，
    注意这一页在当前页目录中的权限和在pgdir中的权限应该一致。
  */
  for(size_t addr = PHY_MEM; addr < USR_MEM; addr += PGSIZE) {
    PTE *old_pte = vm_walkpte(vm_curr(), addr, 7);
    if(old_pte && old_pte->present == 1){
      int prot = old_pte->val & 7;
      vm_map(pgdir, addr, PGSIZE, prot);
      PTE *new_pte = vm_walkpte(pgdir, addr, 7);
      memcpy(PTE2PG(*new_pte), PTE2PG(*old_pte), PGSIZE);
    }
  }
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
