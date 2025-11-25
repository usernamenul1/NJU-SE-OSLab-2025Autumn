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
  // return serial_write(buf, count);
  proc_t * proc = proc_curr()->group_leader;
  file_t * file = proc_getfile(proc, fd);
  if (!file) {
    return -1;
  }
  return fwrite(file, buf, count);
}

int sys_read(int fd, void *buf, size_t count) {
  // TODO: rewrite me at Lab3-1
  // return serial_read(buf, count);
  proc_t * proc = proc_curr()->group_leader;
  file_t * file = proc_getfile(proc, fd);
  if (!file) {
    return -1;
  }
  return fread(file, buf, count);
}

/*
线程负责并行任务的调度，而进程负责资源的分配与管理，线程共享进程中的资源，包括但不限于用户堆区brk，信号量usems等。我们规定进程的资源都在主线程group_leader的控制块中分配，因此这里需要修改sys_brk(在kernel/src/syscall.c中), proc_allocusem, proc_getusem（在kernel/src/proc.c中）。
*/
int sys_brk(void *addr) {
  // TODO: WEEK3-virtual-memory
  proc_t * proc = proc_curr()->group_leader;// uncomment me in WEEK3-virtual-memory
  size_t brk = proc->brk; // rewrite me
  size_t new_brk = PAGE_UP(addr); // rewrite me
  if (brk == 0) {
    proc->brk = new_brk; // uncomment me in WEEK3-virtual-memory
  } else if (new_brk > brk) {
    // TODO();
    vm_map(vm_curr(), brk, new_brk - brk, PTE_P | PTE_W | PTE_U);
    proc->brk = new_brk;
  } else if (new_brk < brk) {
    // TODO();
    // vm_unmap(vm_curr(), new_brk, brk - new_brk);
    proc->brk = new_brk;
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
  PD *pgdir = vm_alloc();
  Context ctx;
  if(load_user(pgdir, &ctx, path, argv)!=0){
    // free page directory
    vm_teardown(pgdir);
    return -1;
  }
  
  proc_t *proc = proc_curr();
  proc_t *main_thread = proc->group_leader;
  
  // 如果在非主线程上调用 exec,需要交换内核栈
  if (proc != main_thread) {
    // 交换内核栈,避免销毁正在使用的栈
    kstack_t *tmp_kstack = proc->kstack;
    proc->kstack = main_thread->kstack;
    main_thread->kstack = tmp_kstack;
    
    // 更新 ctx 指针
    proc->ctx = &proc->kstack->ctx;
    main_thread->ctx = &main_thread->kstack->ctx;
  }
  
  // 先切换到新页表,再销毁旧页表
  PD *oldpgdir = main_thread->pgdir;
  main_thread->pgdir = pgdir;
  set_cr3(pgdir);
  vm_teardown(oldpgdir);
  
  // 销毁所有非主线程
  proc_t *thread = main_thread->thread_group;
  while (thread) {
    proc_t *next_thread = thread->thread_group;
    thread_free(thread);
    thread = next_thread;
  }
  
  // 重置主线程的线程组信息
  main_thread->thread_group = NULL;
  main_thread->thread_num = 1;
  
  // 使用新的上下文运行程序
  irq_iret(&ctx);
  
  // DEFAULT
  printf("sys_exec is not implemented yet.");
  while(1);
}

int sys_getpid() {
  // TODO(); // WEEK3-virtual-memory
  return proc_curr()->tgid;
}

int sys_gettid() {
  // TODO(); // Lab2-1
  return proc_curr()->pid;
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
  // TODO();

  proc_t *proc = proc_curr();
  if(proc != proc->group_leader) {
    // 如果是被 detach 的线程
    if(proc->detached == 1) {
      // 从线程链表中删除该线程
      proc_t *main_thread = proc->group_leader;
      proc_t *prev = main_thread;
      proc_t *curr_thread = main_thread->thread_group;
      
      while(curr_thread != NULL) {
        if(curr_thread == proc) {
          // 找到了要删除的线程,从链表中移除
          prev->thread_group = curr_thread->thread_group;
          break;
        }
        prev = curr_thread;
        curr_thread = curr_thread->thread_group;
      }
      
      // 设置内核父进程
      proc_set_kernel_parent(proc);
      // 变成僵尸进程
      proc_makezombie(proc, status);
      main_thread->thread_num--;
      INT(0x81);
      return;
    }
    
    // 普通线程退出的原有逻辑
    proc->group_leader->thread_num--;
    proc_makezombie(proc, status);
    INT(0x81);
    return;
  }

  while (proc->thread_num > 1) {
    // printf("fuck!\n");
    proc_yield();
  }

  // 回收所有线程
  proc_t *thread = proc->group_leader->thread_group;
  while (thread) {
    proc_t *next_thread = thread->thread_group; // 保存下一个线程
    thread_free(thread); // 回收当前线程
    thread = next_thread; // 切换到下一个线程
  }
  // 回收主线程
  proc_makezombie(proc, status);
  INT(0x81);
}

void sys_exit_group(int status) {
  // TODO();
  // WEEK4 process api
  // proc_makezombie(proc_curr(), status);
  // INT(0x81);
  // assert(0); // should never reach here

  /*
    之前的实现直接调用proc_makezombie就可以了，但是现在我们还需要在结束进程前回收所有运行中的线程。
    通过thread_group维护的线程链表，由thread_free一一回收该进程包含的线程，
    最后再对主线程调用proc_makezombie回收进程即可。
  */

  // printf("fuckfuck\n");
  proc_t *proc = proc_curr()->group_leader;
  // 回收所有线程
  proc_t *thread = proc->thread_group;
  while (thread) {
    proc_t *next_thread = thread->thread_group; // 保存下一个线程
    thread_free(thread); // 回收当前线程
    proc->thread_num--;
    thread = next_thread; // 切换到下一个线程
  }
  // 回收主线程
  proc_makezombie(proc, status);
  INT(0x81);
  assert(0);
  // while (1) proc_yield();
}

int sys_wait(int *status) {
  // TODO(); // WEEK4 process api
  proc_t *curr = proc_curr()->group_leader;
  if(curr->child_num == 0) return -1;

  // proc_t *zombie;

  sem_p(&curr->zombie_sem);
  proc_t *zombie;
  while((zombie = proc_findzombie(curr)) == NULL) {
    // printf("fuck?\n");
    proc_yield();
  }
  if(status) *status = zombie->exit_code;
  int pid = zombie->pid;
  proc_free(zombie);
  curr->child_num--;
  return pid;
}

int sys_sem_open(int value) {
  // TODO(); // WEEK5-semaphore
  /*
    让线程能够在主线程上调用资源。
  */
  proc_t *proc = proc_curr()->group_leader;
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
  proc_t *proc = proc_curr()->group_leader;
  usem_t *usem = proc_getusem(proc, sem_id);
  if (!usem) {
    return -1;
  }
  sem_p(&usem->sem);
  return 0;
}

int sys_sem_v(int sem_id) {
  // TODO(); // WEEK5-semaphore
  proc_t *proc = proc_curr()->group_leader;
  usem_t *usem = proc_getusem(proc, sem_id);
  if (!usem) {
    return -1;
  }
  sem_v(&usem->sem);
  return 0;
}

int sys_sem_close(int sem_id) {
  // TODO(); // WEEK5-semaphore
  proc_t *proc = proc_curr()->group_leader;
  usem_t *usem = proc_getusem(proc, sem_id);
  if (!usem) {
    return -1;
  }
  usem_close(usem);
  proc->usems[sem_id] = NULL;
  return 0;
}

int sys_open(const char *path, int mode) {
  // TODO(); // Lab3-1
  proc_t *proc = proc_curr()->group_leader;
  int fd = proc_allocfile(proc);
  if (fd < 0) {
    return -1;
  }
  file_t *file = fopen(path, mode, 0);
  if (!file) {
    return -1;
  }
  proc->files[fd] = file;
  return fd;
}

int sys_close(int fd) {
  // TODO(); // Lab3-1
  proc_t *proc = proc_curr()->group_leader;
  file_t *file = proc_getfile(proc, fd);
  if (!file) {
    return -1;
  }
  fclose(file);
  proc->files[fd] = NULL;
  return 0;
}

int sys_dup(int fd) {
  // TODO(); // Lab3-1
  proc_t *proc = proc_curr()->group_leader;
  file_t *file = proc_getfile(proc, fd);
  if (!file) {
    return -1;
  }
  int new_fd = proc_allocfile(proc);
  if (new_fd < 0) {
    return -1;
  }
  proc->files[new_fd] = file;
  fdup(file);
  return new_fd;
}

uint32_t sys_lseek(int fd, uint32_t off, int whence) {
  // TODO(); // Lab3-1
  proc_t *proc = proc_curr()->group_leader;
  file_t *file = proc_getfile(proc, fd);
  return fseek(file, off, whence);
}

int sys_fstat(int fd, struct stat *st) {
  proc_t *proc = proc_curr()->group_leader;
  file_t *file = proc_getfile(proc, fd);
  if (!file) {
    return -1;
  }
  
  if (file->type == TYPE_FILE) {
    st->type = itype(file->inode);
    st->size = isize(file->inode);
    st->node = ino(file->inode);
  } else if (file->type == TYPE_DEV) {
    st->type = TYPE_DEV;
    st->size = 0;
    st->node = 0;
  } else if (file->type == TYPE_PIPE) {
    // 区分 FIFO 和普通 pipe
    if (file->inode != NULL) {
      // 这是 FIFO
      st->type = TYPE_FIFO;
      st->size = file->pipe->full;
      st->node = ino(file->inode);
    } else {
      // 这是普通 pipe
      st->type = TYPE_PIPE;
      st->size = file->pipe->full;
      st->node = 0;
    }
  }
  return 0;
}

int sys_chdir(const char *path) {
  // TODO(); // Lab3-2

  inode_t *ip = iopen(path, TYPE_NONE);
  if (!ip) {
    return -1;
  }
  if (itype(ip) != TYPE_DIR) {
    iclose(ip);
    return -1;
  }
  proc_t *proc = proc_curr()->group_leader;
  iclose(proc->cwd);
  proc->cwd = ip;
  return 0;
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
  // TODO();
  proc_t *proc = proc_curr();
  proc_t *thread = proc_alloc();
  if (!thread) {
    return -1;
  }
  vm_teardown(thread->pgdir);
  
  thread->tgid = proc->tgid;
  thread->group_leader = proc->group_leader;
  // 此时，应当将thread加入到线程链表末尾还是开头？
  thread->thread_group = proc->group_leader->thread_group;
  proc->group_leader->thread_group = thread;
  thread->parent = NULL;
  proc->group_leader->thread_num++;
  thread->pgdir = proc->pgdir;
  // 构造用户栈
  uint32_t *user_stack = (uint32_t *)stack;
  *(--user_stack) = (uint32_t)arg;               // 参数arg
  *(--user_stack) = (uint32_t)ret_entry;         // 返回地址
  // 构造中断上下文
  thread->ctx->eip = (uint32_t)entry;
  thread->ctx->esp = (uint32_t)user_stack;
  Context *ctx = thread->ctx;
  ctx->cs = USEL(SEG_UCODE);
  ctx->ds = USEL(SEG_UDATA);
  ctx->ss = USEL(SEG_UDATA);
  thread->ctx->eflags = 0x202;

  // 内核栈已经在proc_alloc中分配完成
  proc_addready(thread);
  return thread->pid;
}

int sys_join(int tid, void **retval) {
  // TODO();
  /*
  对应的处理函数在kernel/src/syscall.c的sys_join。join的调用者就是当前运行的线程，可以调用proc_curr得到；join的对象是tid对应的线程，可以用上面实现的pid2proc得到。
首先join的调用者不能是被join的对象，也就是说自己不能join自己。如果出现了自己join自己的情况，返回3，这在Linux中代表了ESRCH，意思是传入的线程ID不存在，查无此线程。
然后要查看join的目标，也就是tid对应的线程是否能够被join，即joinable是否为1，如果不是也返回3。
如果可以被join，需要将join的目标线程设置为不可被join，即joinable = 0，因为每个线程至多被join一次。
然后让当前线程P一下目标线程的join_sem, join_sem的初始值为0，此时当前线程就会等待目标线程。等到目标线程运行结束，需要修改kernel/src/proc.c中的proc_makezombie，在函数的最后V一下自己的join_sem，唤醒可能等待在它上面的线程。
等到目标线程结束唤醒当前线程，在sys_join的最后需要设置返回值retval。由于线程总会通过thread_exit退出，退出的状态记录在控制块的exit_code当中，所以如果retval不为NULL，将目标线程的exit_code赋值给retval指向的内存即可。
最后记得返回0，代表join成功了。
  */
  proc_t *curr = proc_curr();
  proc_t *target = pid2proc(tid);
  if (curr == target) {
    return 3;
  }
  if (!target || target->joinable == 0) {
    return 3;
  }
  target->joinable = 0;
  sem_p(&target->join_sem);
  if (retval) {
    *retval = (void *)target->exit_code;
  }
  return 0;
}

int sys_detach(int tid) {
  // TODO();
  return thread_detach(tid);
}

// int sys_kill(int pid) {
//   // TODO();
//   proc_t *proc = pid2proc(pid);
//   if (!proc) {
//     return -1;
//   }
//   /*
//   得到需要杀死的进程控制块之后，释放这个进程拥有的所有线程，再调用proc_makezombie即可。注意，与Linux对齐，被kill的进程返回值是9。最后，如果杀死的进程恰好是正在运行的进程，那么调用INT(0x81)调度其他进程来运行；否则直接返回0即可。
//    */

//   proc_t *main_thread = proc->group_leader;
//   // 回收所有线程
//   proc_t *thread = main_thread->thread_group;
//   while (thread) {
//     proc_t *next_thread = thread->thread_group; // 保存下一个线程
//     thread_free(thread); // 回收当前线程
//     main_thread->thread_num--;
//     thread = next_thread; // 切换到下一个线程
//   }
//   proc_makezombie(main_thread, 9);
//   if (proc_curr()->tgid == main_thread->tgid) {
//     INT(0x81);
//     return 0;
//   }
//   return 0;
// }

int sys_kill(int pid, int signo) {
  // TODO();
  proc_t *proc = pid2proc(pid);
  if (!proc) {
    return 3;
  }
  if(signo < 0 || signo >= SIGNAL_NUM) {
    return 22;
  }

  if (signo == SIGSTOP || signo == SIGCONT || signo == SIGKILL) {
    proc->sigaction[signo](signo, proc);
  } else {
    list_t *queue = &proc->sigpending_queue;
    int found = 0;
    void* node = queue->ptr;
    while (node) {
      int pending_signo = (int)(uintptr_t)node;
      if (pending_signo == signo) {
        found = 1;
        break;
      }
      node = ((list_t *)node)->ptr;
    }
    if (!found) {
      list_enqueue(queue, (void *)(uintptr_t)signo);
    }
  }
  return 0;
}

int sys_cv_open() {
  // TODO();
  return sys_sem_open(0);
}

int sys_cv_wait(int cv_id, int sem_id) {
  // TODO();
  sys_sem_v(sem_id);
  sys_sem_p(cv_id);
  return 0;
}

int sys_cv_sig(int cv_id) {
  // TODO();
  return sys_sem_v(cv_id);
}

int sys_cv_sigall(int cv_id) {
  // TODO();
  proc_t *proc = proc_curr()->group_leader;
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
  proc_t *proc = proc_curr()->group_leader;
  file_t *files[2];
  if (pipe_open(files) != 0) {
    return -1;
  }
  int fd0 = proc_allocfile(proc);
  if (fd0 < 0) {
    fclose(files[0]);
    fclose(files[1]);
    return -1;
  }
  proc->files[fd0] = files[0];

  int fd1 = proc_allocfile(proc);
  if (fd1 < 0) {
    proc->files[fd0] = NULL;
    fclose(files[0]);
    fclose(files[1]);
    return -1;
  }
  proc->files[fd1] = files[1];

  fd[0] = fd0;
  fd[1] = fd1;
  return 0;
}

int sys_mkfifo(const char *path, int mode){
  proc_t *proc = proc_curr()->group_leader;
  
  // 调用 mkfifo 创建 FIFO 文件
  file_t *fp = mkfifo(path, mode);
  if (!fp) {
    return -1;
  }
  
  // 分配文件描述符
  int fd = proc_allocfile(proc);
  if (fd < 0) {
    fclose(fp);
    return -1;
  }
  
  // 将 FIFO 文件加入进程的文件描述符表
  proc->files[fd] = fp;
  return fd;
}

int sys_link(const char *oldpath, const char *newpath) {
  // TODO();
  return flink(oldpath, newpath);
}

int sys_symlink(const char *oldpath, const char *newpath) {
  // TODO();
  return fsymlink(oldpath, newpath);
}


int sys_sigaction(int signo, const void *act, void **oldact){
  // WEEK8-signal: set new signal action handler
  /*
  signo：指出接收信号的类型，也就是要修改哪个信号的处理函数

  act，参数形式是一个void *指针，但实际上这里应该传入一个函数指针，对应了修改后的信号处理函数地址

  oldact，参数形式是一个指向void *指针的指针，我们把旧的处理函数地址存在oldact里面，如果他不是NULL的话。
  */
  // TODO();

  if (signo < 0 || signo >= SIGNAL_NUM) {
    return 22;
  }
  
  proc_t *proc = proc_curr()->group_leader;
  
  if (oldact != NULL) {
    *oldact = (void *)proc->sigaction[signo];
  }
  
  if (act != NULL) {
    proc->sigaction[signo] = act;
  }
  
  return 0;
}

int sys_sigprocmask(int how, const int set, int *oldset){
  // WEEK8-signal: set new signal action handler
  
  proc_t *proc = proc_curr()->group_leader;
  
  if (oldset != NULL) {
    *oldset = proc->sigblocked;
  }
  
  switch (how) {
    case SIG_BLOCK:
      proc->sigblocked |= set;
      break;
      
    case SIG_UNBLOCK:
      proc->sigblocked &= ~set;
      break;
      
    case SIG_SETMASK:
      proc->sigblocked = set;
      break;
      
    default:
      return 22;
  }
  
  return 0;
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
  [SYS_sigaction] = sys_sigaction,
  [SYS_sigprocmask] = sys_sigprocmask,
  // [SYS_spinlock_open] = sys_spinlock_open,
  // [SYS_spinlock_acquire] = sys_spinlock_acquire,
  // [SYS_spinlock_release] = sys_spinlock_release,
  // [SYS_spinlock_close] = sys_spinlock_close,
};
