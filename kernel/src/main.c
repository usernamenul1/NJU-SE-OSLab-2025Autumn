#include "klib.h"
#include "serial.h"
#include "vme.h"
#include "cte.h"
#include "loader.h"
#include "fs.h"
#include "proc.h"
#include "timer.h"
#include "dev.h"

void init_user_and_go();

int main() {
  init_gdt();
  init_serial();
  init_fs();
  init_page(); // uncomment me at WEEK3-virtual-memory
  init_cte(); // uncomment me at WEEK2-interrupt
  init_timer(); // uncomment me at WEEK2-interrupt
  init_proc(); // uncomment me at WEEK1-os-start
  init_dev(); // uncomment me at Lab3-1
  printf("Hello from OS!\n");
  init_user_and_go();
  panic("should never come back");
}

void init_user_and_go() {
  proc_t *proc = proc_alloc();
  assert(proc);
  char *argv[] = {"sh", NULL}; 
  assert(load_user(proc->pgdir, proc->ctx, "sh", argv) == 0); 
  proc_addready(proc);
  proc->cwd = iopen("/", TYPE_NONE);

  sti();
  proc_t *kernel = proc_curr();
  while (1){
    proc_t *proc_child;
    // Don't use zombie_sem cause there should always be one process being runnable.
    cli(); // close interrupt first
    while(!(proc_child=proc_findzombie(kernel))){
      sti();
      proc_yield();
    } 
  }
}
