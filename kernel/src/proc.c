#include "fs.h"
#include "klib.h"
#include "cte.h"
#include "lib.h"
#include "sem.h"
#include "vme.h"
#include "proc.h"

#define PROC_NUM 64

static __attribute__((used)) int next_pid = 1;

proc_t pcb[PROC_NUM];
static proc_t *curr = &pcb[0];

void init_proc() {
  // WEEK1: init proc status
  pcb[0].status = RUNNING;
  // WEEK2: add ctx and kstack for interruption
  pcb[0].kstack = (void *)(KER_MEM - PGSIZE);
  // pcb[0].ctx = &pcb[0].kstack->ctx;
  // WEEK3: add pgdir
  pcb[0].pgdir = vm_curr();
  // WEEK5: semaphore
  // TODO();
  sem_init(&pcb[0].zombie_sem, 0);
  for (int i = 0; i < MAX_USEM; i++) {
    pcb[0].usems[i] = NULL;
  }
  pcb[0].cwd = iopen("/", TYPE_NONE);
  // WEEK7: thread
  pcb[0].tgid = 0;                // 主线程的进程组
  pcb[0].thread_num = 1;         // 主线程的线程数量为
  pcb[0].group_leader = &pcb[0]; // 主线程的进程控制块指向自己
  pcb[0].thread_group = NULL;    // 主线程没有线程链表的

  pcb[0].joinable = 1;           // 主线程默认是能够被join的
  pcb[0].detached = 0;           // 主线程默认是没有被detach的
  sem_init(&pcb[0].join_sem, 0); // 初始化join信号量，初始值为0
  
  // WEEK8: signal
  pcb[0].sigblocked = 0;
  for (int i = 0; i < SIGNAL_NUM; i++) {
    pcb[0].sigaction[i] = handle_signal;
  }
  list_init(&pcb[0].sigpending_queue);
  
  // Lab2-1, set status and pgdir
  // Lab2-4, init zombie_sem
  // Lab3-2, set cwd
}

proc_t *proc_alloc() {
  // WEEK1: alloc a new proc, find a unused pcb from pcb[1..PROC_NUM-1], return NULL if no such one
  for (int i = 1; i < PROC_NUM; i++) {
    if (pcb[i].status == UNUSED) {
      pcb[i].pid = next_pid++;
      pcb[i].status = UNINIT;
      pcb[i].kstack = kalloc();
      pcb[i].ctx = &pcb[i].kstack->ctx;
      pcb[i].pgdir = vm_alloc();
      pcb[i].brk = 0;
      pcb[i].parent = NULL;
      pcb[i].child_num = 0;
      sem_init(&pcb[i].zombie_sem, 0);
      for (int j = 0; j < MAX_USEM; j++) {
        pcb[i].usems[j] = NULL;
      }
      // pcb[i].exit_code = 0;
      // WEEK7-thread: init thread fields
      pcb[i].tgid = pcb[i].pid;                // 新线程的进程
      pcb[i].thread_num = 1;                  // 新线程的线程数量为1
      pcb[i].group_leader = &pcb[i];          // 新线程的进程
      pcb[i].thread_group = NULL;             // 新线程没有线程链表的

      pcb[i].joinable = 1;                    // 新线程默认是能够被join的
      pcb[i].detached = 0;                    // 新线程默认是没有被detach的
      sem_init(&pcb[i].join_sem, 0);         // 初始化join信号量，初始值为0
      
      pcb[i].cwd = NULL;

      // WEEK8-signal
      pcb[i].sigblocked = 0;
      for (int k = 0; k < SIGNAL_NUM; k++) {
        pcb[i].sigaction[k] = handle_signal;
      }
      list_init(&pcb[i].sigpending_queue);

      for(int k=0;k<MAX_UFILE;k++){
        pcb[i].files[k]=NULL;
      }      
      return &pcb[i];
    }
  }
  return NULL;
}

void proc_free(proc_t *proc) {
  // WEEK3-virtual-memory: free proc's pgdir and kstack and mark it UNUSED
  // TODO();
  /*
  proc_free的内容非常简单，恰与proc_alloc这个函数相反，就是一一将进程的资源还回去。
  首先将status设置成UNUSED；然后回收内存（vm_teardown）并将pgdir设置成NULL；
  kstack和ctx分别初始化为NULL；pid设为-1，brk设为0。
  当然，你如果怕麻烦，status设置成UNUSED其实应该就可以。
  */
  proc->status = UNUSED;
  vm_teardown(proc->pgdir);
  proc->pgdir = NULL;
  kfree(proc->kstack);
  proc->kstack = NULL;
  proc->ctx = NULL;
  proc->pid = -1;
  proc->brk = 0;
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
  
  do_signal(proc);
  
  irq_iret(proc->ctx);
}

void proc_addready(proc_t *proc) {
  // WEEK4-process-api: mark proc READY
  // TODO();
  proc->status = READY;
}

void proc_yield() {
  // WEEK4-process-api: mark curr proc READY, then int $0x81
  curr->status = READY;
  INT(0x81);
}

void proc_copycurr(proc_t *proc) {
  // WEEK4-process-api: copy curr proc
  assert(proc->status == UNINIT);

  proc_t *curr_main = curr->group_leader;

  vm_copycurr(proc->pgdir);

  proc->brk = curr_main->brk;

  proc->kstack->ctx = proc_curr()->kstack->ctx;
  proc->ctx->eax = 0;

  proc->parent = curr_main;
  curr_main->child_num++;

  proc->group_leader->cwd = idup(curr_main->cwd);

  // WEEK5-semaphore: dup opened usems
  for (int i = 0; i < MAX_USEM; i++) {
    proc->usems[i] = curr_main->usems[i];
    if (proc->usems[i]) {
      usem_dup(proc->usems[i]);
    }
  }
  // Lab3-1: dup opened files
  for (int i = 0; i < MAX_UFILE; i++) {
    proc->group_leader->files[i] = curr_main->files[i];
    if (proc->group_leader->files[i]) {
      fdup(proc->group_leader->files[i]);
    }
  }
  // Lab3-2: dup cwd
  // TODO();
}

void proc_makezombie(proc_t *proc, int exitcode) {
  // WEEK4-process-api: mark proc ZOMBIE and record exitcode, set children's parent to NULL
  proc->status = ZOMBIE;
  proc->exit_code = exitcode;
  for (int i = 1; i < PROC_NUM; i++) {
    if (pcb[i].parent == proc) {
      proc_set_kernel_parent(&pcb[i]);
      // pcb[i].parent = NULL;
    }
  }
  // WEEK5-semaphore: release parent's semaphore, if has
  if (proc->parent) {
    sem_v(&proc->parent->zombie_sem);
  }

  // Lab3-1: close opened files
  // Only close files if the group leader (process) is exiting
  if (proc == proc->group_leader) {
    for (int i = 0; i < MAX_UFILE; i++) {
      if (proc->group_leader->files[i]) {
        fclose(proc->group_leader->files[i]);
      }
    }
    // Lab3-2: close cwd
    if(proc->cwd != NULL){
      iclose(proc->cwd);
    }
  }
  
  // TODO();
  sem_v(&proc->join_sem);
}

proc_t *proc_findzombie(proc_t *proc) {
  // WEEK4-process-api: find a ZOMBIE whose parent is proc, return NULL if none
  // TODO();
  for (int i = 1; i < PROC_NUM; i++) {
    if (pcb[i].status == ZOMBIE && pcb[i].parent == proc) {
      return &pcb[i];
    }
  }
  return NULL;
}

void proc_block() {
  // WEEK4-process-api: mark curr proc BLOCKED, then int $0x81
  curr->status = BLOCKED;
  INT(0x81);
}

/*
线程负责并行任务的调度，而进程负责资源的分配与管理，线程共享进程中的资源，包括但不限于用户堆区brk，信号量usems等。我们规定进程的资源都在主线程group_leader的控制块中分配，因此这里需要修改sys_brk(在kernel/src/syscall.c中), proc_allocusem, proc_getusem（在kernel/src/proc.c中）。
*/
int proc_allocusem(proc_t *proc) {
  // WEEK5: find a free slot in proc->usems, return its index, or -1 if none
  // TODO();
  for (int i = 0; i < MAX_USEM; i++) {
    if (proc->group_leader->usems[i] == NULL) {
      return i;
    }
  }
  return -1;
}

usem_t *proc_getusem(proc_t *proc, int sem_id) {
  // WEEK5: return proc->usems[sem_id], or NULL if sem_id out of bound
  // TODO();
  if (sem_id >= 0 && sem_id < MAX_USEM) {
    return proc->group_leader->usems[sem_id];
  }
  return NULL;
}

int proc_allocfile(proc_t *proc) {
  // Lab3-1: find a free slot in proc->files, return its index, or -1 if none
  // TODO();
  for (int i = 0; i < MAX_UFILE; i++) {
    if (proc->group_leader->files[i] == NULL) {
      return i;
    }
  }
  return -1;
}

file_t *proc_getfile(proc_t *proc, int fd) {
  // Lab3-1: return proc->files[fd], or NULL if fd out of bound
  // TODO();
  if (fd >= 0 && fd < MAX_UFILE) {
    return proc->group_leader->files[fd];
  }
  return NULL;
}

void schedule(Context *ctx) {
  // WEEK4-process-api: save ctx to curr->ctx, then find a READY proc and run it
  // TODO();
  /*
    这个函数首先应该将传进来的ctx记录在当前进程PCB的ctx成员——即记录保存当前进程状态的中断上下文的位置，
    而PCB的ctx成员前面我们解释说是这个进程的”入口“，所以记录在这里是合理合法的；
    然后就是遍历pcb找一个status是READY，即可以切换到的进程。不过遍历的时候要注意一下，不能从pcb的开头遍历，
    因为这样会让整个操作系统只会在最前面两个进程相互切换，应该从当前进程在pcb的下一个位置开始循环遍历整个数组，
    不过这个遍历其实不必写终止条件，因为我们保证pcb中总有至少一个READY进程存在（注意：允许找了一圈后还是找到自己这种情况发生，
    此时表示只有一个可以执行的进程）；
    找到了要切换到的進程，因为READY進程PCB的ctx成员一定指向這個進程的入口，就直接调用proc_run设置要切换到的进程的状态、
    设置当前进程为这个要切换到的进程、再通过irq_iret中断返回进入这个要切换到的进程即可，至此，一次进程切换就结束了；
  */
  curr->ctx = ctx;
  int start = (curr - pcb + 1) % PROC_NUM;
  for (int i = 0; i < PROC_NUM; i++) {
    int idx = (start + i) % PROC_NUM;
    if (pcb[idx].status == READY) {
      proc_run(&pcb[idx]);
      return;
    }
  }
  assert(0);
}

void thread_free(proc_t *thread){
  //它的功能与proc_free类似，但是注意你并不需要销毁pgdir，因为线程的内存空间是与进程公用的；实际上thread_free不需要处理所有与资源相关的回收，包括pgdir, usems等，这些工作有进程（或者说主线程）来完成，你只需要清空控制块就可以了。
  thread->status = UNUSED;
  kfree(thread->kstack);
  thread->kstack = NULL;
  thread->ctx = NULL;
  thread->pid = -1;
  thread->brk = 0;
  thread->parent = NULL;
  thread->child_num = 0;
  sem_init(&thread->zombie_sem, 0);
}

int thread_detach(int tid){
  proc_t *curr = proc_curr()->group_leader;
  proc_t *thread = curr->thread_group;
  while (thread && thread->pid != tid) {
    thread = thread->thread_group;
  }
  if (!thread) {
    return -1;
  }
  thread->detached = 1;
  thread->joinable = 0;
  return 0;
}

void proc_set_kernel_parent(proc_t *proc) {
  proc->parent = proc_curr()->group_leader;
  proc->parent->child_num++;
}

proc_t *pid2proc(int pid) {
  for (int i = 0; i < PROC_NUM; i++) {
    if (pcb[i].pid == pid) {
      return &pcb[i];
    }
  }
  return NULL;
}

void do_signal(proc_t *proc){
  /*
    do_signal接收一个参数proc_t *proc，它会遍历proc这个控制块里面的sigpending_queue，找到一个可以处理的信号，然后调用它的信号处理函数(proc->sigaction[...])，然后返回，因为do_signal每次只处理一个信号，有多的只能等下次再来处理。
    听起来很简单（实际上也确实不难），但是仍旧有一些细节需要好好思考：

    首先，sigpending是一个双端队列，也就是如果你去仔细看list_t的实现，会发现它实际上有prev和next两个指针，所以遍历这个链表不是简单地到NULL结束，你需要思考一下遍历条件怎么写才对，否则很容易出现死循环的错误。信号存储的方式是在list_t.ptr里面存一个整型数（强制转换一下类型就可以在void *里面存int了），把这个信号的编号signo取出来就可以进行后面的处理。
    其次，什么样子的信号才是“可处理的”？由于信号阻塞情况的存在，有一些被接收到的信号会挂在sigpending_queue上面，但是这个时候不会处理它们。你需要通过proc->sigblocked判断某个信号是否被阻塞了。如果信号signo被阻塞了，那么sigblocked的第signo位比特就会是1
    找到signo这个可以处理的信号之后，通过proc->sigaction调用对应的信号处理函数。
    最后，记得用list_remove这个链表API删除掉已经处理过的信号。在遍历过程中删除节点，你需要小心处理。（不过因为后面会处理完一个之后break，所以这里好像问题也不大。）
  */
  list_t *queue = &proc->sigpending_queue;
  list_t *node = queue->next;
  while (node != queue) {
    int signo = (int)(uintptr_t)node->ptr;
    list_t *next_node = node->next;
    if (!(proc->sigblocked & (1 << signo))) {
      proc->sigaction[signo](signo, proc);
      list_remove(queue, node);
      return;
    }
    node = next_node;
  }
}

void handle_signal(int signo, proc_t *proc) {
  // WEEK8-signal
  assert(signo >= 0 && signo < SIGNAL_NUM);
  switch (signo) {
    case SIGSTOP:
      // Handle SIGHUP logic 暂停进程
      // TODO();
      proc->status = BLOCKED;
      //如果被停止执行的进程恰好现在正在运行，则还需要通过INT(0x81)让出CPU。
      if (proc_curr()->tgid == proc->tgid) {
        INT(0x81);
      }
      break;

    case SIGCONT:
      // TODO: Implement SIGCONT logic here 恢复进程的执行
      // TODO();
      proc->status = READY;
      break;

    case SIGKILL:
      // Handle SIGKILL signal 终止进程
      // TODO();
      {
        proc_t *main_thread = proc->group_leader;
        // 回收所有线程
        proc_t *thread = main_thread->thread_group;
        while (thread) {
          proc_t *next_thread = thread->thread_group; // 保存下一个线程
          thread_free(thread); // 回收当前线程
          main_thread->thread_num--;
          thread = next_thread; // 切换到下一个线程
        }
        proc_makezombie(main_thread, 9);
        if (proc_curr()->tgid == main_thread->tgid) {
          INT(0x81);
        }
    }
    break;

    case SIGUSR1:
      printf("Signal SIGUSR1 in proc %d is not defined.\n", proc_curr()->tgid);
      break;

    case SIGUSR2:
      printf("Signal SIGUSR2 in proc %d is not defined.\n", proc_curr()->tgid);
      break;

    default:
      printf("Received an invalid signal number: %d\n", signo);
      panic("Signal error");
      break;
  }
}
