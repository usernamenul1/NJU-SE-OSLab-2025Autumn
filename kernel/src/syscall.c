#include "klib.h"
#include "cte.h"
#include "lib.h"
#include "sysnum.h"
#include "vme.h"
#include "serial.h"
#include "loader.h"
#include "proc.h"
#include "timer.h"
#include "file.h"
#include "x86/memory.h"

typedef int (*syshandle_t)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t);

extern void *syscall_handle[NR_SYS];

void do_syscall(Context *ctx) {
  // TODO: WEEK2-interrupt call specific syscall handle and set ctx register
  int sysnum = ctx->eax;
  uint32_t arg1 = ctx->ebx;
  uint32_t arg2 = ctx->ecx;
  uint32_t arg3 = ctx->edx;
  uint32_t arg4 = ctx->esi;
  uint32_t arg5 = ctx->edi;
  int res;
  if (sysnum < 0 || sysnum >= NR_SYS) {
    res = -1;
  } else {
    res = ((syshandle_t)(syscall_handle[sysnum]))(arg1, arg2, arg3, arg4, arg5);
  }
  ctx->eax = res;
}

int sys_write(int fd, const void *buf, size_t count) {
  // TODO: rewrite me at Lab3-1
  return serial_write(buf, count);
}

int sys_read(int fd, void *buf, size_t count) {
  // TODO: rewrite me at Lab3-1
  return serial_read(buf, count);
}

int sys_brk(void *addr) {
  // TODO: WEEK3-virtual-memory
  proc_t * proc = proc_curr();// uncomment me in WEEK3-virtual-memory
  size_t brk = proc->brk; // rewrite me
  size_t new_brk = PAGE_UP(addr); // rewrite me
  if (brk == 0) {
    proc_curr()->brk = new_brk; // uncomment me in WEEK3-virtual-memory
  } else if (new_brk > brk) {
    // TODO();
    vm_map(vm_curr(), brk, new_brk - brk, PTE_P | PTE_W | PTE_U);
    proc->brk = new_brk;
  } else if (new_brk < brk) {
    // can just do nothing
    // recover memory, Lab 1 extend
    // TODO();
    // for(size_t addr = PAGE_UP(new_brk); addr < PAGE_UP(brk); addr += PGSIZE) {
    //   PTE *pte = vm_walkpte(vm_curr(), addr, 0);
    //   if(pte && pte->present) {
    //     kfree(PTE2PG(*pte));
    //     pte->val = 0;
    //   }
    // }
    // proc->brk = new_brk;
  }
  return 0;
}

void sys_sleep(int ticks) {
  // TODO(); // WEEK2-interrupt
  uint32_t beg_tick = get_tick();
  while(get_tick() - beg_tick <= ticks){
    /*
      只需要一开始get_tick获取一下当前系统时间，然后一直等到ticks刻过去即可。
      至于怎么等——和前面getchar一样，循环判断现在的系统时间是不是比开始时过去了ticks刻，
      如果没有，就sti(); hlt(); cli();三连等中断睡大觉就行了。
    */
    // sti(); hlt(); cli(); // change to me in WEEK2-interrupt
    proc_yield(); // change to me in WEEK4-process-api
    // thread_yield();
  }
  return;
}

int sys_exec(const char *path, char *const argv[]) {
  // TODO(); // WEEK2-interrupt, WEEK3-virtual-memory
  /*
      通过proc_t *proc = proc_curr();得到当前运行的进程，后面需要通过它的ctx中断上下文用于进入新的用户程序。
      接着调用load_user加载用户程序到新页目录并初始化中断上下文，如果load_user返回非0代表加载失败，
    把新页目录释放掉然后直接返回-1，代表exec失败，继续执行原程序。这个步骤的实现可以参考kernel/src/main.c里的init_user_and_go。
      如果load_user返回0，那么代表加载成功，接下来要执行的是新的程序，因此用irq_iret和前面定义的上下文通过返回中断来进入新用户程序即可。
      因为此时旧程序不会再被执行了，所以内核栈我们可以继续用现在的这个，不必更改。
  */
  PD *pgdir = vm_alloc();
  Context ctx;
  if(load_user(pgdir, &ctx, path, argv)!=0){
    // free page directory
    vm_teardown(pgdir);
    return -1;
  }
  proc_t *proc = proc_curr();
  proc->pgdir = pgdir;
  
  PD* oldpgdir = vm_curr();
  set_cr3(proc->pgdir);
  vm_teardown(oldpgdir);

  irq_iret(&ctx);
  // DEFAULT
  printf("sys_exec is not implemented yet.");
  while(1);
}

int sys_getpid() {
  // TODO(); // WEEK3-virtual-memory
  return proc_curr()->pid;
}

int sys_gettid() {
  TODO(); // Lab2-1
}

void sys_yield() {
  proc_yield();
}

int sys_fork() {
  // TODO(); // WEEK4-process-api
  /*
      fork系统调用对应的处理函数是kernel/src/syscall.c中的sys_fork函数，既然要创建新进程，所以首先就是proc_alloc一个PCB，如果没有空闲的PCB，代表fork失败，返回-1。
    如果找到了，就调用proc_copycurr复制当前进程的状态，然后调用proc_addready把这个子进程标记为READY使其可以被调度到，最后返回这个进程的PID作为父进程系统调用的返回值即可。
  */
  proc_t *child = proc_alloc();
  if(!child) return -1;
  proc_copycurr(child);
  proc_addready(child);
  return child->pid;
}

void sys_exit(int status) {
  TODO();
}

void sys_exit_group(int status) {
  // TODO();
  // WEEK4 process api
  proc_makezombie(proc_curr(), status);
  INT(0x81);
  assert(0); // should never reach here

  // while (1) proc_yield();
}

int sys_wait(int *status) {
  // TODO(); // WEEK4 process api
  /*
      在上一节我们给PCB加了个成员child_num表示孩子数，如果它为0，代表当前进程没有子进程，所以直接返回-1。
    然后就调用proc_findzombie找一个当前进程的子僵尸进程，如果返回NULL，代表当前进程的孩子都活着，
    那就等着呗——类似getchar等字符和sys_sleep等时间，干等不如调用proc_yield切换到别的进程，提高CPU利用率。
    找到了子僵尸进程，如果status不为NULL代表要把退出状态存进去，然后记录一下用于返回的子进程PID，
    再调用proc_free把这个给这个僵尸进程收尸——这个函数用于释放进程的页目录、内核栈和PCB，最后别忘了把自己的child_num减一。
  */
  proc_t *curr = proc_curr();
  if(curr->child_num == 0) return -1;

  // proc_t *zombie;

  sem_p(&curr->zombie_sem);
  proc_t *zombie;
  while((zombie = proc_findzombie(curr)) == NULL) {
    proc_yield();
  }
  if(status) *status = zombie->exit_code;
  int pid = zombie->pid;
  proc_free(zombie);
  curr->child_num--;
  return pid;

  // sys_sleep(250);
  // return 0;
}

int sys_sem_open(int value) {
  // TODO(); // WEEK5-semaphore
  proc_t *proc = proc_curr();
  int sem_id = proc_allocusem(proc);
  if (sem_id < 0) {
    return -1;
  }
  usem_t *usem = usem_alloc(value);
  if (!usem) {
    return -1;
  }
  proc->usems[sem_id] = usem;
  return sem_id;
}

int sys_sem_p(int sem_id) {
  // TODO(); // WEEK5-semaphore
  proc_t *proc = proc_curr();
  usem_t *usem = proc_getusem(proc, sem_id);
  if (!usem) {
    return -1;
  }
  sem_p(&usem->sem);
  return 0;
}

int sys_sem_v(int sem_id) {
  // TODO(); // WEEK5-semaphore
  proc_t *proc = proc_curr();
  usem_t *usem = proc_getusem(proc, sem_id);
  if (!usem) {
    return -1;
  }
  sem_v(&usem->sem);
  return 0;
}

int sys_sem_close(int sem_id) {
  // TODO(); // WEEK5-semaphore
  proc_t *proc = proc_curr();
  usem_t *usem = proc_getusem(proc, sem_id);
  if (!usem) {
    return -1;
  }
  usem_close(usem);
  proc->usems[sem_id] = NULL;
  return 0;
}

int sys_open(const char *path, int mode) {
  TODO(); // Lab3-1
}

int sys_close(int fd) {
  TODO(); // Lab3-1
}

int sys_dup(int fd) {
  TODO(); // Lab3-1
}

uint32_t sys_lseek(int fd, uint32_t off, int whence) {
  TODO(); // Lab3-1
}

int sys_fstat(int fd, struct stat *st) {
  TODO(); // Lab3-1
}

int sys_chdir(const char *path) {
  TODO(); // Lab3-2
}

int sys_unlink(const char *path) {
  return iremove(path);
}

// optional syscall

void *sys_mmap() {
  // TODO();
  /*
  对于sys_mmap，首先我们要在当前进程的页表中，在USR_MEM往上找一个空的虚拟页。理论上来讲USR_MEM ~ 0xffffffff的虚拟地址空间都可以拿来用作共享内存，但是实际在操作的时候如果上边界取到0xffffffff那么很容易出现32位整型数移除的情况。因此我们在实际操作中留一点余量，定上界为0xf0000000，将0xc0000000 ~ 0xf0000000的虚拟地址空间用作共享内存（你可以在kernel/include/x86/memory.h中定义#define VIR_MEM 0xf0000000方便后续的操作）。那么sys_mmap中分配共享内存的虚拟地址就是遍历USR_MEM ~ VIR_MEM，步长为PGSIZE（因为我们的内存总时按照页为单位分配的），找到一个空闲的页面记作mmap_va，用vm_map为这个地址分配物理内存，然后返回mmap_va即可。如果空闲页都用完了，那么mmap分配失败，返回NULL即可。
  */
  proc_t *proc = proc_curr();
  size_t mmap_va = USR_MEM;
  for(; mmap_va < VIR_MEM; mmap_va += PGSIZE) {
    PTE *pte = vm_walkpte(proc->pgdir, mmap_va, 0);
    if(!pte || pte->present == 0) {
      break;
    }
  }
  if(mmap_va == VIR_MEM) {
    return NULL;
  }
  vm_map(proc->pgdir, mmap_va, PGSIZE, PTE_P | PTE_W | PTE_U);
  return (void *)mmap_va;
}

void sys_munmap(void *addr) {
  // TODO();
  vm_unmap(proc_curr()->pgdir, (size_t)addr, PGSIZE);
}

int sys_clone(int (*entry)(void*), void *stack, void *arg, void (*ret_entry)(void)){
  TODO();
}

int sys_join(int tid, void **retval) {
  TODO();
}

int sys_detach(int tid) {
  TODO();
}

int sys_kill(int pid) {
  TODO();
}

int sys_cv_open() {
  // TODO();
  return sys_sem_open(0);
}

int sys_cv_wait(int cv_id, int sem_id) {
  // TODO();
  sys_sem_v(sem_id);
  sys_sem_p(cv_id);
  // sys_sem_p(sem_id);
  return 0;
}

int sys_cv_sig(int cv_id) {
  // TODO();
  return sys_sem_v(cv_id);
}

int sys_cv_sigall(int cv_id) {
  // TODO();
  proc_t *proc = proc_curr();
  usem_t *usem = proc_getusem(proc, cv_id);
  if (!usem) {
    return -1;
  }
  while (!list_empty(&usem->sem.wait_list)) {
    sem_v(&usem->sem);
  }
  return 0;
}

int sys_cv_close(int cv_id) {
  // TODO();
  return sys_sem_close(cv_id);
}

int sys_pipe(int fd[2]) {
  TODO();
}

int sys_mkfifo(const char *path, int mode){
  TODO();
}

int sys_link(const char *oldpath, const char *newpath) {
  TODO();
}

int sys_symlink(const char *oldpath, const char *newpath) {
  TODO();
}

void *syscall_handle[NR_SYS] = {
  [SYS_write] = sys_write,
  [SYS_read] = sys_read,
  [SYS_brk] = sys_brk,
  [SYS_sleep] = sys_sleep,
  [SYS_exec] = sys_exec,
  [SYS_getpid] = sys_getpid,
  [SYS_gettid] = sys_gettid,
  [SYS_yield] = sys_yield,
  [SYS_fork] = sys_fork,
  [SYS_exit] = sys_exit,
  [SYS_exit_group] = sys_exit_group,
  [SYS_wait] = sys_wait,
  [SYS_sem_open] = sys_sem_open,
  [SYS_sem_p] = sys_sem_p,
  [SYS_sem_v] = sys_sem_v,
  [SYS_sem_close] = sys_sem_close,
  [SYS_open] = sys_open,
  [SYS_close] = sys_close,
  [SYS_dup] = sys_dup,
  [SYS_lseek] = sys_lseek,
  [SYS_fstat] = sys_fstat,
  [SYS_chdir] = sys_chdir,
  [SYS_unlink] = sys_unlink,
  [SYS_mmap] = sys_mmap,
  [SYS_munmap] = sys_munmap,
  [SYS_clone] = sys_clone,
  [SYS_join] = sys_join,
  [SYS_detach] = sys_detach,
  [SYS_kill] = sys_kill,
  [SYS_cv_open] = sys_cv_open,
  [SYS_cv_wait] = sys_cv_wait,
  [SYS_cv_sig] = sys_cv_sig,
  [SYS_cv_sigall] = sys_cv_sigall,
  [SYS_cv_close] = sys_cv_close,
  [SYS_pipe] = sys_pipe,
  [SYS_mkfifo] = sys_mkfifo,
  [SYS_link] = sys_link,
  [SYS_symlink] = sys_symlink,
  // [SYS_spinlock_open] = sys_spinlock_open,
  // [SYS_spinlock_acquire] = sys_spinlock_acquire,
  // [SYS_spinlock_release] = sys_spinlock_release,
  // [SYS_spinlock_close] = sys_spinlock_close,
};
