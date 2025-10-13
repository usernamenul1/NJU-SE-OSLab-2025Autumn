#include "philosopher.h"

/*
你首先需要定义一些全局变量存放信号量的编号，然后在init函数里打开这些信号量——这个函数会在fork前被调用，然后在philosopher函数中的while循环里实现哲学家的动作循环，恰饭的时候用自己的id调用eat，思考的时候用自己的id调用think，注意别死锁哦。
*/


// TODO: define some sem if you need
int mutex;
int forks[PHI_NUM];
int room;

void init() {
  // init some sem if you need
  // TODO();
  mutex = sem_open(1);
  room = sem_open(PHI_NUM - 1);
  for (int i = 0; i < PHI_NUM; i++) {
    forks[i] = sem_open(1);
  }
}

void philosopher(int id) {
  // implement philosopher, remember to call `eat` and `think`
  while (1) {
    // TODO();
    think(id);
    P(room);
    P(mutex);
    P(forks[id]);
    P(forks[(id + 1) % PHI_NUM]);
    V(mutex);
    eat(id);
    V(forks[id]);
    V(forks[(id + 1) % PHI_NUM]);
    V(room);
  }
}
