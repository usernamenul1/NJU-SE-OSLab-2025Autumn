#include "barber.h"

// WEEK6-synchronization: define the shared-memory variables and semaphores you need.
/*
  一些必要的前提已经实现在user/src/week6/barber.h这个头文件里面了，
  实际上这个任务的格式与上一周的philosopher问题是类似的。
  我们定义此时有1个理发师barber，1张理发椅，5张休息椅chair，
  20个想要理头的顾客customer。对于理发师，他的休息实际上就是等在信号量上，
  不需要调用额外的函数；如果此时有顾客在等待，他就不能睡觉了，
  要起来干活，调用cuthair这个函数。对于顾客，他们如果进门能找到休息椅，
  调用find_a_chair说明找到了一张椅子坐；如果没有空闲椅子了，
  就调用leave离开；当理发师为他剪头时，调用get_haircut函数。
*/

// 我咋感觉不用修改都行

int *waiting_ptr;
int customers, barbers, mutex;

void init() {
  // init some sem if you need
  // TODO();

  /* init shared memory */
  waiting_ptr = mmap();

  /* init semaphores */
  customers = sem_open(0);
  barbers = sem_open(0);
  mutex = sem_open(1);
}

void barber() {
  // implement barber, remember to call `cuthair`
  while (1) {
    // TODO();
    P(customers);
    P(mutex);
    (*waiting_ptr)--;
    V(barbers);
    V(mutex);
    cuthair();
  }
}

void customer(int id) {
  // implement customer, remember to call `get_haircut` and `leave`
  // The customer will not come back again, so there is no loop.
  // TODO();
  P(mutex);
  if(*waiting_ptr < CHAIRS_NUM){
    (*waiting_ptr)++;
    find_a_chair(id);
    V(customers);
    V(mutex);
    P(barbers);
    get_haircut(id);
  }
  else{
    V(mutex);
    leave(id);
  }


  sem_close(mutex);
  sem_close(customers);
  sem_close(barbers);
}