#include "klib.h"
#include "cte.h"
#include "vme.h"
#include "proc.h"

#define PROC_NUM 64

static __attribute__((used)) int next_pid = 1;

proc_t pcb[PROC_NUM];
static proc_t *curr = &pcb[0];

void init_proc() {
  // WEEK1: init proc status
  /*
    将pcb[0]的status设置为RUNNING
  */
  pcb[0].status = RUNNING;

  // WEEK2: add ctx and kstack for interruption
    /*
    对于内核进程，首先在init_proc中初始化pcb[0].kstack = (void *)(KER_MEM - PGSIZE);，
    也即使用内核进程物理空间的最高4096个byte作为内核栈。
    然后将ctx指向kstack中的ctx。
    */
  pcb[0].kstack = (kstack_t *)(KER_MEM - PGSIZE);
  pcb[0].ctx = &pcb[0].kstack->ctx;
  // WEEK3: add pgdir
  pcb[0].pgdir = vm_curr();
  // WEEK5: semaphore
  // TODO();
  // Lab2-1, set status and pgdir
  // Lab2-4, init zombie_sem
  // Lab3-2, set cwd
}

proc_t *proc_alloc() {
  // WEEK1: alloc a new proc, find a unused pcb from pcb[1..PROC_NUM-1], return NULL if no such one
  /*
  这个函数是用来从pcb中找一个空闲（status==UNUSED）的PCB，然后做一些基本的初始化再返回指向它的指针。
  找空闲PCB直接采用遍历整个pcb的方法即可，因为pcb[0]上面说了对应操作系统启动时的”内核进程“，所以可以从pcb[1]开始遍历，如果没有空闲的PCB，直接返回NULL。
  找到之后对其进行一些初始化，注意由于PCB可能会被回收后重复利用，因此你不能假设你找到的PCB的所有成员都有初值0，最好事无巨细地初始化其所有成员。
  我们定义了一个全局变量next_pid，代表下一个进程的PID，所以你找到的这个PCB的pid应该设为它，然后自增next_pid（按照规范PID是具有最大值的，比如Linux是32767，达到了这个值的下一个PID应该回到1，不过我们这个玩具OS并不会创造那么多进程，所以你只自增也没事）。
  然后status设为UNINIT，代表这个PCB不是空的，但因为没有初始化完毕所以不能执行对应的进程。
  在未来，我们可能会给PCB增加更多的成员，届时你需要修改这个函数以初始化新的成员。
  既然有分配，那么就需要有进程的回收，不过既然我们现在还没有实现啥需要分配的资源，这个回收的函数proc_free就暂时放着好了，后面再写。
  */
  for (int i = 1; i < PROC_NUM; i++) {
    if (pcb[i].status == UNUSED) {
      pcb[i].pid = next_pid++;
      pcb[i].status = UNINIT;
      /*
        TODO: 可能的其它初始化
      */
        /*
          WEEK2: 对于proc_alloc这个函数，也需要初始化它的ctx与kstack。
          这里我们假设此时用户进程使用的栈在kernel栈的下4096个字节，也就是(kstack_t *)(KER_MEM - 2 * PGSIZE)。
        */
        // pcb[i].kstack = (kstack_t *)(KER_MEM - 2 * PGSIZE);
        /*
          WEEK3: 这里我们需要用kalloc为每一个进程分配独立的内核栈。
        */
        pcb[i].kstack = (kstack_t *)kalloc();
        pcb[i].ctx = &pcb[i].kstack->ctx;
        /*
          WEEK3: 初始化pgdir
        */
        pcb[i].pgdir = vm_alloc();
        pcb[i].brk = 0;
      return &pcb[i];
    }
  }
  return NULL;
}

void proc_free(proc_t *proc) {
  // WEEK3-virtual-memory: free proc's pgdir and kstack and mark it UNUSED

  TODO();
}

proc_t *proc_curr() {
  return curr;
}

void proc_run(proc_t *proc) {
  // // WEEK1: start os
  // proc->status = RUNNING;
  // curr = proc;
  // // ((void(*)())curr->entry)();
  // set_tss(KSEL(SEG_KDATA), (uint32_t)STACK_TOP(proc->kstack));
  // irq_iret(proc->ctx);

  // WEEK3: virtual memory
  proc->status = RUNNING;
  curr = proc;
  set_cr3(proc->pgdir);
  set_tss(KSEL(SEG_KDATA), (uint32_t)STACK_TOP(proc->kstack));
  irq_iret(proc->ctx);
}

void proc_addready(proc_t *proc) {
  // WEEK4-process-api: mark proc READY
  TODO();
}

void proc_yield() {
  // WEEK4-process-api: mark curr proc READY, then int $0x81
  curr->status = READY;
  INT(0x81);
}

void proc_copycurr(proc_t *proc) {
  // WEEK4-process-api: copy curr proc
  // WEEK5-semaphore: dup opened usems
  // Lab3-1: dup opened files
  // Lab3-2: dup cwd
  // TODO();
}

void proc_makezombie(proc_t *proc, int exitcode) {
  // WEEK4-process-api: mark proc ZOMBIE and record exitcode, set children's parent to NULL

  // WEEK5-semaphore: release parent's semaphore

  // Lab3-1: close opened files
  // Lab3-2: close cwd
  TODO();
}

proc_t *proc_findzombie(proc_t *proc) {
  // WEEK4-process-api: find a ZOMBIE whose parent is proc, return NULL if none
  TODO();
}

void proc_block() {
  // WEEK4-process-api: mark curr proc BLOCKED, then int $0x81
  curr->status = BLOCKED;
  INT(0x81);
}

int proc_allocusem(proc_t *proc) {
  // WEEK5: find a free slot in proc->usems, return its index, or -1 if none
  TODO();
}

usem_t *proc_getusem(proc_t *proc, int sem_id) {
  // WEEK5: return proc->usems[sem_id], or NULL if sem_id out of bound
  TODO();
}

int proc_allocfile(proc_t *proc) {
  // Lab3-1: find a free slot in proc->files, return its index, or -1 if none
  TODO();
}

file_t *proc_getfile(proc_t *proc, int fd) {
  // Lab3-1: return proc->files[fd], or NULL if fd out of bound
  TODO();
}

void schedule(Context *ctx) {
  // WEEK4-process-api: save ctx to curr->ctx, then find a READY proc and run it
  TODO();
}
